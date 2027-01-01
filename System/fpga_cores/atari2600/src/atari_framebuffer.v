// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_framebuffer (
    input  wire       tia_clk,
    input  wire       tia_hblank,
    input  wire       tia_vblank,
    input  wire       tia_vsync,
    input  wire [6:0] tia_color,
    input  wire       video_clk,
    output wire       video_hsync,
    output wire       video_vsync,
    output wire       video_de,
    output reg  [9:0] video_x,
    output reg  [9:0] video_y,
    output reg        picture = 0,
    output reg  [6:0] color,
    input  wire       combine_frames
);
    // One word stores five full Atari color indices, 32 words per line.
    // The display uses the height of each complete capture.
    localparam [7:0] MIN_LINES = 128, MAX_LINES = 232, COMBINED_LINES = 224;
    reg published = 0;
    reg displayed = 0;
    reg [7:0] published_height = 0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] display_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] publish_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [7:0] height_meta = 0, height_sync = 0;

    reg old_vsync = 0;
    reg old_hblank = 1;
    reg old_vblank = 1;
    reg capture = 0;
    reg capture_pair = 0;
    reg first_frame_ready = 0;
    reg [7:0] first_frame_height = 0;
    reg line_active = 0;
    reg [7:0] x = 0;
    reg [7:0] y = 0;
    reg [2:0] packed_pixels = 0;
    reg [27:0] packed_word;
    reg [12:0] write_address = 0;
    wire new_frame = tia_vsync && !old_vsync;
    wire new_line = old_hblank && !tia_hblank;
    wire active_ends = tia_vblank && !old_vblank;
    wire same_mode = capture_pair == combine_frames;
    wire pixel_in = capture && same_mode && !tia_hblank && !tia_vblank && (new_line || line_active);
    wire write_word = pixel_in && !new_line && packed_pixels == 4 && !new_frame;
    // Night Driver alternates road posts and its car. Keep both captures in
    // the inactive bank and publish only the completed pair.
    wire merge_pixels = capture_pair && first_frame_ready;
    wire read_previous = merge_pixels && pixel_in && !new_frame && (new_line || packed_pixels == 0);
    wire [7:0] line_limit = capture_pair ? COMBINED_LINES : MAX_LINES;

    task finish_frame(input [7:0] height, input start_next);
        begin
            if (capture_pair && !first_frame_ready) begin
                first_frame_ready <= 1;
                first_frame_height <= height;
                capture <= start_next;
            end else begin
                if (!capture_pair || first_frame_height == height) begin
                    published_height <= height;
                    published <= !published;
                end
                first_frame_ready <= 0;
                capture <= 0;
            end
        end
    endtask

    always @(posedge tia_clk) begin
        old_vsync <= tia_vsync;
        old_hblank <= tia_hblank;
        old_vblank <= tia_vblank;
        display_sync <= {display_sync[0], displayed};

        if (new_frame) begin
            capture_pair <= combine_frames;
            if (same_mode && capture && !line_active && y >= MIN_LINES) begin
                // Some cartridges leave VBLANK off through the end of the frame.
                finish_frame(y, 1'b1);
            end else begin
                capture <= (display_sync[1] == published);
                if (!same_mode || capture)
                    first_frame_ready <= 0;
            end
            line_active <= 0;
            write_address <= 0;
            y <= 0;
        end else if (!same_mode) begin
            capture <= 0;
            first_frame_ready <= 0;
            line_active <= 0;
        end else if (capture && active_ends && y >= MIN_LINES) begin
            // Keep only complete lines, including when a last line ends early.
            finish_frame(y, 1'b0);
            line_active <= 0;
        end else if (pixel_in) begin
            if (new_line) begin
                line_active <= 1;
                packed_word[27:21] <= tia_color;
                packed_pixels <= 1;
                x <= 1;
            end else begin
                packed_word <= {tia_color, packed_word[27:7]};
                x <= x + 1'b1;
                packed_pixels <= write_word ? 3'd0 : packed_pixels + 1'b1;
                if (write_word)
                    write_address <= write_address + 1'b1;

                if (x == 159) begin
                    line_active <= 0;
                    y <= y + 1'b1;
                    if (y == line_limit - 1'b1)
                        finish_frame(line_limit, 1'b0);
                end
            end
        end else if (line_active) begin
            // An abbreviated line invalidates the partial bank.
            capture <= 0;
            first_frame_ready <= 0;
            line_active <= 0;
        end
    end

    wire [9:0] hpos, vpos;
    wire hsync, vsync, blank, hlast, vnewframe;
    aqp_video_timing timing (
        .clk(video_clk), .mode(1'b1), .hpos(hpos), .vpos(vpos),
        .hsync(hsync), .vsync(vsync), .blank(blank), .hlast(hlast),
        .vnewframe(vnewframe), .hblank(), .vblank(), .vnext()
    );

    // Center the capture with three output pixels and two output lines per source pixel.
    reg [7:0] displayed_height = 0;
    wire [9:0] top = 10'd240 - {2'b00, displayed_height};
    wire [9:0] bottom = 10'd240 + {2'b00, displayed_height};
    wire picture_row = vpos >= top && vpos < bottom;
    wire picture_column = hpos >= 80 && hpos < 560;
    reg frame_valid = 0;
    reg [7:0] read_line = 0;
    reg [4:0] read_group = 0;
    reg [2:0] read_pixel = 0;
    reg [1:0] repeat_pixel = 0;
    wire [12:0] read_address = {read_line, read_group};

    always @(posedge video_clk) begin
        // Height stays stable until the writer receives acknowledgement.
        // The extra toggle stage lets all height bits settle before the swap.
        height_meta <= published_height;
        height_sync <= height_meta;
        publish_sync <= {publish_sync[1:0], published};
        if (vnewframe && publish_sync[2] != displayed) begin
            displayed <= publish_sync[2];
            displayed_height <= height_sync;
            frame_valid <= 1;
        end

        if (vnewframe)
            read_line <= 0;
        else if (hlast && picture_row && vpos[0] != top[0] && vpos < bottom - 1'b1)
            read_line <= read_line + 1'b1;

        if (!picture_column) begin
            read_group <= 0;
            read_pixel <= 0;
            repeat_pixel <= 0;
        end else if (repeat_pixel == 2) begin
            repeat_pixel <= 0;
            if (read_pixel == 4) begin
                read_pixel <= 0;
                read_group <= read_group + 1'b1;
            end else begin
                read_pixel <= read_pixel + 1'b1;
            end
        end else begin
            repeat_pixel <= repeat_pixel + 1'b1;
        end
    end

    wire [34:0] word0, word1, previous0, previous1;
    wire [34:0] source_word = {tia_color, packed_word};
    wire [34:0] previous_word = published ? previous0 : previous1;
    wire [34:0] write_data;
    genvar pixel_index;
    generate for (pixel_index = 0; pixel_index < 5; pixel_index = pixel_index + 1) begin : merge_pixel
        wire [6:0] incoming = source_word[pixel_index*7 +: 7];
        assign write_data[pixel_index*7 +: 7] = (merge_pixels && incoming == 0) ?
                                               previous_word[pixel_index*7 +: 7] : incoming;
    end endgenerate

    wire write_tail = write_address[12:10] == 7;
    wire read_tail = read_address[12:10] == 7;
    // The writer waits for the display acknowledgement before accessing a
    // bank. Its read-first port and the VGA port never use that bank together.
    atari_frame_ram frame0 (
        .write_clk(tia_clk), .write_address(write_address), .write_data(write_data),
        .write_enable(write_word && published && !write_tail), .read_previous(read_previous && published),
        .previous_data(previous0), .read_clk(video_clk), .read_address(read_address),
        .read_enable(!displayed && !read_tail), .read_data(word0)
    );
    atari_frame_ram frame1 (
        .write_clk(tia_clk), .write_address(write_address), .write_data(write_data),
        .write_enable(write_word && !published && !write_tail), .read_previous(read_previous && !published),
        .previous_data(previous1), .read_clk(video_clk), .read_address(read_address),
        .read_enable(displayed && !read_tail), .read_data(word1)
    );

    // The eight tail lines from both banks share one wide dual-port block RAM.
    (* ram_style = "block" *) reg [34:0] tail [0:511];
    reg [34:0] tail_word;
    reg reading_tail;
    always @(posedge tia_clk)
        if (write_word && write_tail)
            tail[{!published, write_address[7:0]}] <= source_word;
    always @(posedge video_clk) begin
        reading_tail <= read_tail;
        if (read_tail)
            tail_word <= tail[{displayed, read_address[7:0]}];
    end

    reg [2:0] pixel_select;
    reg [2:0] timing_read;
    reg [2:0] timing_palette;
    reg [9:0] x_read, y_read;
    wire [34:0] word = reading_tail ? tail_word : displayed ? word1 : word0;
    always @(posedge video_clk) begin
        pixel_select <= read_pixel;
        picture <= frame_valid && picture_row && picture_column;
        timing_read <= {hsync, vsync, !blank};
        timing_palette <= timing_read;
        x_read <= hpos;
        y_read <= vpos;
        video_x <= x_read;
        video_y <= y_read;
    end

    always @* begin
        case (pixel_select)
            0: color = word[6:0];
            1: color = word[13:7];
            2: color = word[20:14];
            3: color = word[27:21];
            default: color = word[34:28];
        endcase
    end

    assign {video_hsync, video_vsync, video_de} = timing_palette;
endmodule

module atari_frame_ram (
    input  wire        write_clk,
    input  wire [12:0] write_address,
    input  wire [34:0] write_data,
    input  wire        write_enable,
    input  wire        read_previous,
    output wire [34:0] previous_data,
    input  wire        read_clk,
    input  wire [12:0] read_address,
    input  wire        read_enable,
    output wire [34:0] read_data
);
    wire [2:0] write_page = write_address[12:10];
    wire [2:0] read_page = read_address[12:10];
    wire [34:0] page_data [0:6];
    wire [34:0] page_previous [0:6];
    reg [2:0] registered_page = 0;
    always @(posedge read_clk)
        if (read_enable)
            registered_page <= read_page;

    // Seven BRAM pages per bank hold 224 lines, including all combined frames.
    genvar page;
    generate for (page = 0; page < 7; page = page + 1) begin : pages
        (* ram_style = "block" *) reg [17:0] low [0:1023];
        (* ram_style = "block" *) reg [16:0] high [0:1023];
        reg [34:0] data_out;
        reg [34:0] previous_out;
        always @(posedge write_clk) begin
            if (write_page == page && (write_enable || read_previous)) begin
                if (write_enable) begin
                    low[write_address[9:0]] <= write_data[17:0];
                    high[write_address[9:0]] <= write_data[34:18];
                end
                previous_out[17:0] <= low[write_address[9:0]];
                previous_out[34:18] <= high[write_address[9:0]];
            end
        end
        always @(posedge read_clk) begin
            if (read_enable && read_page == page) begin
                data_out[17:0] <= low[read_address[9:0]];
                data_out[34:18] <= high[read_address[9:0]];
            end
        end
        assign page_data[page] = data_out;
        assign page_previous[page] = previous_out;
    end endgenerate

    assign previous_data = page_previous[write_page];
    assign read_data = page_data[registered_page];
endmodule

`default_nettype wire
