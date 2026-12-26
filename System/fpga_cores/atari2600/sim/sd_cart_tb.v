// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module sd_cart_tb;
    reg clk = 0, booting = 1, has_z80 = 1, busack_n = 1;
    always #9 clk = !clk;

    wire request_n, owned, load_tx, esp_tx, load_cts, esp_cts;
    wire cart_write, cart_ready, loaded, mirror, done;
    wire [11:0] cart_address;
    wire [7:0] cart_data, read_data;
    reg [11:0] read_address = 0;

    wire [15:0] address_bus;
    wire [7:0] data_bus;
    wire read_n, write_n, memory_request_n;
    wire ce_n, we_n;
    wire [4:0] bank;
    assign address_bus = has_z80 && busack_n ? 16'hcafe : 16'bz;

    atari_sd_loader #(.STARTUP_CYCLES(64), .TIMEOUT_CYCLES(8192)) loader (
        .clk(clk), .reset(booting || !owned), .esp_tx(load_tx), .esp_rx(esp_tx),
        .esp_rts(esp_cts), .esp_cts(load_cts), .cart_ready(cart_ready),
        .cart_write(cart_write), .cart_address(cart_address), .cart_data(cart_data),
        .cart_loaded(loaded), .cart_mirror(mirror), .cart_done(done)
    );
    atari_cart_sram sram (
        .clk(clk), .booting(booting), .has_z80(has_z80), .ebus_busack_n(busack_n),
        .ebus_busreq_n(request_n), .ebus_a(address_bus), .ebus_d(data_bus),
        .ebus_rd_n(read_n), .ebus_wr_n(write_n), .ebus_mreq_n(memory_request_n),
        .ebus_ba(bank), .ebus_ram_ce_n(ce_n), .ebus_ram_we_n(we_n), .bus_owned(owned),
        .cart_write(cart_write), .cart_ready(cart_ready), .cart_address(cart_address),
        .cart_data(cart_data), .cart_loaded(loaded), .read_address(read_address), .read_data(read_data)
    );

    wire [7:0] slow_bus, fast_bus;
    wire [18:0] memory_address = {bank, address_bus[13:0]};
    is61c5128as slow (.A(memory_address), .IO(slow_bus), .CE_n(ce_n || !has_z80), .OE_n(read_n), .WE_n(we_n));
    is61lv5128al fast (.A(memory_address), .IO(fast_bus), .CE_n(ce_n || has_z80), .OE_n(read_n), .WE_n(we_n));
    tranif1 slow_io[7:0] (data_bus, slow_bus, has_z80);
    tranif0 fast_io[7:0] (data_bus, fast_bus, has_z80);
    integer writes = 0;
    time strobe_started;
    always @(negedge we_n) begin
        strobe_started = $time;
        #1;
        if (!owned || ce_n || write_n || !read_n || memory_request_n || bank != 31)
            $fatal(1, "Invalid SRAM write cycle: owned=%b ce=%b wr=%b rd=%b mreq=%b bank=%d",
                   owned, ce_n, write_n, read_n, memory_request_n, bank);
    end
    always @(posedge we_n) begin
        if (!ce_n) begin
            if ($time - strobe_started < 60) $fatal(1, "SRAM write pulse was too short");
            writes = writes + 1;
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

    localparam PATH = "/cores/2600sd/CART.BIN";
    task begin_load(input external_cpu);
        integer i;
        begin
            @(negedge clk);
            booting = 1;
            has_z80 = external_cpu;
            busack_n = 1;
            writes = 0;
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
            for (i = 21; i >= 0; i = i - 1)
                expect_word({1'b0, PATH[i * 8 +: 8]});
            expect_word(9'h000);
        end
    endtask

    task test_image(input [15:0] length, input should_load);
        integer i;
        begin
            send_byte(5);
            expect_word(9'h100);
            expect_word(9'h012);
            expect_word(9'h005);
            expect_word(9'h001);
            expect_word(9'h010);
            send_byte(0);
            send_byte(length[7:0]);
            send_byte(length[15:8]);
            for (i = 0; i < length; i = i + 1) send_byte(i[7:0] ^ i[11:4]);
            expect_word(9'h100);
            expect_word(9'h011);
            expect_word(9'h005);
            if (loaded) $fatal(1, "Selected an incomplete transfer");
            send_byte(0);
            wait (done);
            if (loaded !== should_load || writes != (should_load ? length : 0))
                $fatal(1, "Incorrect result for a %d-byte cartridge", length);
            if (should_load) begin
                if (mirror !== (length == 2048)) $fatal(1, "Incorrect 2 KiB mirroring flag");
                for (i = 0; i < length; i = i + 1)
                    if ((has_z80 ? slow.mem[19'h7c000 + i] : fast.mem[19'h7c000 + i]) !== (i[7:0] ^ i[11:4]))
                        $fatal(1, "Mismatched cartridge byte %d", i);
                read_address = length - 1;
                #90;
                i = length - 1;
                if (read_data !== (i[7:0] ^ i[11:4])) $fatal(1, "Could not read the loaded SRAM cartridge");
            end
        end
    endtask

    initial begin
        begin_load(1);
        test_image(4096, 1);
        busack_n = 1;
        #1;
        if (owned || ce_n !== 1 || we_n !== 1 || address_bus !== 16'hcafe)
            $fatal(1, "The SRAM bus was not released after loss of BUSACK");

        begin_load(0);
        test_image(2048, 1);
        begin_load(1);
        test_image(4097, 0);
        begin_load(0);
        send_byte(8'hff);
        wait (done);
        if (loaded || writes) $fatal(1, "A missing cartridge changed SRAM");
        $display("PASS: stock serial protocol, 2/4 KiB reads, oversized/missing fallback, and SRAM bus ownership");
        $finish;
    end

    initial #150000000 $fatal(1, "SD cartridge test timed out");
endmodule
