// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module framebuffer_pair_tb;
    reg tia_clk = 0, video_clk = 0;
    always #14 tia_clk = !tia_clk;
    always #2 video_clk = !video_clk;

    reg tia_hblank = 1, tia_vblank = 1, tia_vsync = 0;
    reg [6:0] tia_color = 0;
    wire picture;
    wire [6:0] color;
    atari_framebuffer dut (
        .tia_clk(tia_clk), .tia_hblank(tia_hblank), .tia_vblank(tia_vblank),
        .tia_vsync(tia_vsync), .tia_color(tia_color), .video_clk(video_clk),
        .picture(picture), .color(color), .combine_frames(1'b1)
    );

    localparam [6:0] ROAD = 7'h24, CAR = 7'h41, HUD = 7'h59;
    function [6:0] road_pixel(input integer x, y);
        road_pixel = ((y >= 20 && y < 151 && (x == 10 || x == 148)) ||
                      (y == 100 && (x == 0 || x == 2))) ? ROAD : 0;
    endfunction

    function [6:0] car_pixel(input integer x, y);
        car_pixel = ((y >= 160 && y < 188 && x >= 68 && x < 92) ||
                     (y == 100 && (x == 1 || x == 4))) ? CAR : 0;
    endfunction

    task send_frame(input reg show_car);
        integer x, y;
        begin
            tia_vsync = 1;
            repeat (3 * 228) @(negedge tia_clk);
            tia_vsync = 0;
            repeat (27 * 228) @(negedge tia_clk);
            tia_vblank = 0;
            for (y = 0; y < 216; y = y + 1) begin
                tia_hblank = 0;
                for (x = 0; x < 160; x = x + 1) begin
                    tia_color = (y == 4 && x >= 24 && x < 38) ? HUD :
                               show_car ? car_pixel(x, y) : road_pixel(x, y);
                    @(negedge tia_clk);
                end
                tia_hblank = 1;
                repeat (68) @(negedge tia_clk);
            end
            tia_vblank = 1;
            repeat (16 * 228) @(negedge tia_clk);
        end
    endtask

    integer frame, x, y, checked_pixels = 0, checked_images = 0;
    reg [6:0] expected;
    always @(posedge tia_clk) begin
        if ((dut.frame0.read_enable && (dut.frame0.read_previous || dut.frame0.write_enable)) ||
            (dut.frame1.read_enable && (dut.frame1.read_previous || dut.frame1.write_enable)))
            $fatal(1, "VGA and the TIA used the same frame RAM bank");
    end
    always @(negedge video_clk) begin
        if (picture) begin
            x = (dut.hpos - 1 - 80) / 3;
            y = (dut.vpos - 24) / 2;
            expected = (y == 4 && x >= 24 && x < 38) ? HUD :
                       (road_pixel(x, y) | car_pixel(x, y));
            if (color !== expected)
                $fatal(1, "Combined VGA pixel %d,%d was %h, expected %h", x, y, color, expected);
            checked_pixels = checked_pixels + 1;
            if (checked_pixels == 480 * 432) begin
                checked_pixels = 0;
                checked_images = checked_images + 1;
            end
        end
    end

    initial begin
        // Offset the TIA frame boundary from the VGA swap. The writer can be
        // busy across a source boundary at this phase, as it can be on a board.
        #650000;
        @(negedge tia_clk);
        for (frame = 0; frame < 9; frame = frame + 1)
            send_frame(frame[0]);
        if (checked_images < 3)
            $fatal(1, "Expected at least three complete combined VGA images");
        $display("PASS: VGA keeps both halves of alternating road and car frames, including pixels in the same packed word");
        $finish;
    end
endmodule
