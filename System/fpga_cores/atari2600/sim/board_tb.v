// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module board_tb;
    reg sysclk = 0;
    always #9 sysclk = !sysclk;
    reg spi_select = 1, spi_clk = 0, spi_mosi = 0;
    wire spi_miso;
    tri1 [7:0] hc1, hc2;
    wire hc1_ground, hc2_ground;
    reg hc_up = 1;
    assign hc1[2] = hc_up ? 1'bz : 1'b0;
    wire [15:0] bus_address;
    wire [7:0] bus_data;
    wire [5:0] bus_control;
    wire ram_select, ram_write, cart_select;
    wire [8:0] expansion;

    atari_top dut (
        .sysclk(sysclk), .ebus_reset_n(1'b1), .ebus_phi(), .ebus_a(bus_address), .ebus_d(bus_data),
        .ebus_rd_n(bus_control[0]), .ebus_wr_n(bus_control[1]), .ebus_mreq_n(bus_control[2]),
        .ebus_iorq_n(bus_control[3]), .ebus_int_n(bus_control[4]), .ebus_busreq_n(bus_control[5]),
        .ebus_busack_n(1'b1), .ebus_ba(), .ebus_ram_ce_n(ram_select), .ebus_ram_we_n(ram_write),
        .ebus_cart_ce_n(cart_select), .audio_l(), .audio_r(), .cassette_out(), .cassette_in(1'b1),
        .printer_out(), .printer_in(1'b1), .exp(expansion), .has_z80(1'b1), .hc1(hc1), .hc2(hc2),
        .hc1_ground(hc1_ground), .hc2_ground(hc2_ground),
        .vga_r(), .vga_g(), .vga_b(), .vga_hsync(), .vga_vsync(), .esp_tx(), .esp_rx(1'b1),
        .esp_rts(), .esp_cts(1'b1), .esp_ssel_n(spi_select), .esp_sclk(spi_clk),
        .esp_mosi(spi_mosi), .esp_miso(spi_miso), .esp_notify()
    );

    always @(negedge sysclk) begin
        if ({bus_address, bus_data, bus_control[4:0], expansion} !== {38{1'bz}})
            $fatal(1, "A shared bus pin was driven");
        if (!dut.booting && bus_control[5] !== 1'b0)
            $fatal(1, "An installed Z80 was not asked to release the bus");
        if ({ram_select, ram_write, cart_select} !== 3'b111)
            $fatal(1, "Off-chip memory was enabled");
        if ({hc1_ground, hc2_ground} !== 2'b00)
            $fatal(1, "Controller return pins were not low");
        if (spi_select && spi_miso !== 1'bz)
            $fatal(1, "The FPGA drove SPI MISO while deselected");
    end

    reg [7:0] response;
    task exchange(input [7:0] data);
        integer bit_index;
        begin
            for (bit_index = 7; bit_index >= 0; bit_index = bit_index - 1) begin
                spi_mosi = data[bit_index];
                #173 spi_clk = 1;
                #101 response[bit_index] = spi_miso;
                #71 spi_clk = 0;
            end
        end
    endtask

    task keyboard(input [63:0] matrix);
        integer j;
        begin
            select(8'h10);
            for (j = 0; j < 8; j = j + 1)
                exchange(matrix[j*8 +: 8]);
            deselect();
        end
    endtask

    task select(input [7:0] command);
        begin
            spi_select = 0;
            #170 exchange(command);
        end
    endtask

    task deselect;
        begin
            #170 spi_select = 1;
            #300;
        end
    endtask

    initial begin
        wait (!dut.booting);
        #2000;
        select(8'hF8);
        exchange(0);
        exchange(0);
        if (response !== 8'h01) $fatal(1, "Core type response was %h", response);
        exchange(0);
        if (response !== 8'h00) $fatal(1, "Unexpected core flags %h", response);
        deselect();

        select(8'h10);
        repeat (6) exchange(8'hFF);
        exchange(8'hEF); // Space, matrix index 52.
        exchange(8'hFF);
        deselect();
        #1200;
        if (dut.joystick !== 5'b11110) $fatal(1, "Space did not map to fire");

        keyboard(~(64'h1 << 55));
        if (dut.help_requested !== 1'b1) $fatal(1, "Tab did not open Help");
        keyboard(~(64'h1 << 55));
        if (dut.help_requested !== 1'b1) $fatal(1, "Held Tab toggled Help again");
        keyboard(64'hFFFFFFFFFFFFFFFF);
        keyboard(~((64'h1 << 61) | (64'h1 << 55)));
        if (dut.help_requested !== 1'b1) $fatal(1, "Ctrl+Tab toggled the Atari Help panel");
        keyboard(64'hFFFFFFFFFFFFFFFF);
        keyboard(~(64'h1 << 55));
        if (dut.help_requested !== 1'b0) $fatal(1, "Tab did not close Help");
        keyboard(~(64'h1 << 52));

        select(8'h11);
        exchange(8'hFD); // Controller 1 right.
        exchange(8'hFF);
        deselect();
        #1200;
        if (dut.joystick !== 5'b01110) $fatal(1, "ESP controller did not map to Right");

        hc_up = 0;
        #1200;
        if (dut.joystick !== 5'b01100) $fatal(1, "A physical controller did not map to Up");

        select(8'h01);
        exchange(0);
        deselect();
        #1200;
        if (dut.console_reset !== 1'b1) $fatal(1, "SPI reset was not applied");
        #6000;
        if (dut.console_reset !== 1'b0) $fatal(1, "SPI reset did not release");

        select(8'h20);
        deselect();
        select(8'h22);
        exchange(8'h00);
        exchange(8'h20);
        exchange(8'hA5);
        deselect();
        #1200;
        $display("PASS: ESP core info, keyboard and controller input, Help shortcuts and reset without a bus grant");
        $finish;
    end

    initial #1000000 $fatal(1, "Board SPI simulation timed out");
endmodule

// The board test substitutes only the vendor clock primitives and VHDL endpoints.
module aqp_clkctrl(input clk_in, input video_mode, output clk_out, output video_clk);
    assign clk_out = clk_in;
    assign video_clk = clk_in;
endmodule

module BUFG(input I, output O);
    assign O = I;
endmodule

module atari_console(input clk, reset, input [4:0] joystick, output [6:0] color_index,
                     input sram_active, sram_mirror, input [7:0] sram_data, output [11:0] sram_address,
                     output hblank, vblank, vsync);
    assign color_index = 0;
    assign sram_address = 0;
    assign {hblank, vblank, vsync} = 3'b110;
endmodule

module VGAColorTable(input clk, input [3:0] lum, hue, input [1:0] mode, output [23:0] outColor);
    assign outColor = 0;
endmodule
