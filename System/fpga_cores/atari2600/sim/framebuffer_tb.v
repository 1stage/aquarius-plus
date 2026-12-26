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
                           video_clk, video_hsync, video_vsync, video_de, , , picture, color);

    task send_frame(input integer seed, input integer line_count);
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
            tia_vblank = 1;
        end
    endtask

    integer visible_frame = 0, checked_pixels = 0;
    integer px, py;
    reg displayed_before = 0;
    reg [6:0] expected;
    always @(negedge video_clk) begin
        if (displayed_before != dut.displayed) begin
            if (visible_frame == 1 && checked_pixels < 480 * 384)
                $fatal(1, "The displayed bank changed before a complete VGA picture");
            visible_frame = visible_frame + 1;
            checked_pixels = 0;
        end
        displayed_before = dut.displayed;
        px = dut.hpos - 1;
        py = dut.vpos;
        if (visible_frame > 0) begin
            if (picture !== (px >= 80 && px < 560 && py >= 48 && py < 432))
                $fatal(1, "Incorrect VGA picture window at %d,%d", px, py);
            if (picture) begin
                expected = ((visible_frame == 1 ? 19 : 97) + (px - 80) / 3 + (py - 48) / 2) % 128;
                if (color !== expected)
                    $fatal(1, "Color mismatch at %d,%d: %d != %d", px, py, color, expected);
                checked_pixels = checked_pixels + 1;
            end
        end
    end

    initial begin
        send_frame(19, 192);
        wait (visible_frame == 1);
        wait (dut.display_sync[1] == dut.published);
        send_frame(45, 33);
        if (dut.published !== 1'b1)
            $fatal(1, "An incomplete TIA frame became visible");
        send_frame(97, 192);
        wait (visible_frame == 2);
        wait (checked_pixels == 480 * 384);
        $display("PASS: complete TIA frames scale 3x2, swap during blanking, and reject partial frames");
        $finish;
    end

    initial begin
        #9000000 $fatal(1, "Framebuffer test timed out");
    end
endmodule
