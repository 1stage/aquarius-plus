// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_cart_sram (
    input  wire        clk,
    input  wire        booting,
    input  wire        has_z80,
    input  wire        ebus_busack_n,
    output wire        ebus_busreq_n,
    inout  wire [15:0] ebus_a,
    inout  wire [7:0]  ebus_d,
    output wire        ebus_rd_n, ebus_wr_n, ebus_mreq_n,
    output wire [4:0]  ebus_ba,
    output wire        ebus_ram_ce_n, ebus_ram_we_n,
    output wire        bus_owned,
    input  wire        cart_write,
    output wire        cart_ready,
    input  wire [11:0] cart_address,
    input  wire [7:0]  cart_data,
    input  wire        cart_loaded,
    input  wire [11:0] read_address,
    output wire [7:0]  read_data
);
    // AQMS waits for BUSACK on boards with an external Z80. Synchronize an
    // asserted grant, and release the drivers immediately if it disappears.
    (* ASYNC_REG = "TRUE" *) reg [1:0] granted = 0;
    wire raw_grant = !has_z80 || !ebus_busack_n;
    always @(posedge clk)
        granted <= {granted[0], raw_grant};
    assign ebus_busreq_n = booting ? 1'bz : 1'b0; // Never drive this line high.
    assign bus_owned = !booting && granted[1] && raw_grant;

    // Each write phase is four 57 MHz ticks, about 70 ns. The address and
    // data are held before and after the strobe on either stock SRAM speed.
    // Adjacent phases change one state bit so the pin decodes stay stable.
    localparam [1:0] IDLE = 2'b00, SETUP = 2'b01, STROBE = 2'b11, HOLD = 2'b10;
    reg [1:0] state = IDLE;
    reg [1:0] phase = 0;
    reg [11:0] write_address;
    reg [7:0] write_data;
    always @(posedge clk) begin
        if (!bus_owned) begin
            state <= IDLE;
            phase <= 0;
        end else if (state == IDLE) begin
            if (cart_write) begin
                write_address <= cart_address;
                write_data <= cart_data;
                state <= SETUP;
            end
        end else begin
            phase <= phase + 1'b1;
            if (phase == 3) begin
                case (state)
                    SETUP: state <= STROBE;
                    STROBE: state <= HOLD;
                    default: state <= IDLE;
                endcase
            end
        end
    end

    wire writing = bus_owned && state != IDLE;
    wire write_strobe = writing && state == STROBE;
    wire reading = bus_owned && !writing && cart_loaded;
    assign cart_ready = bus_owned && state == IDLE && !cart_loaded;
    assign ebus_a = writing ? {4'b0, write_address} : reading ? {4'b0, read_address} : 16'bz;
    assign ebus_d = writing ? write_data : 8'bz;
    assign ebus_rd_n = bus_owned ? !reading : 1'bz;
    assign ebus_wr_n = bus_owned ? !write_strobe : 1'bz;
    assign ebus_mreq_n = bus_owned ? !(reading || writing) : 1'bz;
    assign ebus_ba = 5'd31;
    assign ebus_ram_ce_n = !(reading || writing);
    assign ebus_ram_we_n = !write_strobe;
    assign read_data = ebus_d;
endmodule

`default_nettype wire
