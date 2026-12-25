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
    output reg        picture = 0,
    output reg  [6:0] color
);
    // One BRAM word stores five full Atari color indices. A bank is 32 words
    // per line by 192 lines. The writer publishes only a complete bank.
    localparam WORDS = 6144;
    reg [34:0] frame0 [0:WORDS-1];
    reg [34:0] frame1 [0:WORDS-1];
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

    always @(posedge tia_clk)
        if (write_word && published)
            frame0[write_address] <= {tia_color, packed_word};

    always @(posedge tia_clk)
        if (write_word && !published)
            frame1[write_address] <= {tia_color, packed_word};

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

    reg [34:0] word0, word1;
    always @(posedge video_clk) begin
        if (!displayed)
            word0 <= frame0[read_address];
        if (displayed)
            word1 <= frame1[read_address];
    end

    reg [2:0] pixel_select;
    reg [2:0] timing_read;
    reg [2:0] timing_palette;
    wire [34:0] word = displayed ? word1 : word0;
    always @(posedge video_clk) begin
        pixel_select <= read_pixel;
        picture <= frame_valid && picture_row && picture_column;
        timing_read <= {hsync, vsync, !blank};
        timing_palette <= timing_read;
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

`default_nettype wire
