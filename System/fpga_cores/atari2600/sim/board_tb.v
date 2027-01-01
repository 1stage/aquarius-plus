// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module board_tb;
    reg sysclk = 0;
    always #9 sysclk = !sysclk;
    reg spi_select = 1, spi_clk = 0, spi_mosi = 0;
    wire spi_miso;
    tri1 [7:0] hc1, hc2;
    wire hc1_ground, hc2_ground;
    localparam [7:0] IDLE = 8'hFF, K1 = 8'hBF, K2 = 8'h7B, K3 = 8'h5F,
                     K4 = 8'hDF, K5 = 8'h7D, K6 = 8'h7E;
    reg [7:0] hc_one = IDLE, hc_two = IDLE;
    genvar pin;
    generate for (pin = 0; pin < 8; pin = pin + 1) begin : pad_pins
        assign hc1[pin] = hc_one[pin] ? 1'bz : 1'b0;
        assign hc2[pin] = hc_two[pin] ? 1'bz : 1'b0;
    end endgenerate
    wire [15:0] bus_address;
    wire [7:0] bus_data;
    wire [5:0] bus_control;
    wire ram_select, ram_write, cart_select;
    wire audio_l, audio_r;
    wire [8:0] expansion;

    atari_top #(.HC_SAMPLE_BITS(5)) dut (
        .sysclk(sysclk), .ebus_reset_n(1'b1), .ebus_phi(), .ebus_a(bus_address), .ebus_d(bus_data),
        .ebus_rd_n(bus_control[0]), .ebus_wr_n(bus_control[1]), .ebus_mreq_n(bus_control[2]),
        .ebus_iorq_n(bus_control[3]), .ebus_int_n(bus_control[4]), .ebus_busreq_n(bus_control[5]),
        .ebus_busack_n(1'b1), .ebus_ba(), .ebus_ram_ce_n(ram_select), .ebus_ram_we_n(ram_write),
        .ebus_cart_ce_n(cart_select), .audio_l(audio_l), .audio_r(audio_r), .cassette_out(), .cassette_in(1'b1),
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
        if ({audio_l, audio_r} !== 2'b00)
            $fatal(1, "Audio was driven without a bus grant");
        if (spi_select && spi_miso !== 1'bz)
            $fatal(1, "The FPGA drove SPI MISO while deselected");
    end

    // Count the actual browser requests while the bus-isolation test keeps
    // the browser and loader in reset.
    integer opens = 0, resumes = 0, page_ups = 0, page_downs = 0;
    always @(posedge sysclk) begin
        if (dut.browser_open) opens <= opens + 1;
        if (dut.browser_resume) resumes <= resumes + 1;
        if (dut.browser.page_up) page_ups <= page_ups + 1;
        if (dut.browser.page_down) page_downs <= page_downs + 1;
    end

    reg [7:0] response;
    localparam [127:0] ATARI_NAME = {"Atari 2600", 48'h0};
    integer name_byte;
    localparam [63:0] C_KEY = 64'h1 << 36, THREE_KEY = 64'h1 << 48,
                      SELECT_KEY = 64'h1 << 50, TWO_KEY = 64'h1 << 56,
                      RESET_KEY = 64'h1 << 58, CTRL_KEY = 64'h1 << 61;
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

    task expect_switches(input [63:0] pressed, input [7:0] expected);
        begin
            keyboard(~pressed);
            #1200;
            expect_console_switches(expected);
        end
    endtask

    task expect_console_switches(input [7:0] expected);
        if (dut.console.console_switches !== expected)
            $fatal(1, "SWCHB was %h, expected %h (keys %h, HC1 %h, HC2 %h)",
                   dut.console.console_switches, expected, dut.keys, hc_one, hc_two);
    endtask

    task physical_pads(input [7:0] one, two);
        begin
            hc_one = one;
            hc_two = two;
            #1800;
        end
    endtask

    task esp_pads(input [7:0] one, two);
        begin
            select(8'h11);
            exchange(one);
            exchange(two);
            deselect();
            #1200;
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

    task keyboard_character(input [7:0] value);
        begin
            select(8'h12);
            exchange(value);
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
        exchange(0);
        if (response !== 8'h00) $fatal(1, "Unexpected core major version %h", response);
        exchange(0);
        if (response !== 8'h14) $fatal(1, "Unexpected core minor version %h", response);
        deselect();
        select(8'hF9);
        exchange(0);
        for (name_byte = 15; name_byte >= 8; name_byte = name_byte - 1) begin
            exchange(0);
            if (response !== ATARI_NAME[name_byte * 8 +: 8]) $fatal(1, "Unexpected first half of core name");
        end
        deselect();
        select(8'hFA);
        exchange(0);
        for (name_byte = 7; name_byte >= 0; name_byte = name_byte - 1) begin
            exchange(0);
            if (response !== ATARI_NAME[name_byte * 8 +: 8]) $fatal(1, "Unexpected padded core name");
        end
        deselect();
        if (dut.console.console_switches !== 8'h3F) $fatal(1, "Switch defaults were not Color / B / B");

        select(8'h10);
        repeat (6) exchange(8'hFF);
        exchange(8'hEF); // Space, matrix index 52.
        exchange(8'hFF);
        deselect();
        #1200;
        if (dut.joystick !== 5'b11110) $fatal(1, "Space did not map to fire");

        keyboard(~(64'h1 << 55));
        keyboard_character(8'h09); // Stock keyboard sends Tab through both interfaces.
        keyboard_character(8'h92); // F11.
        if (dut.help_requested !== 1'b0) $fatal(1, "Tab or F11 opened Help");
        keyboard(64'hFFFFFFFFFFFFFFFF);
        keyboard_character(8'h93);
        if (dut.help_requested !== 1'b1) $fatal(1, "F12 did not open Help");
        keyboard(64'hFFFFFFFFFFFFFFFF);
        if (dut.help_requested !== 1'b1) $fatal(1, "A keyboard-matrix update toggled Help again");
        expect_switches(C_KEY | SELECT_KEY | RESET_KEY, 8'h3F);
        keyboard(~((64'h1 << 61) | (64'h1 << 55)));
        keyboard_character(8'h93);
        if (dut.help_requested !== 1'b1) $fatal(1, "Ctrl+Tab or Ctrl+F12 toggled the Atari Help panel");
        keyboard(64'hFFFFFFFFFFFFFFFF);
        keyboard_character(8'h93);
        if (dut.help_requested !== 1'b0) $fatal(1, "F12 did not close Help");
        force dut.browser_visible = 1'b1;
        keyboard_character(8'h93);
        if (dut.help_requested !== 1'b0) $fatal(1, "F12 interrupted the cartridge selector");
        release dut.browser_visible;
        expect_switches(CTRL_KEY | C_KEY, 8'h3F);
        expect_switches(0, 8'h3F);
        expect_switches(C_KEY, 8'h37);
        expect_switches(C_KEY, 8'h37);
        expect_switches(TWO_KEY, 8'h77);
        expect_switches(THREE_KEY, 8'hF7);
        expect_switches(SELECT_KEY, 8'hF5);
        expect_switches(SELECT_KEY | RESET_KEY, 8'hF4);
        expect_switches(RESET_KEY, 8'hF6);
        expect_switches(0, 8'hF7);
        expect_switches(RESET_KEY, 8'hF6);
        if (dut.console_reset) $fatal(1, "The Game Reset switch incorrectly reset the CPU");
        expect_switches(0, 8'hF7);
        keyboard(~(64'h1 << 52));

        esp_pads(8'hFD, 8'hBE); // P1 Right, P2 Down and Fire.
        if (dut.joystick !== 5'b01110) $fatal(1, "ESP controller did not map to Right");
        if (dut.console.paddle_disc !== 2'b11) $fatal(1, "ESP Right looked like a wired disc press");
        if (dut.joystick_two !== 5'b11010) $fatal(1, "ESP controller 2 did not map to its own port");
        if (dut.menu_pad !== 4'b1111) $fatal(1, "Player 2 input leaked into selector navigation");

        physical_pads(8'hFB, 8'hF7); // P1 Up, P2 Left.
        if (dut.joystick !== 5'b01100) $fatal(1, "A physical controller did not map to Up");
        if (dut.joystick_two !== 5'b10010) $fatal(1, "Physical controller 2 did not add its own Left input");
        if (dut.menu_pad !== 4'b1101) $fatal(1, "Selector navigation did not stay on Player 1");

        select(8'h01);
        exchange(0);
        deselect();
        #1200;
        if (dut.console_reset !== 1'b1) $fatal(1, "SPI reset was not applied");
        #6000;
        if (dut.console_reset !== 1'b0) $fatal(1, "SPI reset did not release");
        if (dut.console.console_switches !== 8'hF7) $fatal(1, "Warm reset changed the latched switches");
        expect_switches(C_KEY | TWO_KEY | THREE_KEY, 8'h3F);
        expect_switches(0, 8'h3F);

        esp_pads(IDLE, IDLE);
        physical_pads(K1 & 8'hF9, K4 & 8'hF6);
        if (dut.joystick !== 5'b01100 || dut.joystick_two !== 5'b10010)
            $fatal(1, "K1 and K4 did not fire with diagonal movement");
        if (dut.console.paddle_disc !== 2'b01) $fatal(1, "Wired Right did not reach the paddle input");
        physical_pads(K4, K1);
        if (dut.joystick !== 5'b11110 || dut.joystick_two !== 5'b11110 || dut.menu_pad !== 4'b1110)
            $fatal(1, "K4 did not fire or act as Player 1's selector input");
        if (dut.console.paddle_disc !== 2'b11) $fatal(1, "Wired Fire looked like a disc press");

        physical_pads(K2, K3);
        expect_console_switches(8'h3C);
        if (dut.joystick !== 5'h1F || dut.joystick_two !== 5'h1F || dut.menu_pad !== 4'hF)
            $fatal(1, "Console keys leaked into movement or Fire");
        physical_pads(K2, K2);
        expect_console_switches(8'h3D);
        physical_pads(IDLE, K2);
        expect_console_switches(8'h3D);
        physical_pads(K3, IDLE);
        expect_console_switches(8'h3E);
        if (dut.console_reset) $fatal(1, "K3 reset the CPU instead of the console switch");
        physical_pads(IDLE, IDLE);
        expect_console_switches(8'h3F);

        // Unstable contacts and mixed keypad codes must not toggle anything.
        hc_one = K6;
        #150;
        physical_pads(IDLE, IDLE);
        expect_console_switches(8'h3F);
        physical_pads(K2 & K5, K3 & K6);
        expect_console_switches(8'h3F);
        if (dut.joystick !== 5'h1F || dut.joystick_two !== 5'h1F || opens != 0)
            $fatal(1, "A mixed keypad code produced an input");

        physical_pads(K6, IDLE);
        expect_console_switches(8'h7F);
        physical_pads(K6, K6);
        expect_console_switches(8'hFF);
        physical_pads(IDLE, K6);
        expect_console_switches(8'hFF);
        physical_pads(K6, K6);
        expect_console_switches(8'hBF);
        physical_pads(K6, IDLE);
        physical_pads(IDLE, K6);
        expect_console_switches(8'h3F);
        if (dut.joystick_two !== 5'h1F) $fatal(1, "K6 moved Player 2 down");

        physical_pads(8'hFB, IDLE);
        esp_pads(8'h7F, K3);
        expect_console_switches(8'h3E);
        if (dut.joystick !== 5'b11101 || dut.joystick_two !== 5'h1F)
            $fatal(1, "The ESP pad code interfered with the physical pad");
        esp_pads(IDLE, IDLE);
        expect_console_switches(8'h3F);

        physical_pads(IDLE, K5);
        if (opens != 1 || resumes != 0 || dut.joystick_two !== 5'h1F)
            $fatal(1, "Player 2's K5 did not open the browser without a Right input");
        force dut.browser_visible = 1'b1;
        physical_pads(K5, K5);
        physical_pads(K5, IDLE);
        if (opens != 1 || resumes != 0) $fatal(1, "Overlapping or held K5 presses retriggered");
        physical_pads(IDLE, IDLE);
        physical_pads(K5, K5);
        if (opens != 1 || resumes != 1) $fatal(1, "Simultaneous K5 presses did not resume once");
        physical_pads(K2, K6);
        expect_console_switches(8'h3F);
        physical_pads(IDLE, IDLE);
        release dut.browser_visible;
        esp_pads(K5, IDLE);
        if (opens != 2 || resumes != 1) $fatal(1, "Player 1's ESP K5 did not reopen the browser");
        esp_pads(IDLE, IDLE);

        keyboard(~(64'h1 << 39));
        keyboard(~(64'h1 << 39)); // A held Page Down must generate only one jump.
        if (page_ups != 0 || page_downs != 1) $fatal(1, "Page Down did not reach the selector once");
        keyboard(~(64'h1 << 38));
        if (page_ups != 1 || page_downs != 1) $fatal(1, "Page Up did not reach the selector");

        select(8'h20);
        deselect();
        select(8'h22);
        exchange(8'h00);
        exchange(8'h20);
        exchange(8'hA5);
        deselect();
        #1200;
        $display("PASS: ESP core info, keyboard and controller input, Help shortcuts and reset without a bus grant");
        $display("PASS: SWCHB defaults, independent toggles, held keys, momentary Select and Game Reset, and warm reset");
        $display("PASS: K1/K4 Fire, shared K2/K3/K5, independent K6, and keypad input isolation");
        $display("PASS: PgUp and PgDn keyboard packets reach the selector once per press");
        $display("PASS: F12 keyboard-buffer character toggles Help; Tab and the selector keep their own input");
        $display("PASS: board audio pins stay silent without a bus grant");
        $finish;
    end

    initial #2000000 $fatal(1, "Board SPI simulation timed out");
endmodule

// The board test substitutes only the vendor clock primitives and VHDL endpoints.
module aqp_clkctrl(input clk_in, input video_mode, output clk_out, output video_clk);
    assign clk_out = clk_in;
    assign video_clk = clk_in;
endmodule

module BUFG(input I, output O);
    assign O = I;
endmodule

module atari_console(input clk, reset, pause, input [4:0] joystick, joystick_two, output [6:0] color_index,
                     input [7:0] console_switches,
                     input sram_active, input [3:0] cart_mode, cart_last_bank, input cart_slot, cart_paddle, cart_night_driver,
                     input [1:0] paddle_disc,
                     input [7:0] sram_data, output [14:0] sram_address, output sram_read_ram,
                     output ram_write, ram_write_slot, output [10:0] ram_write_address, output [7:0] ram_write_data,
                     output hblank, vblank, vsync, output [4:0] audio_sample);
    assign color_index = 0;
    assign sram_address = 0;
    assign {sram_read_ram, ram_write, ram_write_slot, ram_write_address, ram_write_data} = 0;
    assign {hblank, vblank, vsync} = 3'b110;
    assign audio_sample = 5'd12;
endmodule
