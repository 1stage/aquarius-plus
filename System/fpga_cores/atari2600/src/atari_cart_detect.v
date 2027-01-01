// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_cart_detect (
    input  wire        clk,
    input  wire        begin_image,
    input  wire        byte_valid,
    input  wire [14:0] address,
    input  wire [7:0]  data,
    input  wire [3:0]  last_bank,
    output reg         superchip = 1,
    output wire        e0, fe, tigervision, e7
);
    // Match the Windows detector: the two 128-byte Superchip apertures
    // typically contain identical filler in each 4 KiB bank of a ROM dump.
    (* ram_style = "distributed" *) reg [7:0] prefix [0:127];
    always @(posedge clk)
        if (byte_valid && address[11:7] == 0)
            prefix[address[6:0]] <= data;

    reg [7:0] earlier_opcode, opcode, operand_low;
    reg [23:0] hotspots = 0;
    reg [1:0] distinct = 0;
    wire [4:0] hotspot = operand_low[4:0];
    wire absolute_access = opcode == 8'h8D || opcode == 8'hAD || opcode == 8'h0C;
    wire e0_access = address[14:1] != 0 && data[4:0] == 5'h1F &&
                     operand_low >= 8'hE0 && operand_low < 8'hF8 && absolute_access;

    // E7 shares the low hotspots. Require three distinct E0 operands with
    // evidence in the third window and at least one earlier window.
    assign e0 = distinct == 3 && |hotspots[23:16] && |hotspots[15:0];

    wire fixed_bank = address[14:11] == last_bank;
    wire before_vectors = address[10:0] < 11'h7FA;
    wire [7:0] requested_bank = opcode;
    wire tigervision_store = fixed_bank && address[10:0] >= 3 && before_vectors &&
                             earlier_opcode == 8'hA9 && operand_low == 8'h85 && data == 8'h3F &&
                             requested_bank <= {4'b0, last_bank};
    reg last_vector_tigervision, last_vector_e7;
    reg [3:0] first_tigervision_bank;
    reg tigervision_seen, tigervision_distinct;
    assign tigervision = last_vector_tigervision && tigervision_distinct;

    wire e7_access = fixed_bank && address[10:0] >= 11'h202 && before_vectors &&
                     data[4:0] == 5'h1F && (absolute_access || opcode == 8'h2C) &&
                     operand_low >= (last_bank == 3 ? 8'hE4 : 8'hE0) && operand_low < 8'hE7;
    reg [6:0] e7_hotspots;
    reg [1:0] e7_distinct;
    assign e7 = last_vector_e7 && e7_distinct == 3;

    // Both 4 KiB FE banks must make distinct calls into the Dxxx mirror.
    // Calls in bank 0 into the Fxxx mirror distinguish the expected layout.
    wire within_fe_bank = address[11:1] != 0;
    wire fe_jsr = within_fe_bank && opcode == 8'h20;
    wire f8_access = within_fe_bank && absolute_access && data[4:0] == 5'h1F &&
                     operand_low[7:1] == 7'h7C;
    reg [11:0] first_fe_target;
    reg fe_seen_target, fe_distinct_bank0, fe_distinct_bank1;
    reg fe_f_mirror, fe_vector;
    reg [1:0] f8_hotspots, f8_bank1_stores;
    assign fe = fe_vector && fe_f_mirror && fe_distinct_bank0 && fe_distinct_bank1 &&
                f8_hotspots != 3 && f8_bank1_stores < 2;

    always @(posedge clk) begin
        if (begin_image) begin
            superchip <= 1;
            hotspots <= 0;
            distinct <= 0;
            tigervision_seen <= 0;
            tigervision_distinct <= 0;
            last_vector_tigervision <= 0;
            last_vector_e7 <= 0;
            e7_hotspots <= 0;
            e7_distinct <= 0;
            fe_seen_target <= 0;
            fe_distinct_bank0 <= 0;
            fe_distinct_bank1 <= 0;
            fe_f_mirror <= 0;
            fe_vector <= 0;
            f8_hotspots <= 0;
            f8_bank1_stores <= 0;
        end else if (byte_valid) begin
            earlier_opcode <= opcode;
            opcode <= operand_low;
            operand_low <= data;
            if (address[11:7] == 1 && prefix[address[6:0]] != data)
                superchip <= 0;
            if (e0_access && !hotspots[hotspot]) begin
                hotspots[hotspot] <= 1;
                if (distinct != 3) distinct <= distinct + 1'b1;
            end
            if (fixed_bank && address[10:0] == 11'h7FD) begin
                last_vector_tigervision <= data[4];
                last_vector_e7 <= data[4:0] >= 5'h1A;
            end
            if (tigervision_store) begin
                if (!tigervision_seen) first_tigervision_bank <= requested_bank[3:0];
                if (tigervision_seen && first_tigervision_bank != requested_bank[3:0])
                    tigervision_distinct <= 1;
                tigervision_seen <= 1;
            end
            if (e7_access && !e7_hotspots[hotspot[2:0]]) begin
                e7_hotspots[hotspot[2:0]] <= 1;
                if (e7_distinct != 3) e7_distinct <= e7_distinct + 1'b1;
            end
            if (address == 15'h0FFD) fe_vector <= data[7:4] == 4'hF;
            if (address == 15'h1000) fe_seen_target <= 0;
            if (fe_jsr && data[7:4] == 4'hF && !address[12]) fe_f_mirror <= 1;
            if (fe_jsr && data[7:4] == 4'hD) begin
                if (!fe_seen_target) begin
                    fe_seen_target <= 1;
                    first_fe_target <= {data[3:0], operand_low};
                end else if (first_fe_target != {data[3:0], operand_low}) begin
                    if (address[12]) fe_distinct_bank1 <= 1;
                    else fe_distinct_bank0 <= 1;
                end
            end
            if (f8_access) begin
                f8_hotspots[operand_low[0]] <= 1;
                if (opcode == 8'h8D && operand_low[0] && f8_bank1_stores < 2)
                    f8_bank1_stores <= f8_bank1_stores + 1'b1;
            end
        end
    end
endmodule

`default_nettype wire
