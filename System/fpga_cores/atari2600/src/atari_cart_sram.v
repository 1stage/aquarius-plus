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
    input  wire [14:0] cart_address,
    input  wire [7:0]  cart_data,
    input  wire        cart_write_ram,
    input  wire        cart_loaded,
    input  wire        cart_slot,
    input  wire        write_slot,
    input  wire [14:0] read_address,
    input  wire        read_ram,
    input  wire        game_write,
    input  wire        game_write_slot,
    input  wire [10:0] game_write_address,
    input  wire [7:0]  game_write_data,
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
    reg [14:0] write_address;
    reg [7:0] write_data;
    reg write_ram, write_slot_latched;
    reg drive_data = 0;
    // The console holds each request and its payload through the next CPU
    // cycle, at least 48 clk ticks. A write takes 12 ticks once dispatched.
    (* ASYNC_REG = "TRUE" *) reg game_write_meta = 0, game_write_sync = 0;
    reg game_write_seen = 0;
    always @(posedge clk) begin
        game_write_meta <= game_write;
        game_write_sync <= game_write_meta;
    end
    always @(posedge clk) begin
        if (!bus_owned) begin
            state <= IDLE;
            phase <= 0;
            drive_data <= 0;
            game_write_seen <= game_write_sync;
        end else if (state == IDLE) begin
            if (cart_write) begin
                write_address <= cart_address;
                write_data <= cart_data;
                write_ram <= cart_write_ram;
                write_slot_latched <= write_slot;
                state <= SETUP;
            end else if (game_write_sync != game_write_seen) begin
                game_write_seen <= game_write_sync;
                if (cart_loaded && game_write_slot == cart_slot) begin
                    write_address <= {4'b0, game_write_address};
                    write_data <= game_write_data;
                    write_ram <= 1;
                    write_slot_latched <= game_write_slot;
                    state <= SETUP;
                end
            end
        end else begin
            phase <= phase + 1'b1;
            // Allow two master ticks for the SRAM to release its read drivers
            // before driving data. Release FPGA data two ticks before reading.
            if (phase == 1 && state == SETUP)
                drive_data <= 1;
            else if (phase == 1 && state == HOLD)
                drive_data <= 0;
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
    wire [14:0] sram_address = writing ? write_address : read_address;
    wire slot = writing ? write_slot_latched : cart_slot;
    wire scratch = writing ? write_ram : read_ram;
    wire [13:0] pin_address = scratch ? {2'b0, slot, sram_address[10:0]} : sram_address[13:0];
    assign cart_ready = bus_owned && state == IDLE;
    assign ebus_a = (writing || reading) ? {2'b0, pin_address} : 16'bz;
    assign ebus_d = bus_owned && drive_data ? write_data : 8'bz;
    assign ebus_rd_n = bus_owned ? !reading : 1'bz;
    assign ebus_wr_n = bus_owned ? !write_strobe : 1'bz;
    assign ebus_mreq_n = bus_owned ? !(reading || writing) : 1'bz;
    // Each of the two ROM slots has its own 2 KiB scratch area in page 27.
    // ROM still uses its original two 16 KiB pages, higher page first.
    assign ebus_ba = writing || reading ? (scratch ? 5'd27 : {3'b111, !slot, !sram_address[14]}) : 5'd31;
    assign ebus_ram_ce_n = !(reading || writing);
    assign ebus_ram_we_n = !write_strobe;
    assign read_data = ebus_d;
endmodule

`default_nettype wire
