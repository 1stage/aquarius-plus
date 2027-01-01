// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module sd_cart_tb;
    reg clk = 0, booting = 1, has_z80 = 1, busack_n = 1;
    always #9 clk = !clk;

    wire request_n, owned, load_tx, esp_tx, load_cts, esp_cts;
    wire cart_write, cart_ready, loaded, done, cart_slot, write_slot;
    wire commit;
    wire [1:0] result;
    wire [3:0] cart_mode;
    wire cart_paddle, cart_night_driver;
    reg [4:0] required_mode = 16;
    reg [3:0] image_type = 0;
    wire [14:0] cart_address;
    wire [7:0] cart_data, read_data;
    reg [14:0] read_address = 0;
    wire cart_write_ram;
    reg start = 0, read_ram = 0, game_write = 0, game_write_slot = 0;
    reg [10:0] game_address = 0;
    reg [7:0] game_data = 0;
    localparam NEW_CART = "/cores/2600/roms/Subfolder/Replacement.a26";
    localparam NEW_BYTES = $bits(NEW_CART) / 8;
    wire [9:0] path_index;
    wire [7:0] path_byte = NEW_CART[(NEW_BYTES - 1 - path_index) * 8 +: 8];

    wire [15:0] address_bus;
    wire [7:0] data_bus;
    wire read_n, write_n, memory_request_n;
    wire ce_n, we_n;
    wire [4:0] bank;
    assign address_bus = has_z80 && busack_n ? 16'hcafe : 16'bz;

    atari_sd_loader #(.STARTUP_CYCLES(64), .TIMEOUT_CYCLES(8192)) loader (
        .clk(clk), .reset(booting || !owned), .esp_tx(load_tx), .esp_rx(esp_tx),
        .esp_rts(esp_cts), .esp_cts(load_cts), .cart_ready(cart_ready),
        .cart_write(cart_write), .cart_address(cart_address), .cart_data(cart_data), .cart_write_ram(cart_write_ram),
        .cart_loaded(loaded), .cart_mode(cart_mode), .cart_paddle(cart_paddle),
        .cart_night_driver(cart_night_driver), .cart_done(done),
        .cart_slot(cart_slot), .write_slot(write_slot), .cart_commit(commit), .cart_result(result),
        .start(start), .path_length(10'(NEW_BYTES)), .required_mode(required_mode), .path_index(path_index), .path_data(path_byte),
        .dir_tx(9'd0), .dir_send(1'b0), .dir_ready(), .dir_rx(), .dir_receive(), .uart_error()
    );
    atari_cart_sram sram (
        .clk(clk), .booting(booting), .has_z80(has_z80), .ebus_busack_n(busack_n),
        .ebus_busreq_n(request_n), .ebus_a(address_bus), .ebus_d(data_bus),
        .ebus_rd_n(read_n), .ebus_wr_n(write_n), .ebus_mreq_n(memory_request_n),
        .ebus_ba(bank), .ebus_ram_ce_n(ce_n), .ebus_ram_we_n(we_n), .bus_owned(owned),
        .cart_write(cart_write), .cart_ready(cart_ready), .cart_address(cart_address),
        .cart_data(cart_data), .cart_write_ram(cart_write_ram), .cart_loaded(loaded),
        .cart_slot(cart_slot), .write_slot(write_slot), .read_address(read_address), .read_data(read_data),
        .read_ram(read_ram), .game_write(game_write), .game_write_slot(game_write_slot),
        .game_write_address(game_address), .game_write_data(game_data)
    );

    wire [7:0] slow_bus, fast_bus;
    wire [18:0] memory_address = {bank, address_bus[13:0]};
    is61c5128as slow (.A(memory_address), .IO(slow_bus), .CE_n(ce_n || !has_z80), .OE_n(read_n), .WE_n(we_n));
    is61lv5128al fast (.A(memory_address), .IO(fast_bus), .CE_n(ce_n || has_z80), .OE_n(read_n), .WE_n(we_n));
    tranif1 slow_io[7:0] (data_bus, slow_bus, has_z80);
    tranif0 fast_io[7:0] (data_bus, fast_bus, has_z80);
    integer writes = 0, clears = 0, game_writes = 0;
    reg game_is_writing = 0;
    time strobe_started, read_released = 0, drive_released = 0;
    always @(posedge read_n) read_released = $time;
    always @(negedge sram.drive_data) drive_released = $time;
    always @(posedge sram.drive_data) begin
        if (read_n !== 1'b1 || $time - read_released < 30)
            $fatal(1, "The FPGA drove data before SRAM released the read bus");
    end
    always @(negedge read_n) begin
        if (sram.drive_data || (drive_released != 0 && $time - drive_released < 30))
            $fatal(1, "SRAM drove data before the FPGA released the write bus");
    end
    always @(negedge we_n) begin
        strobe_started = $time;
        #1;
        if (!owned || ce_n || write_n || !read_n || memory_request_n || !sram.drive_data)
            $fatal(1, "Invalid SRAM write cycle: owned=%b ce=%b wr=%b rd=%b mreq=%b bank=%d",
                   owned, ce_n, write_n, read_n, memory_request_n, bank);
        if (game_is_writing) begin
            if (bank !== 5'd27 || address_bus !== {4'b0, game_write_slot, game_address} || data_bus !== game_data)
                $fatal(1, "A console write addressed the wrong cartridge RAM");
        end else if (bank == 27) begin
            if (address_bus !== {4'b0, write_slot, clears[10:0]} || data_bus !== 8'b0)
                $fatal(1, "The loader changed RAM outside the incoming cartridge");
        end else if (bank != (write_slot ? (writes >= 16384 ? 28 : 29) : (writes >= 16384 ? 30 : 31))) begin
            $fatal(1, "A ROM write addressed the wrong cartridge slot");
        end
    end
    always @(posedge we_n) begin
        if (!ce_n) begin
            if ($time - strobe_started < 60) $fatal(1, "SRAM write pulse was too short");
            if (game_is_writing) game_writes = game_writes + 1;
            else if (bank == 27) clears = clears + 1;
            else writes = writes + 1;
        end
    end

    wire peer_full, peer_empty, peer_overflow, peer_error;
    wire [8:0] peer_rx;
    reg [8:0] peer_tx = 0;
    reg peer_send = 0, peer_read = 0;
    aqp_esp_uart peer (
        .clk(clk), .reset(booting), .txfifo_data(peer_tx), .txfifo_wr(peer_send),
        .txfifo_full(peer_full), .rxfifo_data(peer_rx), .rxfifo_rd(peer_read),
        .rxfifo_empty(peer_empty), .rxfifo_overflow(peer_overflow), .rx_framing_error(peer_error),
        .esp_tx(esp_tx), .esp_rx(load_tx), .esp_rts(load_cts), .esp_cts(esp_cts)
    );
    always @(negedge clk) if (peer_overflow || peer_error) $fatal(1, "ESP UART peer lost data");

    task expect_word(input [8:0] expected);
        begin
            @(negedge clk);
            while (peer_empty) @(negedge clk);
            peer_read = 1;
            @(negedge clk);
            peer_read = 0;
            if (peer_rx !== expected) $fatal(1, "UART word %h expected %h", peer_rx, expected);
        end
    endtask

    task selected_load(input [15:0] length, input [4:0] expected, input [1:0] bad_vector, input bad_close);
        integer i, payload;
        reg old_commit, old_slot;
        begin
            @(negedge clk);
            writes = 0;
            clears = 0;
            old_commit = commit;
            old_slot = cart_slot;
            start = 1;
            @(negedge clk);
            start = 0;
            expect_word(9'h100);
            expect_word(9'h010);
            expect_word(9'h000);
            for (i = NEW_BYTES - 1; i >= 0; i = i - 1)
                expect_word({1'b0, NEW_CART[i * 8 +: 8]});
            expect_word(0);
            send_byte(5);
            expect_word(9'h100);
            expect_word(9'h012);
            expect_word(9'h005);
            expect_word(9'h001);
            expect_word(9'h080);
            send_byte(0);
            send_byte(length[7:0]);
            send_byte(length[15:8]);
            payload = length >= 10240 && length <= 10496 ? 10240 : int'(length);
            for (i = 0; i < length; i = i + 1)
                send_byte(i[11:0] == 12'hFFD && bad_vector == 1 ? 8'd0 : byte_at(i));
            expect_word(9'h100);
            expect_word(9'h011);
            expect_word(9'h005);
            if (!loaded || commit !== old_commit || cart_slot !== old_slot)
                $fatal(1, "Replaced the active cartridge before closing the file");
            send_byte(bad_close ? 8'hFF : 8'h00);
            wait (done);
            if (expected == 16) begin
                if (result !== 2 || !loaded || commit !== old_commit || cart_slot !== old_slot)
                    $fatal(1, "A rejected replacement changed the active cartridge");
                if (writes != (bad_vector || bad_close ? payload : 0) || clears != 0)
                    $fatal(1, "Incorrect write count for rejected replacement");
            end else begin
                if (result !== 1 || !loaded || commit === old_commit || cart_slot === old_slot || cart_mode !== expected)
                    $fatal(1, "The replacement did not commit to the alternate slot");
                if (writes != payload || clears != ram_bytes(expected[3:0]))
                    $fatal(1, "Replacement transfer was incomplete");
                if (!read_ram) begin
                    read_address = payload - 1;
                    #90;
                    if (read_data !== byte_at(payload - 1))
                        $fatal(1, "The replacement's read data did not come from its SRAM slot");
                end
            end
        end
    endtask

    task test_dpc_loads;
        begin
            required_mode = 16;
            image_type = 15;
            selected_load(10495, 15, 0, 0);
            required_mode = 15;
            selected_load(10240, 15, 0, 0);
            selected_load(10496, 15, 0, 0);
            selected_load(10239, 16, 0, 0);
            selected_load(10497, 16, 0, 0);
            selected_load(10240, 16, 1, 0);
            image_type = 12;
            selected_load(10240, 16, 2, 0);
            $display("PASS: DPC size detection, explicit .dpc, trailer limits, and reset-vector rejection");
        end
    endtask

    task send_byte(input [7:0] value);
        begin
            @(negedge clk);
            while (peer_full) @(negedge clk);
            peer_tx = {1'b0, value};
            peer_send = 1;
            @(negedge clk);
            peer_send = 0;
        end
    endtask

    localparam PATH = "/cores/2600/roms/CART.BIN";
    task begin_load(input external_cpu);
        integer i;
        begin
            @(negedge clk);
            booting = 1;
            has_z80 = external_cpu;
            busack_n = 1;
            writes = 0;
            clears = 0;
            read_ram = 0;
            repeat (8) @(negedge clk);
            booting = 0;
            if (external_cpu) begin
                repeat (20) @(negedge clk);
                if (request_n !== 0 || owned || ce_n !== 1 || we_n !== 1 || address_bus !== 16'hcafe)
                    $fatal(1, "FPGA contended with a Z80 before it granted the bus");
                busack_n = 0;
            end
            expect_word(9'h100);
            expect_word(9'h010);
            expect_word(9'h000);
            for (i = $bits(PATH) / 8 - 1; i >= 0; i = i - 1)
                expect_word({1'b0, PATH[i * 8 +: 8]});
            expect_word(9'h000);
        end
    endtask

    reg [7:0] controller_rom [0:2047];
    string controller_file;

    function [7:0] byte_at(input [15:0] offset);
        begin
            byte_at = offset[7:0] ^ offset[11:4] ^ {5'b0, offset[14:12]};
            if (offset[9:0] == 10'h3FD) byte_at = 8'hF0;
            if (image_type == 7) byte_at = controller_rom[offset[10:0]];
            if (image_type == 8 && offset[11:8] == 0) byte_at = {1'b0, offset[6:0]};
            if (image_type == 11) begin
                case (offset)
                    16'h0100, 16'h0103, 16'h0106: byte_at = 8'hAD;
                    16'h0101: byte_at = 8'hE2;
                    16'h0104: byte_at = 8'hEA;
                    16'h0107: byte_at = 8'hF3;
                    16'h0102, 16'h0105, 16'h0108: byte_at = 8'hFF;
                    default: ;
                endcase
            end
            if (image_type == 13) begin
                case (offset)
                    16'h1900, 16'h1904: byte_at = 8'hA9;
                    16'h1901: byte_at = 8'd1;
                    16'h1905: byte_at = 8'd2;
                    16'h1902, 16'h1906: byte_at = 8'h85;
                    16'h1903, 16'h1907: byte_at = 8'h3F;
                    default: ;
                endcase
            end
            if (image_type == 14) begin
                case (offset)
                    16'h1B00, 16'h1B03, 16'h1B06: byte_at = 8'h2C;
                    16'h1B01: byte_at = 8'hE4;
                    16'h1B04: byte_at = 8'hE5;
                    16'h1B07: byte_at = 8'hE6;
                    16'h1B02, 16'h1B05, 16'h1B08: byte_at = 8'hFF;
                    16'h1FFD: byte_at = 8'hFA;
                    default: ;
                endcase
            end
            if (image_type == 15 && offset == 16'h1FFC) byte_at = 8'h80;
            if (image_type == 12 && offset == 16'h1FFC) byte_at = 8'h20;
        end
    endfunction

    function integer ram_bytes(input [3:0] mode);
        ram_bytes = mode == 14 ? 2048 : mode == 6 || (mode >= 8 && mode <= 10) ? 256 : 0;
    endfunction

    task test_image(input [15:0] length, input should_load, input [3:0] expected_mode);
        integer i;
        reg [18:0] sram_offset;
        begin
            send_byte(5);
            expect_word(9'h100);
            expect_word(9'h012);
            expect_word(9'h005);
            expect_word(9'h001);
            expect_word(9'h080);
            send_byte(0);
            send_byte(length[7:0]);
            send_byte(length[15:8]);
            for (i = 0; i < length; i = i + 1) send_byte(byte_at(i));
            expect_word(9'h100);
            expect_word(9'h011);
            expect_word(9'h005);
            if (loaded) $fatal(1, "Selected an incomplete transfer");
            send_byte(0);
            wait (done);
            if (loaded !== should_load || writes != (should_load ? length : 0) ||
                clears != (should_load ? ram_bytes(expected_mode) : 0))
                $fatal(1, "Incorrect result for a %d-byte cartridge", length);
            if (should_load) begin
                if (cart_mode !== expected_mode) $fatal(1, "Incorrect mapper for %d bytes", length);
                for (i = 0; i < length; i = i + 1) begin
                    sram_offset = {i[14] ? 5'd30 : 5'd31, i[13:0]};
                    if ((has_z80 ? slow.mem[sram_offset] : fast.mem[sram_offset]) !== byte_at(i))
                        $fatal(1, "Mismatched cartridge byte %d", i);
                end
                read_address = length - 1;
                #90;
                if (read_data !== byte_at(length - 1)) $fatal(1, "Could not read the loaded SRAM cartridge");
            end
        end
    endtask

    task write_from_game(input slot, input [10:0] address, input [7:0] data);
        integer old_writes;
        begin
            @(negedge clk);
            game_write_slot = slot;
            game_address = address;
            game_data = data;
            game_is_writing = 1;
            old_writes = game_writes;
            game_write = !game_write;
            repeat (30) @(negedge clk);
            game_is_writing = 0;
            if (game_writes != old_writes + (slot == cart_slot))
                $fatal(1, "The SRAM accepted a stale request or lost a console write");
        end
    endtask

    task expect_ram(input [10:0] address, input [7:0] data);
        begin
            read_ram = 1;
            read_address = {4'b0, address};
            #90;
            if (read_data !== data)
                $fatal(1, "Cartridge RAM byte %h was %h; expected %h", address, read_data, data);
        end
    endtask

    initial begin
        if ($test$plusargs("dpc_only")) begin
            begin_load(1);
            test_image(4096, 1, 0);
            test_dpc_loads;
            $finish;
        end
        if ($value$plusargs("night_rom=%s", controller_file)) begin
            $readmemh(controller_file, controller_rom);
            image_type = 7;
            begin_load(1);
            test_image(2048, 1, 1);
            if ({cart_paddle, cart_night_driver} !== 2'b11)
                $fatal(1, "Night Driver did not select its paddle range");
            image_type = 0;
            selected_load(2048, 16, 0, 1);
            if ({cart_paddle, cart_night_driver} !== 2'b11)
                $fatal(1, "A failed load changed the Night Driver paddle range");
            selected_load(2048, 1, 0, 0);
            if ({cart_paddle, cart_night_driver} !== 2'b00)
                $fatal(1, "An ordinary cartridge retained the Night Driver paddle range");
            if (!$value$plusargs("kaboom_rom=%s", controller_file))
                $fatal(1, "Supply +kaboom_rom to check the switch between paddle ranges");
            $readmemh(controller_file, controller_rom);
            image_type = 7;
            selected_load(2048, 1, 0, 0);
            if ({cart_paddle, cart_night_driver} !== 2'b10)
                $fatal(1, "Kaboom did not select its own paddle range");
            $display("PASS: stock UART selects the Night Driver and Kaboom ranges, preserves Night Driver on failed load, and clears paddle mode for a regular cart");
            $finish;
        end
        if ($value$plusargs("paddle_rom=%s", controller_file)) begin
            $readmemh(controller_file, controller_rom);
            image_type = 7;
            begin_load(1);
            test_image(2048, 1, 1);
            if ({cart_paddle, cart_night_driver} !== 2'b10) $fatal(1, "Kaboom did not enable its paddle range");
            image_type = 0;
            selected_load(2048, 16, 0, 1);
            if (cart_paddle !== 1) $fatal(1, "A failed load cleared the paddle");
            selected_load(2048, 1, 0, 0);
            if (cart_paddle !== 0) $fatal(1, "An ordinary cartridge retained the paddle");
            image_type = 7;
            selected_load(2048, 16, 0, 1);
            if (cart_paddle !== 0) $fatal(1, "A failed Kaboom load enabled the paddle");
            selected_load(2048, 1, 0, 0);
            if (cart_paddle !== 1) $fatal(1, "Reloading Kaboom did not enable the paddle");
            $display("PASS: stock UART identifies Kaboom as a paddle cartridge and changes controls only on commit");
            $finish;
        end
        if ($value$plusargs("indy_rom=%s", controller_file)) begin
            $readmemh(controller_file, controller_rom);
            image_type = 7;
            begin_load(1);
            test_image(2048, 1, 7);
            required_mode = 16;
            selected_load(2048, 16, 0, 1);
            if (cart_mode !== 7)
                $fatal(1, "Rejected replacement cleared the driving controller mode");
            image_type = 0;
            selected_load(2048, 1, 0, 0);
            image_type = 7;
            selected_load(2048, 7, 0, 0);
            $display("PASS: original Indy 500 enables driving inputs, failed load preserves them, ordinary 2 KiB disables them");
            $finish;
        end
        begin_load(1);
        test_image(4096, 1, 0);
        required_mode = 2;
        selected_load(4096, 16, 0, 0);
        selected_load(8192, 16, 1, 0);
        selected_load(8192, 2, 0, 0);
        busack_n = 1;
        #1;
        if (owned || ce_n !== 1 || we_n !== 1 || address_bus !== 16'hcafe)
            $fatal(1, "The SRAM bus was not released after loss of BUSACK");

        begin_load(0);
        test_image(1024, 1, 5);
        begin_load(0);
        test_image(2048, 1, 1);
        begin_load(1);
        test_image(8192, 1, 2);
        begin_load(0);
        test_image(16384, 1, 3);
        begin_load(1);
        test_image(32768, 1, 4);
        begin_load(1);
        test_image(32769, 0, 0);
        begin_load(0);
        image_type = 8;
        test_image(8192, 1, 8);
        expect_ram(8'h7F, 0);
        write_from_game(cart_slot, 8'h7F, 8'h5A);
        expect_ram(8'h7F, 8'h5A);

        begin_load(1);
        image_type = 0;
        test_image(12288, 1, 6);
        expect_ram(8'hFE, 0);
        write_from_game(cart_slot, 8'hFE, 8'hA5);
        expect_ram(8'hFE, 8'hA5);
        required_mode = 6;
        selected_load(12288, 16, 0, 1);
        expect_ram(8'hFE, 8'hA5);
        selected_load(12288, 6, 0, 0);
        expect_ram(8'hFE, 0);
        if (slow.mem[{5'd27, 14'h00FE}] !== 8'hA5)
            $fatal(1, "Selecting a replacement cleared the previous cartridge's RAM");
        write_from_game(!cart_slot, 8'hFE, 8'hFF);
        expect_ram(8'hFE, 0);
        write_from_game(cart_slot, 8'hFE, 8'hC3);
        expect_ram(8'hFE, 8'hC3);

        begin_load(0);
        image_type = 11;
        test_image(8192, 1, 11);
        begin_load(0);
        image_type = 13;
        test_image(8192, 1, 13);
        begin_load(1);
        image_type = 14;
        test_image(8192, 1, 14);
        expect_ram(11'h7FF, 0);
        write_from_game(cart_slot, 11'h7FF, 8'h59);
        expect_ram(11'h7FF, 8'h59);
        expect_ram(11'h3FF, 0);
        required_mode = 14;
        selected_load(8192, 14, 0, 0);
        expect_ram(11'h7FF, 0);
        if (slow.mem[{5'd27, 14'h07FF}] !== 8'h59)
            $fatal(1, "Selecting a new E7 cartridge changed the prior slot");
        test_dpc_loads;
        begin_load(0);
        send_byte(8'hff);
        wait (done);
        if (loaded || writes) $fatal(1, "A missing cartridge changed SRAM");
        $display("PASS: stock UART 1/2/4/8/12/16/32 KiB loads with Superchip, E0, 3F and E7 detection");
        $display("PASS: 10/25 ns SRAM turnaround, page crossing, per-slot cartridge RAM, failed replacement, and bus ownership");
        $finish;
    end

    initial #2800000000 $fatal(1, "SD cartridge test timed out");
endmodule
