// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_cart_menu (
    input  wire        clk,
    input  wire [9:0]  x, y,
    input  wire        enabled, busy, more, earlier,
    input  wire [2:0]  status,
    input  wire [3:0]  cursor, count,
    input  wire [7:0]  directories,
    input  wire [9:0]  path_length,
    output wire [10:0] entry_addr,
    input  wire [7:0]  entry_byte,
    output wire [9:0]  path_addr,
    input  wire [7:0]  path_byte,
    input  wire [7:0]  glyph,
    output wire [7:0]  font_character,
    output wire [2:0]  font_row,
    output wire        visible,
    output wire [11:0] rgb
);
    (* ASYNC_REG = "TRUE" *) reg [32:0] menu_meta = 0, menu_sync = 0;
    always @(posedge clk) begin
        menu_meta <= {enabled, busy, more, earlier, status, cursor, count, directories, path_length};
        menu_sync <= menu_meta;
    end

    wire working, below, above;
    wire [2:0] message;
    wire [3:0] selected, rows;
    wire [7:0] folders;
    wire [9:0] path_size;
    assign {visible, working, below, above, message, selected, rows, folders, path_size} = menu_sync;
    wire [5:0] column = x[9:4];
    wire [2:0] entry_row = y[8:4] - 5'd6;
    wire shortened = path_size > 35;
    // Column 5 is the leading slash of the relative path. On a long path,
    // leave the fixed roms/ prefix visible and show the last 31 bytes.
    assign path_addr = shortened ? path_size - 10'd31 + {4'b0, column} - 10'd9 :
                                   {4'b0, column} - 10'd5;
    assign entry_addr = {entry_row, 2'b00, column - 6'd2};

    reg [9:0] pixel_x, pixel_y;
    always @(posedge clk) begin
        pixel_x <= x;
        pixel_y <= y;
    end
    wire [5:0] col = pixel_x[9:4];
    wire [4:0] row = pixel_y[8:4];
    wire [2:0] item = row - 5'd6;
    wire on_parent = row == 5 && path_size != 0;
    wire on_item = row >= 6 && row < 14 && {1'b0, item} < rows;
    wire scroll_up = !working && col == 39 && row == 6 && above;
    wire scroll_down = !working && col == 39 && row == 13 && below;
    wire highlight = !working && ((on_parent && selected == 0) ||
                     (on_item && selected == {1'b0, item} + 1'b1));
    localparam [39:0] ROOT_LABEL = " ROMS";
    reg [319:0] line;
    reg [7:0] character;
    always @* begin
        line = {40{8'h20}};
        case (row)
            2: line = " ATARI 2600 CARTRIDGE SELECTOR          ";
            5: if (on_parent)
                line = " UP ONE LEVEL                           ";
            15: begin
                if (working)
                    line = " READING SD CARD...                     ";
                else case (message)
                    2: line = " CANNOT READ FOLDER                     ";
                    3: line = " INVALID OR UNSUPPORTED CARTRIDGE       ";
                    4: line = " PATH TOO LONG                          ";
                    5: line = " SD I/O ERROR. RELOAD CORE TO RETRY     ";
                    default: if (rows == 0)
                        line = " NO SUPPORTED CARTRIDGES HERE           ";
                endcase
            end
            18: line = " UP/DOWN SCROLL  ENTER/X/K1/K4 OPEN     ";
            19: line = " PGUP/PGDN JUMP  LEFT PARENT   R ROOT   ";
            20: line = " Z/K5 RESUME                            ";
            default: line = {40{8'h20}};
        endcase
        character = col < 40 ? line[(39 - col) * 8 +: 8] : 8'h20;
        if (row == 4) begin
            if (col < 5)
                character = ROOT_LABEL[(4 - col) * 8 +: 8];
            else if (shortened && col < 9)
                character = col == 5 ? "/" : ".";
            else if (col == 5 && path_size == 0)
                character = "/";
            else if (path_size != 0 && (shortened || col < path_size + 10'd5))
                character = path_byte;
        end else if (scroll_up)
            character = "^";
        else if (scroll_down)
            character = "v";
        else if (!working && on_item) begin
            if (col >= 2 && col < 38)
                character = entry_byte;
            else if (col == 38 && folders[item])
                character = ">";
        end
    end

    assign font_character = character >= 32 && character <= 126 ? character : "?";
    assign font_row = pixel_y[3:1];
    assign rgb = glyph[7 - pixel_x[3:1]] ? (row == 2 || scroll_up || scroll_down ? 12'hFFD : 12'hCDE) :
                 highlight ? 12'h346 : 12'h124;
endmodule

`default_nettype wire
