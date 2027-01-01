// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_audio (
    input  wire       clk,
    input  wire       tia_clk,
    input  wire [4:0] tia_sample,
    input  wire       mute,
    output wire       audio_l,
    output wire       audio_r
);
    reg sample_event = 0;
    always @(posedge tia_clk)
        sample_event <= !sample_event;

    (* ASYNC_REG = "TRUE" *) reg sample_event_meta = 0;
    (* ASYNC_REG = "TRUE" *) reg sample_event_sync = 0;
    reg seen_event = 0;
    reg [4:0] latched_sample = 0;
    always @(posedge clk) begin
        sample_event_meta <= sample_event;
        sample_event_sync <= sample_event_meta;
        if (sample_event_sync != seen_event) begin
            seen_event <= sample_event_sync;
            // The console registers the sample on the TIA clock. The event
            // settles here before the console can update the sample again.
            latched_sample <= tia_sample;
        end
    end

    // The DAC flips the sign bit internally. Send the TIA's unsigned amplitude
    // on both pins with zero duty at silence and 30/64 at the loudest mix.
    wire [15:0] dac_sample = {1'b1, mute ? 5'd0 : latched_sample, 10'd0};
    aqp_pwm_dac dac (
        .clk(clk), .left_data(dac_sample), .right_data(dac_sample),
        .audio_l(audio_l), .audio_r(audio_r)
    );
endmodule

`default_nettype wire
