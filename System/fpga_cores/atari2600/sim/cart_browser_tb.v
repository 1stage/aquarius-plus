// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps

module cart_browser_tb;
    reg clk = 0, video_clk = 0, reset = 1;
    always #9 clk = !clk;
    always #31 video_clk = !video_clk;
    reg open_menu = 0, resume = 0, up = 0, down = 0, parent = 0, choose = 0, page_up = 0, page_down = 0;
    reg loaded = 1, done = 1;
    reg [1:0] result = 1;
    wire start_load, visible, busy, send, more, earlier;
    wire [4:0] mode;
    wire [2:0] status;
    wire [3:0] cursor, count;
    wire [7:0] directories, file_byte, video_entry_byte;
    wire [8:0] tx;
    wire [9:0] file_length, path_length;
    reg [9:0] file_index = 0;
    reg [10:0] display_address = 0;
    reg [7:0] rx = 0;
    reg receive = 0, ready = 1, uart_error = 0;
    atari_cart_browser #(.TIMEOUT_CYCLES(128)) dut (
        .clk(clk), .reset(reset), .open_menu(open_menu), .resume(resume),
        .up(up), .down(down), .parent(parent), .choose(choose), .page_up(page_up), .page_down(page_down),
        .cart_done(done), .cart_loaded(loaded), .cart_result(result), .start_load(start_load),
        .file_length(file_length), .file_mode(mode), .file_index(file_index), .file_byte(file_byte),
        .dir_tx(tx), .dir_send(send), .dir_ready(ready), .dir_receive(receive), .dir_rx(rx), .uart_error(uart_error),
        .visible(visible), .busy(busy), .status(status), .cursor(cursor), .count(count),
        .directories(directories), .more(more), .earlier(earlier), .path_length(path_length),
        .video_clk(video_clk), .video_entry_addr(display_address), .video_entry_byte(video_entry_byte),
        .video_path_addr(10'd0), .video_path_byte()
    );
    always @(posedge clk)
        if ((dut.write_name || dut.pad_name) && dut.video_list_enable[1])
            $fatal(1, "Directory storage was written while the video read port was enabled");

    reg [8:0] bytes [0:4095];
    integer sent = 0, read_index = 0;
    always @(posedge clk) if (send && ready) begin
        bytes[sent] = tx;
        sent = sent + 1;
    end

    task expect_word(input [8:0] expected);
        begin
            while (sent == read_index) @(negedge clk);
            if (bytes[read_index] !== expected)
                $fatal(1, "TX word %0d was %h, expected %h", read_index, bytes[read_index], expected);
            read_index = read_index + 1;
        end
    endtask

    task reply_byte(input [7:0] value);
        begin
            @(negedge clk);
            receive = 1;
            rx = value;
            @(negedge clk);
            receive = 0;
        end
    endtask

    task open_directory(input string path);
        integer i;
        begin
            expect_word(9'h100);
            expect_word(9'h016);
            for (i = 0; i < path.len(); i = i + 1)
                expect_word({1'b0, path[i]});
            expect_word(0);
            reply_byte(3);
        end
    endtask

    task get_entry;
        begin
            expect_word(9'h100);
            expect_word(9'h018);
            expect_word(3);
        end
    endtask

    task entry(input string name, input is_dir);
        integer j;
        begin
            get_entry();
            reply_byte(0);
            repeat (4) reply_byte(0);
            reply_byte({7'b0, is_dir});
            repeat (4) reply_byte(0);
            for (j = 0; j < name.len(); j = j + 1)
                reply_byte(name[j]);
            reply_byte(0);
        end
    endtask

    task close_directory(input send_eof);
        begin
            if (send_eof) begin
                get_entry();
                reply_byte(8'hFC);
            end
            expect_word(9'h100);
            expect_word(9'h017);
            expect_word(3);
            reply_byte(0);
            if (busy) $fatal(1, "Directory did not complete");
        end
    endtask

    task tap(input integer action);
        begin
            @(negedge clk);
            case (action)
                0: open_menu = 1;
                1: choose = 1;
                2: parent = 1;
                3: page_down = 1;
                4: page_up = 1;
                5: down = 1;
                6: resume = 1;
                7: up = 1;
            endcase
            @(negedge clk);
            {open_menu, choose, parent, page_down, page_up, down, resume, up} = 0;
        end
    endtask

    task expect_name(input [2:0] row, input string name);
        integer i;
        begin
            for (i = 0; i < name.len(); i = i + 1) begin
                display_address = {row, i[7:0]};
                repeat (4) @(negedge video_clk);
                if (video_entry_byte !== name[i])
                    $fatal(1, "Display name byte %0d was %h, expected %h", i, video_entry_byte, name[i]);
            end
        end
    endtask

    task expect_load(input string path, input [4:0] mapper, input [1:0] completion);
        integer i;
        begin
            while (!start_load) @(negedge clk);
            done = 0;
            if (file_length !== path.len() || mode !== mapper)
                $fatal(1, "%s selected length %0d / mapper %0d, expected %0d / %0d",
                       path, file_length, mode, path.len(), mapper);
            for (i = 0; i < path.len(); i = i + 1) begin
                file_index = i;
                #1;
                if (file_byte !== path[i])
                    $fatal(1, "File byte %0d was %h, expected %h", i, file_byte, path[i]);
            end
            @(negedge clk);
            repeat (4) @(negedge clk);
            result = completion;
            done = 1;
            repeat (3) @(negedge clk);
        end
    endtask

    string root = "/cores/2600/roms";
    string mapper_folder = "/cores/2600/roms/Hardware Checks";
    string deep, expected_path;
    string filename = "Long Cartridge Name With Mixed Case and Spaces.F8";
    function automatic string mapper_name(input integer index);
        case (index)
            0: return "1 KiB Mirror Check.a26";
            1: return "Activision FE Check.a26";
            2: return "CBS RAM Plus Check.a26";
            3: return "F4 Superchip Check.a26";
            4: return "F6 Superchip Check.a26";
            5: return "F8 Superchip Check.a26";
            6: return "Invalid Cartridge.a26";
            7: return "Joystick Ports Check.a26";
            8: return "M Network E7 12 KiB Check.a26";
            9: return "M Network E7 8 KiB Check.a26";
            10: return "M Network E7 Check.a26";
            11: return "Parker Brothers E0 Check.a26";
            12: return "Tigervision 3F 32 KiB Check.a26";
            13: return "Tigervision 3F 4 KiB Check.3f";
            14: return "Tigervision 3F Check.a26";
            default: return "Video Timing Check.a26";
        endcase
    endfunction

    task mapper_directory(input integer first_item);
        integer index;
        begin
            open_directory(mapper_folder);
            for (index = 0; index <= first_item + 8 && index < 16; index = index + 1) begin
                if (index == 4) entry("For reference.txt", 0);
                entry(mapper_name(index), 0);
            end
            close_directory(first_item + 8 >= 16);
        end
    endtask

    integer depth, item;
    initial begin
        repeat (4) @(negedge clk);
        reset = 0;
        repeat (4) @(negedge clk);
        if (visible || busy) $fatal(1, "CART.BIN autoload did not remain the startup path");
        tap(0);
        open_directory(root);
        entry("..", 1);
        entry("../escape.a26", 1);
        entry("bad\\leaf", 1);
        entry("Fold?er", 1);
        entry("readme.txt", 0);
        entry("Subfolder", 1);
        for (item = 0; item < 7; item = item + 1) entry("Earlier.bin", 0);
        entry("Later.A26", 0);
        close_directory(0);
        if (count !== 8 || !more || earlier || cursor !== 1 || directories[0] !== 1)
            $fatal(1, "First page or root cursor is incorrect");
        expect_name(0, "Subfolder");
        tap(2);
        repeat (6) @(negedge clk);
        if (sent != read_index || path_length != 0 || cursor != 1) $fatal(1, "Parent escaped roms");

        tap(3);
        open_directory(root);
        entry("Subfolder", 1);
        for (item = 0; item < 7; item = item + 1) entry("Earlier.bin", 0);
        entry("Later.A26", 0);
        close_directory(1);
        if (!earlier || more || count !== 2 || cursor !== 1)
            $fatal(1, "An incomplete final page should begin with the previous bottom entry");
        expect_name(0, "Earlier.bin");
        expect_name(1, "Later.A26");
        tap(3);
        if (busy || cursor !== 1 || sent != read_index)
            $fatal(1, "Page Down at the end should do nothing");
        tap(4);
        open_directory(root);
        entry("Subfolder", 1);
        for (item = 0; item < 7; item = item + 1) entry("Earlier.bin", 0);
        entry("Later.A26", 0);
        close_directory(0);
        if (earlier || count !== 8 || cursor !== 8)
            $fatal(1, "Page Up should return the overlap to the last row and select it");
        expect_name(7, "Earlier.bin");
        tap(4);
        if (busy || cursor !== 8 || sent != read_index)
            $fatal(1, "Page Up at the start should do nothing");
        repeat (7) tap(7);

        deep = root;
        for (depth = 1; depth <= 5; depth = depth + 1) begin
            tap(1);
            deep = {deep, "/Subfolder"};
            open_directory(deep);
            if (depth < 5) entry("Subfolder", 1);
            else entry(filename, 0);
            close_directory(1);
            if (path_length != deep.len() - root.len()) $fatal(1, "Nested path length mismatched");
        end
        expect_name(0, filename);
        tap(1);
        expected_path = {deep, "/", filename};
        expect_load(expected_path, 4'd2, 2'd2);
        if (!visible || status != 3 || path_length != deep.len() - root.len())
            $fatal(1, "A bad load corrupted the active path or closed the browser");
        for (depth = 4; depth >= 0; depth = depth - 1) begin
            if (depth == 4) begin
                tap(7);
                if (cursor != 0) $fatal(1, "Up one folder was not selectable");
                tap(1);
            end else tap(2);
            deep = deep.substr(0, deep.len() - 11);
            open_directory(deep);
            entry("Subfolder", 1);
            close_directory(1);
        end
        tap(2);
        repeat (6) @(negedge clk);
        if (sent != read_index || path_length != 0) $fatal(1, "Reached outside roms after returning from a deep path");
        tap(6);
        if (visible) $fatal(1, "Resume did not close the selector");

        tap(0);
        open_directory(root);
        entry("Hardware Checks", 1);
        close_directory(1);
        tap(1);
        mapper_directory(0);
        if (cursor != 1 || earlier || !more) $fatal(1, "Mapper list opened at the wrong row");
        for (item = 1; item < 8; item = item + 1) tap(5);
        for (item = 1; item <= 3; item = item + 1) begin
            tap(5);
            mapper_directory(item);
            if (cursor != 8 || !earlier || !more || path_length != mapper_folder.len() - root.len())
                $fatal(1, "Down should reveal exactly one row and keep the nested path");
            expect_name(0, mapper_name(item));
            expect_name(7, mapper_name(item + 7));
        end
        tap(1);
        expect_load({mapper_folder, "/", mapper_name(10)}, 5'd16, 2'd2);
        if (cursor != 8 || !visible || status != 3 || !earlier || !more)
            $fatal(1, "A rejected cartridge reset the scroll position");
        for (item = 4; item <= 8; item = item + 1) begin
            tap(5);
            mapper_directory(item);
        end
        expect_name(7, mapper_name(15));
        tap(5);
        if (cursor != 8 || more || sent != read_index)
            $fatal(1, "Down at the last entry should stop");
        for (item = 1; item < 8; item = item + 1) tap(7);
        tap(7);
        mapper_directory(7);
        tap(7);
        mapper_directory(6);
        if (cursor != 1 || !earlier || !more)
            $fatal(1, "Up should reveal the preceding entry within a nested folder");
        expect_name(0, mapper_name(6));
        expect_name(7, mapper_name(13));
        tap(4);
        mapper_directory(0);
        if (earlier || !more || cursor != 7)
            $fatal(1, "Page Up from a scrolled position should stop at the first entry and keep the overlap selected");
        expect_name(0, mapper_name(0));
        expect_name(6, mapper_name(6));
        tap(3);
        mapper_directory(7);
        if (!earlier || !more || count != 8 || cursor != 1)
            $fatal(1, "Page Down should follow the visible rows independently of the selection");
        expect_name(0, mapper_name(7));
        expect_name(7, mapper_name(14));
        tap(3);
        mapper_directory(14);
        if (!earlier || more || count != 2 || cursor != 1 || path_length != mapper_folder.len() - root.len())
            $fatal(1, "The final page should retain the overlap and the nested path");
        expect_name(0, mapper_name(14));
        expect_name(1, mapper_name(15));
        tap(4);
        mapper_directory(7);
        if (cursor != 8) $fatal(1, "Page Up should select the overlap on the last row");
        expect_name(7, mapper_name(14));
        tap(4);
        mapper_directory(0);
        if (earlier || !more || cursor != 8) $fatal(1, "Page Up should return to the first page");
        expect_name(7, mapper_name(7));
        repeat (8) tap(7);
        if (cursor != 0) $fatal(1, "The pinned parent row should still be selectable");
        tap(1);
        open_directory(root);
        entry("Hardware Checks", 1);
        close_directory(1);
        if (path_length != 0 || cursor != 1 || earlier) $fatal(1, "Parent did not restore the root");

        tap(1);
        mapper_directory(0);
        tap(6);
        if (visible || busy || sent != read_index) $fatal(1, "Resume from a nested folder did not return to play");
        tap(0);
        open_directory(root);
        entry("Hardware Checks", 1);
        close_directory(1);
        if (!visible || path_length != 0 || cursor != 1) $fatal(1, "Reopening did not start in roms");

        // An absent CART.BIN takes the user straight to the selector.
        @(negedge clk);
        reset = 1;
        loaded = 0;
        result = 2;
        @(negedge clk);
        reset = 0;
        open_directory(root);
        entry("Superchip.F8SC", 0);
        entry("CBS.FA", 0);
        entry("Parker.E0", 0);
        entry("Activision.FE", 0);
        entry("Tigervision.3F", 0);
        entry("M Network.E7", 0);
        entry("Activision.DPC", 0);
        entry("Working Cart.bin", 0);
        close_directory(1);
        if (!visible || count != 8) $fatal(1, "Boot without CART.BIN did not show the selector");
        tap(1);
        expect_load({root, "/Superchip.F8SC"}, 4'd8, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/CBS.FA"}, 4'd6, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/Parker.E0"}, 4'd11, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/Activision.FE"}, 4'd12, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/Tigervision.3F"}, 4'd13, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/M Network.E7"}, 4'd14, 2'd2);
        tap(5);
        tap(1);
        expect_load({root, "/Activision.DPC"}, 5'd15, 2'd2);
        tap(5);
        tap(1);
        expected_path = {root, "/Working Cart.bin"};
        expect_load(expected_path, 5'd16, 2'd1);
        repeat (1030) @(negedge clk);
        if (visible || busy) $fatal(1, "Successful loading did not start the cartridge");
        $display("PASS: FPGA selector scrolls one row at a time, opens the full E7 filename, and preserves the path on rejection");
        $display("PASS: Page Up/Down one-row overlap, partial pages, pinned parent navigation, five nested levels, and root confinement");
        $finish;
    end

    initial #4000000 $fatal(1, "FPGA selector simulation timed out: state=%0d / words=%0d/%0d", dut.state, read_index, sent);
endmodule
