// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_help (
    input  wire        enabled, cart_done, cart_loaded,
    input  wire [9:0]  x, y,
    output wire        visible,
    output wire [11:0] rgb
);
    assign visible = enabled && x >= 80 && x < 592 && y >= 96 && y < 320;
    wire [5:0] column = x[9:4] - 6'd6;
    reg [239:0] line;
    always @* begin
        case (y[8:4])
            5'd7: line = "ATARI 2600 CONTROLS           ";
            5'd9: line = "ARROWS       MOVE             ";
            5'd10: line = "SPACE OR X   FIRE             ";
            5'd12: line = "CTRL+ESC     RESTART          ";
            5'd13: line = "CTRL+TAB     AQUARIUS+ MENU   ";
            5'd15: line = "TAB          CLOSE HELP       ";
            5'd17: line = cart_loaded ? "SD CARTRIDGE ACTIVE           " :
                          cart_done   ? "SD: BUILT-IN JOYSTICK CHECK    " :
                                        "SD CARTRIDGE LOADING          ";
            default: line = {30{8'h20}};
        endcase
    end
    wire [7:0] character = column < 30 ? line[(29 - column) * 8 +: 8] : 8'h20;
    wire [7:0] glyph;
    atari_help_font font (.character(character), .row(y[3:1]), .bits(glyph));
    wire text_pixel = glyph[7 - x[3:1]];
    wire header = y[8:4] == 7;
    wire status = y[8:4] == 17;
    assign rgb = text_pixel ? (header ? 12'hfff : status ? 12'h8df : 12'hcde) : 12'h124;
endmodule

`default_nettype wire
