// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module cart_menu_tb;
    reg clk = 0;
    always #10 clk = !clk;
    reg [9:0] x = 0, y = 0;
    reg busy = 0, more = 1, earlier = 0;
    reg [9:0] path_length = 16;
    wire [9:0] path_addr;
    localparam [127:0] FOLDER = "/Hardware Checks";
    wire [7:0] path_byte = FOLDER[(15 - path_addr[3:0]) * 8 +: 8];

    atari_cart_menu dut (
        .clk(clk), .x(x), .y(y), .enabled(1'b1), .busy(busy), .more(more), .earlier(earlier),
        .status(3'd0), .cursor(4'd8), .count(4'd8), .directories(8'h01), .path_length(path_length),
        .entry_addr(), .entry_byte("A"), .path_addr(path_addr), .path_byte(path_byte),
        .glyph(8'h00), .font_character(), .font_row(),
        .visible(), .rgb()
    );

    task expect_character(input integer row, input integer column, input [7:0] expected);
        begin
            @(negedge clk);
            x = 16 * column;
            y = 16 * row;
            repeat (4) @(negedge clk);
            if (dut.character !== expected)
                $fatal(1, "Row %0d column %0d was %h, expected %h", row, column, dut.character, expected);
        end
    endtask

    task expect_label(input integer row, input string label);
        integer i;
        begin
            for (i = 0; i < label.len(); i = i + 1)
                expect_character(row, i + 1, label[i]);
        end
    endtask

    initial begin
        expect_label(4, "ROMS/Hardware Checks");
        expect_label(5, "UP ONE LEVEL");
        expect_character(6, 2, "A");
        expect_character(6, 38, ">");
        expect_character(6, 39, " ");
        expect_character(13, 39, "v");

        earlier = 1;
        expect_label(4, "ROMS/Hardware Checks");
        expect_label(5, "UP ONE LEVEL");
        expect_character(6, 39, "^");
        expect_character(13, 39, "v");
        expect_character(16, 37, " ");
        expect_label(18, "UP/DOWN SCROLL  ENTER/X/K1/K4 OPEN");
        expect_label(19, "PGUP/PGDN JUMP  LEFT PARENT   R ROOT");
        expect_label(20, "Z/K5 RESUME");

        busy = 1;
        expect_label(4, "ROMS/Hardware Checks");
        expect_label(5, "UP ONE LEVEL");
        expect_character(6, 39, " ");
        expect_character(13, 39, " ");
        busy = 0;
        more = 0;
        expect_character(6, 39, "^");
        expect_character(13, 39, " ");

        path_length = 0;
        expect_label(4, "ROMS/");
        expect_character(5, 1, " ");
        $display("PASS: path and parent stay pinned and the right edge indicates items above and below");
        $finish;
    end

    initial #100000 $fatal(1, "Cartridge selector display check timed out");
endmodule
