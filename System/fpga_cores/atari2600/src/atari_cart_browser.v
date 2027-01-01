// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_cart_browser #(
    parameter TIMEOUT_CYCLES = 57272720
) (
    input  wire        clk, reset,
    input  wire        open_menu, resume, up, down, parent, choose, page_up, page_down,
    input  wire        cart_done, cart_loaded,
    input  wire [1:0]  cart_result,
    output wire        start_load,
    output reg  [9:0]  file_length = 0,
    output reg  [4:0]  file_mode = 16,
    input  wire [9:0]  file_index,
    output wire [7:0]  file_byte,
    output reg  [8:0]  dir_tx,
    output wire        dir_send,
    input  wire        dir_ready, dir_receive, uart_error,
    input  wire [7:0]  dir_rx,
    output reg         visible = 0,
    output wire        busy,
    output reg  [2:0]  status = 0,
    output reg  [3:0]  cursor = 1,
    output reg  [3:0]  count = 0,
    output reg  [7:0]  directories = 0,
    output reg         more = 0,
    output wire        earlier,
    output reg  [9:0]  path_length = 0,
    input  wire        video_clk,
    input  wire [10:0] video_entry_addr,
    output reg  [7:0]  video_entry_byte,
    input  wire [9:0]  video_path_addr,
    output reg  [7:0]  video_path_byte
);
    localparam [127:0] ROOT = "/cores/2600/roms";
    localparam [9:0] ROOT_BYTES = 16;
    // Eight directory rows, with one item shared between adjacent pages.
    localparam [15:0] PAGE_STRIDE = 16'd7;
    localparam [10:0] MAX_RELATIVE = 1023 - ROOT_BYTES;
    localparam [4:0] BOOT = 0, IDLE = 1, REFRESH = 2, OPEN_DIR = 3, OPEN_REPLY = 4,
                     READ_DIR = 5, READ_REPLY = 6, READ_HEADER = 7, READ_NAME = 8,
                     CLOSE_DIR = 9, CLOSE_REPLY = 10, UP_PATH = 11, COPY_WAIT = 12,
                     COPY_NAME = 13, LOAD_START = 14, LOAD_RESULT = 15, LOAD_SETTLE = 16,
                     PAD_NAME = 17, COPY_SEPARATOR = 18;
    localparam [2:0] OK = 0, DIRECTORY_ERROR = 2, CART_ERROR = 3, LONG_PATH = 4, LINK_ERROR = 5;

    reg [4:0] state = BOOT;
    reg locked = 0;
    reg [25:0] timeout = 0;
    reg [10:0] tx_index = 0;
    reg [7:0] dir_id;
    reg [3:0] header_left;
    reg is_directory;
    reg [8:0] name_length;
    reg invalid_name;
    reg [39:0] suffix;
    reg [15:0] first = 0, skip_count;
    reg [7:0] lengths [0:7];
    reg [4:0] modes [0:7];
    reg [2:0] chosen;
    reg [2:0] pad_row;
    reg [5:0] pad_index;
    reg [7:0] copy_index;
    reg [9:0] copy_end, parent_index;
    reg [9:0] settle_count;
    wire [2:0] current = cursor[2:0] - 3'd1;
    wire [10:0] new_length = {1'b0, path_length} + 11'd1 + {3'b0, lengths[current]};

    (* ram_style = "distributed" *) reg [7:0] path [0:1023];
    (* ram_style = "block" *) reg [7:0] names [0:2047];
    (* ASYNC_REG = "TRUE" *) reg [1:0] video_list_enable = 0, video_list_active = 0;
    reg list_published = 0;
    reg [7:0] copy_byte;
    wire write_name = state == READ_NAME && dir_receive && dir_rx != 0 &&
                      skip_count == 0 && count < 8 && name_length < 255;
    wire pad_name = state == PAD_NAME;
    wire [10:0] name_addr = write_name ? {count[2:0], name_length[7:0]} :
                            pad_name ? {pad_row, 2'b00, pad_index} : {chosen, copy_index};
    always @(posedge clk) begin
        if (write_name || pad_name) names[name_addr] <= pad_name ? 8'h20 : dir_rx;
        else copy_byte <= names[name_addr];
        list_published <= !reset && visible && state == IDLE;
        video_list_active <= {video_list_active[0], video_list_enable[1]};
    end
    always @(posedge video_clk) begin
        video_list_enable <= {video_list_enable[0], list_published};
        if (video_list_enable[1]) video_entry_byte <= names[video_entry_addr];
        video_path_byte <= path[video_path_addr];
    end

    wire [9:0] dir_path_index = tx_index[9:0] - 10'd2;
    wire [9:0] dir_relative_index = dir_path_index - ROOT_BYTES;
    wire [9:0] file_relative_index = file_index - ROOT_BYTES;
    wire path_writing = state == COPY_SEPARATOR || state == COPY_NAME;
    wire [9:0] path_addr = state == COPY_SEPARATOR ? path_length :
                          state == COPY_NAME ? path_length + 10'd1 + {2'b0, copy_index} :
                          state == UP_PATH ? parent_index :
                          dir_active ? dir_relative_index : file_relative_index;
    wire [7:0] path_read_byte = path[path_addr];
    always @(posedge clk)
        if (path_writing) path[path_addr] <= state == COPY_SEPARATOR ? 8'h2F : copy_byte;
    assign file_byte = file_index < ROOT_BYTES ? ROOT[(15 - file_index[3:0]) * 8 +: 8] :
                                                path_read_byte;
    wire [7:0] directory_byte = dir_path_index < ROOT_BYTES ? ROOT[(15 - dir_path_index[3:0]) * 8 +: 8] :
                                                             path_read_byte;
    wire dir_active = state >= OPEN_DIR && state <= CLOSE_REPLY;
    wire dir_writing = state == OPEN_DIR || state == READ_DIR || state == CLOSE_DIR;
    assign dir_send = dir_writing && !locked;
    assign start_load = state == LOAD_START;
    assign busy = state != BOOT && state != IDLE;
    assign earlier = first != 0;

    always @* begin
        dir_tx = 9'h100; // Start-of-frame.
        if (tx_index == 1) begin
            case (state)
                OPEN_DIR:  dir_tx = 9'h016;
                READ_DIR:  dir_tx = 9'h018;
                default:   dir_tx = 9'h017;
            endcase
        end else if (tx_index >= 2) begin
            if (state != OPEN_DIR)
                dir_tx = {1'b0, dir_id};
            else
                dir_tx = dir_path_index == ROOT_BYTES + path_length ? 9'h000 : {1'b0, directory_byte};
        end
    end

    wire [7:0] folded = dir_rx >= "A" && dir_rx <= "Z" ? dir_rx | 8'h20 : dir_rx;
    wire bad_character = dir_rx < 32 || dir_rx == 127 || dir_rx == "/" || dir_rx == 8'h5C ||
                         dir_rx == ":" || dir_rx == "*" || dir_rx == "?";
    wire standard_cart = suffix[31:0] == ".bin" || suffix[31:0] == ".a26";
    wire [4:0] suffix_mode = suffix[23:0] == ".f8" ? 5'd2 :
                             suffix[23:0] == ".f6" ? 4'd3 :
                             suffix[23:0] == ".f4" ? 4'd4 :
                             suffix[23:0] == ".fa" ? 4'd6 :
                             suffix == ".f8sc" || suffix[31:0] == ".f8s" ? 4'd8 :
                             suffix == ".f6sc" || suffix[31:0] == ".f6s" ? 4'd9 :
                             suffix == ".f4sc" || suffix[31:0] == ".f4s" ? 4'd10 :
                             suffix[23:0] == ".e0" ? 4'd11 :
                             suffix[23:0] == ".fe" ? 4'd12 :
                             suffix[23:0] == ".3f" ? 4'd13 :
                             suffix[23:0] == ".e7" ? 4'd14 :
                             suffix[31:0] == ".dpc" ? 5'd15 : 5'd16;
    wire entry_ok = !invalid_name && name_length != 0 && suffix[7:0] != "." && suffix[7:0] != " " &&
                    (is_directory || standard_cart || suffix_mode != 16);

    always @(posedge clk) begin
        if (reset) begin
            state <= BOOT;
            visible <= 0;
            locked <= 0;
            status <= OK;
            timeout <= 0;
            first <= 0;
            path_length <= 0;
            count <= 0;
            cursor <= 1;
            more <= 0;
        end else if (dir_active && (uart_error || timeout == TIMEOUT_CYCLES - 1)) begin
            // A timed-out reply may still be in flight. Keep the previous game
            // resumable, and require a core reload before reusing this channel.
            state <= IDLE;
            locked <= 1;
            status <= LINK_ERROR;
        end else begin
            timeout <= !dir_active || dir_receive || (dir_send && dir_ready) ? 26'd0 : timeout + 1'b1;
            case (state)
                BOOT: if (cart_done) begin
                    state <= IDLE;
                    if (!cart_loaded) begin
                        visible <= 1;
                        if (cart_result == 3) begin
                            locked <= 1;
                            status <= LINK_ERROR;
                        end else state <= REFRESH;
                    end
                end
                IDLE: begin
                    if (resume && visible)
                        visible <= 0;
                    else if (open_menu) begin
                        visible <= 1;
                        if (!locked) begin
                            path_length <= 0;
                            first <= 0;
                            cursor <= 1;
                            state <= REFRESH;
                        end
                    end else if (visible && !locked) begin
                        if ((parent || (choose && cursor == 0)) && path_length != 0) begin
                            parent_index <= path_length - 1'b1;
                            state <= UP_PATH;
                        end else if (choose && cursor != 0 && cursor <= count) begin
                            if (new_length > MAX_RELATIVE)
                                status <= LONG_PATH;
                            else begin
                                chosen <= current;
                                copy_index <= 0;
                                copy_end <= new_length[9:0];
                                state <= COPY_SEPARATOR;
                            end
                        end else if (page_down && more) begin
                            first <= first > 16'hFFFF - PAGE_STRIDE ? 16'hFFFF : first + PAGE_STRIDE;
                            cursor <= 1;
                            state <= REFRESH;
                        end else if (page_up && earlier) begin
                            first <= first < PAGE_STRIDE ? 16'd0 : first - PAGE_STRIDE;
                            // Keep the old first entry selected, even when the jump stops at the folder start.
                            cursor <= first < PAGE_STRIDE ? {1'b0, first[2:0]} + 4'd1 : 4'd8;
                            state <= REFRESH;
                        end else if (down && cursor == count && more) begin
                            // Keep the selection on the bottom row as the list moves up.
                            first <= first + 1'b1;
                            state <= REFRESH;
                        end else if (up && cursor == 1 && earlier) begin
                            first <= first - 1'b1;
                            state <= REFRESH;
                        end else if (up && (cursor > 1 || (cursor == 1 && path_length != 0)))
                            cursor <= cursor - 1'b1;
                        else if (down && cursor < count)
                            cursor <= cursor + 1'b1;
                    end
                end
                REFRESH: if (!video_list_active[1]) begin
                    // Wait until the video clock has disabled the BRAM's
                    // read port before issuing the first directory request.
                    tx_index <= 0;
                    count <= 0;
                    more <= 0;
                    status <= OK;
                    skip_count <= first;
                    state <= OPEN_DIR;
                end
                OPEN_DIR: if (dir_ready) begin
                    if (tx_index == {1'b0, path_length} + 11'd18) begin
                        tx_index <= 0;
                        state <= OPEN_REPLY;
                    end else tx_index <= tx_index + 1'b1;
                end
                OPEN_REPLY: if (dir_receive) begin
                    if (dir_rx[7]) begin
                        status <= DIRECTORY_ERROR;
                        cursor <= path_length == 0 ? 4'd1 : 4'd0;
                        state <= IDLE;
                    end else begin
                        dir_id <= dir_rx;
                        state <= READ_DIR;
                    end
                end
                READ_DIR, CLOSE_DIR: if (dir_ready) begin
                    if (tx_index == 2) begin
                        tx_index <= 0;
                        state <= state == READ_DIR ? READ_REPLY : CLOSE_REPLY;
                    end else tx_index <= tx_index + 1'b1;
                end
                READ_REPLY: if (dir_receive) begin
                    if (dir_rx == 0) begin
                        header_left <= 9;
                        name_length <= 0;
                        invalid_name <= 0;
                        suffix <= 0;
                        state <= READ_HEADER;
                    end else begin
                        if (dir_rx != 8'hFC) status <= DIRECTORY_ERROR; // ERR_EOF
                        state <= CLOSE_DIR;
                    end
                end
                READ_HEADER: if (dir_receive) begin
                    if (header_left == 5) is_directory <= dir_rx[0];
                    if (header_left == 1) state <= READ_NAME;
                    else header_left <= header_left - 1'b1;
                end
                READ_NAME: if (dir_receive) begin
                    if (dir_rx != 0) begin
                        if (name_length == 255 || bad_character || (name_length == 0 && dir_rx == "."))
                            invalid_name <= 1;
                        else name_length <= name_length + 1'b1;
                        suffix <= {suffix[31:0], folded};
                    end else begin
                        state <= READ_DIR;
                        if (entry_ok) begin
                            if (skip_count != 0) skip_count <= skip_count - 1'b1;
                            else if (count == 8) begin
                                more <= first != 16'hFFFF;
                                state <= CLOSE_DIR;
                            end else begin
                                lengths[count[2:0]] <= name_length[7:0];
                                modes[count[2:0]] <= suffix_mode;
                                directories[count[2:0]] <= is_directory;
                                count <= count + 1'b1;
                                if (name_length < 36) begin
                                    pad_row <= count[2:0];
                                    pad_index <= name_length[5:0];
                                    state <= PAD_NAME;
                                end
                            end
                        end
                    end
                end
                CLOSE_REPLY: if (dir_receive) begin
                    if (dir_rx != 0) status <= DIRECTORY_ERROR;
                    if (count == 0) cursor <= path_length == 0 ? 4'd1 : 4'd0;
                    else if (cursor > count) cursor <= count;
                    state <= IDLE;
                end
                UP_PATH: begin
                    if (parent_index == 0 || path_read_byte == "/") begin
                        path_length <= parent_index;
                        first <= 0;
                        cursor <= 1;
                        state <= REFRESH;
                    end else parent_index <= parent_index - 1'b1;
                end
                PAD_NAME: begin
                    if (pad_index == 35) state <= READ_DIR;
                    else pad_index <= pad_index + 1'b1;
                end
                COPY_SEPARATOR: state <= COPY_WAIT;
                COPY_WAIT: state <= COPY_NAME;
                COPY_NAME: begin
                    if (copy_index == lengths[chosen] - 1'b1) begin
                        if (directories[chosen]) begin
                            path_length <= copy_end;
                            first <= 0;
                            cursor <= 1;
                            state <= REFRESH;
                        end else begin
                            file_length <= ROOT_BYTES + copy_end;
                            file_mode <= modes[chosen];
                            state <= LOAD_START;
                        end
                    end else begin
                        copy_index <= copy_index + 1'b1;
                        state <= COPY_WAIT;
                    end
                end
                LOAD_START: state <= LOAD_RESULT;
                LOAD_RESULT: if (cart_done) begin
                    state <= IDLE;
                    case (cart_result)
                        1: begin
                            status <= OK;
                            settle_count <= 0;
                            state <= LOAD_SETTLE;
                        end
                        3: begin
                            locked <= 1;
                            status <= LINK_ERROR;
                        end
                        default: status <= CART_ERROR;
                    endcase
                end
                LOAD_SETTLE: begin
                    // Allow the committed slot to cross into the TIA domain
                    // and finish its 31-tick reset before revealing the game.
                    settle_count <= settle_count + 1'b1;
                    if (&settle_count) begin
                        visible <= 0;
                        state <= IDLE;
                    end
                end
                default: state <= BOOT;
            endcase
        end
    end
endmodule

`default_nettype wire
