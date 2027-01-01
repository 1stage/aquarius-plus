// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module framebuffer_tb;
    reg tia_clk = 0, video_clk = 0;
    always #11 tia_clk = !tia_clk;
    always #2 video_clk = !video_clk;

    reg tia_hblank = 1, tia_vblank = 1, tia_vsync = 0;
    reg [6:0] tia_color = 0;
    wire picture, video_hsync, video_vsync, video_de;
    wire [6:0] color;
    atari_framebuffer dut (tia_clk, tia_hblank, tia_vblank, tia_vsync, tia_color,
                           video_clk, video_hsync, video_vsync, video_de, , , picture, color, 1'b0);

    task send_frame(input integer seed, input integer line_count, input reg end_with_vblank);
        integer x, y;
        begin
            @(negedge tia_clk);
            tia_vsync = 1;
            repeat (7) @(negedge tia_clk);
            tia_vsync = 0;
            tia_vblank = 0;
            for (y = 0; y < line_count; y = y + 1) begin
                tia_hblank = 0;
                for (x = 0; x < 160; x = x + 1) begin
                    tia_color = (seed + x + y) % 128;
                    @(negedge tia_clk);
                end
                tia_hblank = 1;
                repeat (8) @(negedge tia_clk);
            end
            if (end_with_vblank) begin
                tia_vblank = 1;
            end else begin
                tia_vsync = 1;
                repeat (7) @(negedge tia_clk);
                tia_vsync = 0;
            end
        end
    endtask

    integer visible_frame = 0, checked_pixels = 0;
    integer px, py, source_height = 0, top, bottom, seed;
    reg displayed_before = 0;
    reg [6:0] expected;
    always @(negedge video_clk) begin
        if (displayed_before != dut.displayed) begin
            if (visible_frame > 0 && checked_pixels < 480 * 2 * source_height)
                $fatal(1, "The displayed bank changed before a complete VGA picture");
            visible_frame = visible_frame + 1;
            case (visible_frame)
                1: begin source_height = 192; seed = 19; end
                2: begin source_height = 223; seed = 97; end
                3: begin source_height = 232; seed = 113; end
                4: begin source_height = 230; seed = 55; end
                default: $fatal(1, "Unexpected published frame");
            endcase
            if (dut.displayed_height !== source_height[7:0])
                $fatal(1, "Display height %d expected %d", dut.displayed_height, source_height);
            checked_pixels = 0;
        end
        displayed_before = dut.displayed;
        px = dut.hpos - 1;
        py = dut.vpos;
        if (visible_frame > 0) begin
            top = 240 - source_height;
            bottom = 240 + source_height;
            if (picture !== (px >= 80 && px < 560 && py >= top && py < bottom))
                $fatal(1, "Incorrect VGA picture window at %d,%d", px, py);
            if (picture) begin
                expected = (seed + (px - 80) / 3 + (py - top) / 2) % 128;
                if (color !== expected)
                    $fatal(1, "Color mismatch at %d,%d: %d != %d", px, py, color, expected);
                checked_pixels = checked_pixels + 1;
            end
        end
    end

    initial begin
        send_frame(19, 192, 1);
        wait (visible_frame == 1);
        wait (dut.display_sync[1] == dut.published);
        send_frame(45, 33, 1);
        if (dut.published !== 1'b1)
            $fatal(1, "An incomplete TIA frame became visible");
        send_frame(97, 223, 1);
        wait (visible_frame == 2);
        wait (dut.display_sync[1] == dut.published);
        send_frame(113, 236, 1);
        wait (visible_frame == 3);
        wait (checked_pixels == 480 * 464);
        wait (dut.display_sync[1] == dut.published);
        // Exercise the other half of the shared tail RAM with VSYNC fallback.
        send_frame(55, 230, 0);
        wait (visible_frame == 4);
        wait (checked_pixels == 480 * 460);
        $display("PASS: Centered 3x2 scaling and both tail banks. Verified short-frame rejection and VSYNC fallback.");
        $finish;
    end

    initial begin
        #12000000 $fatal(1, "Framebuffer test timed out");
    end
endmodule
