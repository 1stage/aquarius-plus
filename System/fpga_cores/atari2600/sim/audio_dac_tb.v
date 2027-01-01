// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns / 1ps

module audio_dac_tb;
    reg clk = 0;
    reg tia_clk = 0;
    always #9 clk = !clk;
    always #144 tia_clk = !tia_clk;

    reg mute = 0;
    reg [4:0] next_sample = 0;
    reg [4:0] tia_sample = 0;
    always @(posedge tia_clk)
        tia_sample <= next_sample;

    wire audio_l, audio_r;
    atari_audio dut (
        .clk(clk), .tia_clk(tia_clk), .tia_sample(tia_sample), .mute(mute),
        .audio_l(audio_l), .audio_r(audio_r)
    );

    task expect_density(input integer expected);
        integer pulses;
        begin
            pulses = 0;
            repeat (64) begin
                @(negedge clk);
                if (audio_l !== audio_r)
                    $fatal(1, "Left and right DAC outputs differ");
                if (audio_l === 1'bx)
                    $fatal(1, "DAC output is unknown");
                if (audio_l)
                    pulses = pulses + 1;
            end
            if (pulses != expected)
                $fatal(1, "Expected %0d DAC pulses, got %0d", expected, pulses);
        end
    endtask

    task set_sample(input reg [4:0] sample);
        begin
            @(negedge tia_clk);
            next_sample = sample;
            @(posedge tia_clk);
            repeat (8) @(negedge clk);
        end
    endtask

    initial begin
        repeat (3) @(negedge clk);
        expect_density(0);

        set_sample(5'd15);
        expect_density(15);
        set_sample(5'd30);
        expect_density(30);

        // Simulate opening the selector during a nonzero TIA sample. Mute
        // drains only the DAC pipeline and is independent of the TIA clock.
        mute = 1;
        repeat (3) @(negedge clk);
        expect_density(0);
        set_sample(5'd7);
        expect_density(0);

        mute = 0;
        repeat (3) @(negedge clk);
        expect_density(7);
        set_sample(5'd0);
        expect_density(0);

        $display("Atari DAC pin density and mute passed");
        $finish;
    end
endmodule
