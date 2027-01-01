// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_hand_controller (
    input  wire       clk, sample,
    input  wire [7:0] pins, esp,
    output wire [4:0] joystick,
    output wire [1:0] disc_horizontal,
    output wire       select_game, reset_game, selector, difficulty
);
    (* ASYNC_REG = "TRUE" *) reg [7:0] pins_meta = 8'hFF, pins_sync = 8'hFF;
    reg [7:0] previous_sample = 8'hFF, stable_pins = 8'hFF;
    always @(posedge clk) begin
        pins_meta <= pins;
        pins_sync <= pins_meta;
        if (sample) begin
            previous_sample <= pins_sync;
            if (pins_sync == previous_sample)
                stable_pins <= pins_sync;
        end
    end

    // Disc and K1/K4 are independent. Bit 7 low identifies the other keypad
    // buttons, whose codes otherwise look like movement or K4 fire.
    function [4:0] decode_joystick(input [7:0] raw);
        decode_joystick = raw[7] ? {raw[1], raw[3], raw[0], raw[2], raw[6] & raw[5]} : 5'h1F;
    endfunction

    function [3:0] decode_keypad(input [7:0] raw);
        case (raw)
            8'h7B: decode_keypad = 4'b0001; // K2
            8'h5F: decode_keypad = 4'b0010; // K3
            8'h7D: decode_keypad = 4'b0100; // K5
            8'h7E: decode_keypad = 4'b1000; // K6
            default: decode_keypad = 4'b0000;
        endcase
    endfunction

    // Decode separately so physical and ESP inputs cannot form a keypad code.
    wire [4:0] physical = decode_joystick(stable_pins);
    assign disc_horizontal = physical[4:3];
    assign joystick = physical & decode_joystick(esp);
    assign {difficulty, selector, reset_game, select_game} =
        decode_keypad(stable_pins) | decode_keypad(esp);
endmodule

`default_nettype wire
