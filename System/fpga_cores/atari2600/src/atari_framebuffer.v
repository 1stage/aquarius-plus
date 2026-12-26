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
    output reg  [6:0] color
);
    // One BRAM word stores five full Atari color indices. A bank is 32 words
    // per line by 192 lines. The writer publishes only a complete bank.
    reg published = 0;
    reg displayed = 0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] display_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] publish_sync = 0;

    reg old_vsync = 0;
    reg old_hblank = 1;
    reg capture = 0;
    reg line_active = 0;
    reg [7:0] x = 0;
    reg [7:0] y = 0;
    reg [2:0] packed_pixels = 0;
    reg [27:0] packed_word;
    reg [12:0] write_address = 0;
    wire new_frame = tia_vsync && !old_vsync;
    wire new_line = old_hblank && !tia_hblank;
    wire pixel_in = capture && !tia_hblank && !tia_vblank && (new_line || line_active);
    wire write_word = pixel_in && !new_line && packed_pixels == 4 && !new_frame;

    always @(posedge tia_clk) begin
        old_vsync <= tia_vsync;
        old_hblank <= tia_hblank;
        display_sync <= {display_sync[0], displayed};

        if (new_frame) begin
            capture <= (display_sync[1] == published);
            line_active <= 0;
            write_address <= 0;
            y <= 0;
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
                    if (y == 191) begin
                        published <= !published;
                        capture <= 0;
                    end
                end
            end
        end else if (line_active) begin
            // An abbreviated line invalidates the partial bank.
            capture <= 0;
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

    // Center 160x192 as 480x384 using three output pixels and two output lines.
    wire picture_row = vpos >= 48 && vpos < 432;
    wire picture_column = hpos >= 80 && hpos < 560;
    reg frame_valid = 0;
    reg [7:0] read_line = 0;
    reg [4:0] read_group = 0;
    reg [2:0] read_pixel = 0;
    reg [1:0] repeat_pixel = 0;
    wire [12:0] read_address = {read_line, read_group};

    always @(posedge video_clk) begin
        publish_sync <= {publish_sync[0], published};
        if (vnewframe && publish_sync[1] != displayed) begin
            displayed <= publish_sync[1];
            frame_valid <= 1;
        end

        if (vnewframe)
            read_line <= 0;
        else if (hlast && picture_row && vpos[0] && vpos != 431)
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

    wire [34:0] word0, word1;
    wire [34:0] write_data = {tia_color, packed_word};
    atari_frame_ram frame0 (
        .write_clk(tia_clk), .write_address(write_address), .write_data(write_data),
        .write_enable(write_word && published), .read_clk(video_clk), .read_address(read_address),
        .read_enable(!displayed), .read_data(word0)
    );
    atari_frame_ram frame1 (
        .write_clk(tia_clk), .write_address(write_address), .write_data(write_data),
        .write_enable(write_word && !published), .read_clk(video_clk), .read_address(read_address),
        .read_enable(displayed), .read_data(word1)
    );

    reg [2:0] pixel_select;
    reg [2:0] timing_read;
    reg [2:0] timing_palette;
    reg [9:0] x_read, y_read;
    wire [34:0] word = displayed ? word1 : word0;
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
    input  wire        read_clk,
    input  wire [12:0] read_address,
    input  wire        read_enable,
    output wire [34:0] read_data
);
    wire [2:0] write_page = write_address[12:10];
    wire [2:0] read_page = read_address[12:10];
    wire [34:0] page_data [0:5];
    reg [2:0] registered_page = 0;
    always @(posedge read_clk)
        if (read_enable)
            registered_page <= read_page;

    // XST rounds a single 6144-word bank up and can spill it into slice LUTs.
    // Six 1024-word pages of two BRAM-width halves use exactly 12 blocks.
    genvar page;
    generate for (page = 0; page < 6; page = page + 1) begin : pages
        (* ram_style = "block" *) reg [17:0] low [0:1023];
        (* ram_style = "block" *) reg [16:0] high [0:1023];
        reg [34:0] data_out;
        always @(posedge write_clk) begin
            if (write_enable && write_page == page) begin
                low[write_address[9:0]] <= write_data[17:0];
                high[write_address[9:0]] <= write_data[34:18];
            end
        end
        always @(posedge read_clk) begin
            if (read_enable && read_page == page) begin
                data_out[17:0] <= low[read_address[9:0]];
                data_out[34:18] <= high[read_address[9:0]];
            end
        end
        assign page_data[page] = data_out;
    end endgenerate

    assign read_data = registered_page < 6 ? page_data[registered_page] : 35'b0;
endmodule

`default_nettype wire
