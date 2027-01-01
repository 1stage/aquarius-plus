// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_help (
    input  wire        enabled, cart_done, cart_loaded,
    input  wire [1:0]  input_mode,
    input  wire        color_mode, left_expert, right_expert,
    input  wire [9:0]  x, y,
    input  wire [7:0]  glyph,
    output wire [7:0]  character,
    output wire        visible,
    output wire [11:0] rgb
);
    wire inside_panel;
    wire [11:0] foreground, background;
    wire [1:0] cart_state = cart_loaded ? 2'd1 : cart_done ? 2'd0 : 2'd2;
    atari_help_layout layout (
        .x(x), .y(y), .input_mode(input_mode), .cart_state(cart_state),
        .black_and_white(!color_mode), .left_expert(left_expert), .right_expert(right_expert),
        .inside_panel(inside_panel), .character(character), .foreground(foreground), .background(background)
    );
    assign visible = enabled && inside_panel;
    assign rgb = glyph[7 - x[3:1]] ? foreground : background;
endmodule

`default_nettype wire
