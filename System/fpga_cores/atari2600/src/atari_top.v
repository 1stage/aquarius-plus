// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_top #(
    parameter HC_SAMPLE_BITS = 18
) (
    input  wire        sysclk,
    input  wire        ebus_reset_n,
    output wire        ebus_phi,
    inout  wire [15:0] ebus_a,
    inout  wire  [7:0] ebus_d,
    inout  wire        ebus_rd_n, ebus_wr_n, ebus_mreq_n, ebus_iorq_n,
    inout  wire        ebus_int_n, ebus_busreq_n,
    input  wire        ebus_busack_n,
    output wire  [4:0] ebus_ba,
    output wire        ebus_ram_ce_n, ebus_cart_ce_n, ebus_ram_we_n,
    output wire        audio_l, audio_r,
    output wire        cassette_out,
    input  wire        cassette_in,
    output wire        printer_out,
    input  wire        printer_in,
    inout  wire  [8:0] exp,
    input  wire        has_z80,
    input  wire  [7:0] hc1, hc2,
    output wire        hc1_ground, hc2_ground,
    output wire  [3:0] vga_r, vga_g, vga_b,
    output wire        vga_hsync, vga_vsync,
    output wire        esp_tx,
    input  wire        esp_rx,
    output wire        esp_rts,
    input  wire        esp_cts,
    input  wire        esp_ssel_n, esp_sclk, esp_mosi,
    output wire        esp_miso, esp_notify
);
    // Only the local SRAM controller drives memory cycles on the Z80 bus.
    assign ebus_iorq_n   = 1'bz;
    assign ebus_int_n    = 1'bz;
    assign ebus_cart_ce_n = 1'b1;
    assign exp          = 9'bz;
    assign hc1_ground   = 1'b0;
    assign hc2_ground   = 1'b0;
    assign cassette_out = 1'b0;
    assign printer_out  = 1'b1;

    wire clk, video_clk, tia_clk;
    aqp_clkctrl clocks (.clk_in(sysclk), .clk_out(clk), .video_clk(video_clk), .video_mode(1'b1));
    reg [3:0] tia_divider = 0;
    always @(posedge clk)
        tia_divider <= tia_divider + 1'b1;
    assign ebus_phi = tia_divider[3];
    BUFG tia_clock (.I(tia_divider[3]), .O(tia_clk));

    wire external_reset;
    reset_sync board_reset (.async_rst_in(!ebus_reset_n), .clk(clk), .reset_out(external_reset));
    reg [15:0] boot_count = 0;
    wire booting = !boot_count[15];
    always @(posedge clk)
        if (booting)
            boot_count <= boot_count + 1'b1;

    wire spi_msg_end;
    wire [7:0] spi_cmd;
    wire [63:0] spi_rxdata;
    wire [9:0] text_address;
    wire [15:0] text_data;
    wire text_write;
    wire [10:0] font_address;
    wire [7:0] font_data;
    wire font_write;
    wire [3:0] palette_address;
    wire [15:0] palette_data;
    wire palette_write;

    aqp_esp_spi esp (
        .clk(clk), .reset(booting), .sysinfo_core_type(8'h01), .sysinfo_flags(8'h00),
        .sysinfo_version_major(8'h00), .sysinfo_version_minor(8'h14),
        .core_name({"Atari 2600", 48'h0}),
        // The SPI state machine samples this divider bit in the clk domain.
        .ebus_phi(tia_divider[3]), .spibm_rddata(8'hFF), .spibm_a(), .spibm_wrdata(),
        .spibm_wrdata_en(), .spibm_rd_n(), .spibm_wr_n(), .spibm_mreq_n(),
        .spibm_iorq_n(), .spibm_busreq_n(),
        .spi_msg_end(spi_msg_end), .spi_cmd(spi_cmd), .spi_rxdata(spi_rxdata),
        .spi_txdata(64'b0), .spi_txdata_valid(1'b0),
        .ovl_text_addr(text_address), .ovl_text_wrdata(text_data), .ovl_text_wr(text_write),
        .ovl_font_addr(font_address), .ovl_font_wrdata(font_data), .ovl_font_wr(font_write),
        .ovl_palette_addr(palette_address), .ovl_palette_wrdata(palette_data), .ovl_palette_wr(palette_write),
        .esp_ssel_n(esp_ssel_n), .esp_sclk(esp_sclk), .esp_mosi(esp_mosi), .esp_miso(esp_miso),
        .esp_notify(esp_notify)
    );

    // Active-low Aquarius+ keyboard matrix indices. See AqKeyboardDefs.h.
    localparam KEY_BACKSPACE = 1, KEY_RETURN = 3, KEY_UP = 14, KEY_LEFT = 22, KEY_DOWN = 23,
               KEY_C = 36, KEY_PGUP = 38, KEY_PGDN = 39, KEY_R = 43, KEY_X = 45,
               KEY_3 = 48, KEY_S = 50, KEY_Z = 51, KEY_2 = 56,
               KEY_1 = 58, KEY_CTRL = 61;
    reg [63:0] keys = {64{1'b1}};
    reg [7:0] esp_controller = 8'hFF, esp_controller_two = 8'hFF;
    // Accept the physical pad code after two samples, 4.6 ms apart.
    reg [HC_SAMPLE_BITS-1:0] controller_divider = 0;
    wire sample_controllers = &controller_divider;
    always @(posedge clk)
        controller_divider <= controller_divider + 1'b1;

    wire [4:0] pad_one, pad_two;
    wire [1:0] disc_one_horizontal;
    wire select_one, reset_one, selector_one, difficulty_one;
    wire select_two, reset_two, selector_two, difficulty_two;
    atari_hand_controller controller_one (
        .clk(clk), .sample(sample_controllers), .pins(hc1), .esp(esp_controller), .joystick(pad_one),
        .disc_horizontal(disc_one_horizontal),
        .select_game(select_one), .reset_game(reset_one), .selector(selector_one), .difficulty(difficulty_one)
    );
    atari_hand_controller controller_two (
        .clk(clk), .sample(sample_controllers), .pins(hc2), .esp(esp_controller_two), .joystick(pad_two),
        .disc_horizontal(),
        .select_game(select_two), .reset_game(reset_two), .selector(selector_two), .difficulty(difficulty_two)
    );

    wire selector_button = selector_one || selector_two;
    reg selector_held = 0, left_difficulty_held = 0, right_difficulty_held = 0;
    wire selector_press = selector_button && !selector_held;
    wire left_difficulty_press = difficulty_one && !left_difficulty_held;
    wire right_difficulty_press = difficulty_two && !right_difficulty_held;
    reg [7:0] reset_count = 0;
    reg help_requested = 0;
    reg color_mode = 1, left_difficulty_a = 0, right_difficulty_a = 0;
    wire browser_visible;
    wire keyboard_packet = spi_msg_end && spi_cmd == 8'h10;
    wire menu_keys = keyboard_packet && spi_rxdata[KEY_CTRL];
    wire [63:0] pressed = keys & ~spi_rxdata;
    wire browser_open = (menu_keys && pressed[KEY_R]) || (selector_press && !browser_visible);
    wire browser_resume = (menu_keys && pressed[KEY_Z]) || (selector_press && browser_visible);
    // The stock ESP sends F12 as a keyboard-buffer character.
    localparam [7:0] CMD_WRITE_KBBUF = 8'h12, CHAR_F12 = 8'h93;
    wire help_toggle = spi_msg_end && spi_cmd == CMD_WRITE_KBBUF &&
                       spi_rxdata[63:56] == CHAR_F12 && keys[KEY_CTRL] && !browser_visible;
    wire keyboard_switches = menu_keys && !help_requested && !help_toggle;
    wire pad_difficulty = !browser_visible && !help_requested && !help_toggle && keys[KEY_CTRL];
    always @(posedge clk) begin
        selector_held <= selector_button;
        left_difficulty_held <= difficulty_one;
        right_difficulty_held <= difficulty_two;
        if (browser_open)
            help_requested <= 0;
        else if (help_toggle)
            help_requested <= !help_requested;
        if (keyboard_switches && pressed[KEY_C])
            color_mode <= !color_mode;
        if ((keyboard_switches && pressed[KEY_2]) || (pad_difficulty && left_difficulty_press))
            left_difficulty_a <= !left_difficulty_a;
        if ((keyboard_switches && pressed[KEY_3]) || (pad_difficulty && right_difficulty_press))
            right_difficulty_a <= !right_difficulty_a;
        if (keyboard_packet)
            keys <= spi_rxdata;
        if (spi_msg_end && spi_cmd == 8'h11)
            {esp_controller_two, esp_controller} <= spi_rxdata[63:48];
        if (spi_msg_end && spi_cmd == 8'h01)
            reset_count <= 8'hFF;
        else if (reset_count != 0)
            reset_count <= reset_count - 1'b1;
    end

    wire bus_owned, cart_write, cart_ready, cart_loaded, cart_done, cart_slot, write_slot, cart_commit;
    wire [14:0] cart_address, read_address;
    wire [3:0] cart_mode, cart_last_bank;
    wire cart_paddle, cart_night_driver;
    wire [7:0] cart_data, read_data;
    wire cart_write_ram, read_ram, game_write, game_write_slot;
    wire [10:0] game_write_address;
    wire [7:0] game_write_data;
    wire [1:0] cart_result;
    wire start_load;
    wire [9:0] file_length, file_index;
    wire [4:0] file_mode;
    wire [7:0] file_byte, dir_rx;
    wire [8:0] dir_tx;
    wire dir_send, dir_ready, dir_receive, uart_error;
    atari_sd_loader sd_loader (
        .clk(clk), .reset(booting || !bus_owned), .esp_tx(esp_tx), .esp_rx(esp_rx),
        .esp_rts(esp_rts), .esp_cts(esp_cts), .cart_write(cart_write),
        .cart_ready(cart_ready), .cart_address(cart_address), .cart_data(cart_data), .cart_write_ram(cart_write_ram),
        .cart_loaded(cart_loaded), .cart_mode(cart_mode), .cart_paddle(cart_paddle),
        .cart_night_driver(cart_night_driver),
        .cart_last_bank(cart_last_bank), .cart_slot(cart_slot),
        .cart_commit(cart_commit), .write_slot(write_slot), .cart_done(cart_done), .cart_result(cart_result),
        .start(start_load), .path_length(file_length), .required_mode(file_mode),
        .path_index(file_index), .path_data(file_byte), .dir_tx(dir_tx), .dir_send(dir_send),
        .dir_ready(dir_ready), .dir_rx(dir_rx), .dir_receive(dir_receive), .uart_error(uart_error)
    );
    atari_cart_sram cart_sram (
        .clk(clk), .booting(booting), .has_z80(has_z80), .ebus_busack_n(ebus_busack_n),
        .ebus_busreq_n(ebus_busreq_n), .ebus_a(ebus_a), .ebus_d(ebus_d),
        .ebus_rd_n(ebus_rd_n), .ebus_wr_n(ebus_wr_n), .ebus_mreq_n(ebus_mreq_n),
        .ebus_ba(ebus_ba), .ebus_ram_ce_n(ebus_ram_ce_n), .ebus_ram_we_n(ebus_ram_we_n),
        .bus_owned(bus_owned), .cart_write(cart_write), .cart_ready(cart_ready),
        .cart_address(cart_address), .cart_data(cart_data), .cart_write_ram(cart_write_ram), .cart_loaded(cart_loaded),
        .cart_slot(cart_slot), .write_slot(write_slot),
        .read_address(read_address), .read_data(read_data), .read_ram(read_ram),
        .game_write(game_write), .game_write_slot(game_write_slot),
        .game_write_address(game_write_address), .game_write_data(game_write_data)
    );

    (* ASYNC_REG = "TRUE" *) reg [1:0] cart_load_sync = 0, cart_slot_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] cart_commit_sync = 0, browser_pause_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [3:0] cart_mode_meta = 0, cart_mode_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg [3:0] last_bank_meta = 0, last_bank_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg cart_paddle_meta = 0, cart_paddle_sync = 0;
    (* ASYNC_REG = "TRUE" *) reg cart_night_meta = 0, cart_night_sync = 0;
    reg cart_active = 0;
    reg active_slot = 0;
    reg active_paddle = 0, active_night_driver = 0;
    reg seen_commit = 0;
    reg [3:0] active_mode = 0, active_last_bank = 0;
    reg [4:0] cart_reset_count = 0;
    always @(posedge tia_clk) begin
        cart_load_sync <= {cart_load_sync[0], cart_loaded};
        cart_slot_sync <= {cart_slot_sync[0], cart_slot};
        cart_commit_sync <= {cart_commit_sync[0], cart_commit};
        browser_pause_sync <= {browser_pause_sync[0], browser_visible};
        // The loader publishes the slot, mapper, bank count, and controller mode with commit.
        cart_mode_meta <= cart_mode;
        cart_mode_sync <= cart_mode_meta;
        last_bank_meta <= cart_last_bank;
        last_bank_sync <= last_bank_meta;
        cart_paddle_meta <= cart_paddle;
        cart_paddle_sync <= cart_paddle_meta;
        cart_night_meta <= cart_night_driver;
        cart_night_sync <= cart_night_meta;
        if (cart_load_sync[1] != cart_active || cart_commit_sync[1] != seen_commit) begin
            cart_active <= cart_load_sync[1];
            seen_commit <= cart_commit_sync[1];
            cart_reset_count <= 31;
        end else if (cart_reset_count != 0) begin
            // Allow the synchronized payload another TIA clock to settle.
            if (cart_reset_count == 31) begin
                active_slot <= cart_slot_sync[1];
                active_mode <= cart_mode_sync;
                active_paddle <= cart_paddle_sync;
                active_night_driver <= cart_night_sync;
                active_last_bank <= last_bank_sync;
            end
            cart_reset_count <= cart_reset_count - 1'b1;
        end
    end

    wire console_reset;
    reset_sync cartridge_reset (
        .async_rst_in(booting || external_reset || reset_count != 0),
        .clk(tia_clk), .reset_out(console_reset)
    );

    // The stock keyboard arrows, X and Space contribute to Atari port 1.
    wire [4:0] input_keys = {keys[15], keys[22], keys[23], keys[14], keys[45] && keys[52]};
    (* ASYNC_REG = "TRUE" *) reg [4:0] joystick_meta = 5'b11111;
    (* ASYNC_REG = "TRUE" *) reg [4:0] joystick = 5'b11111;
    (* ASYNC_REG = "TRUE" *) reg [4:0] joystick_two_meta = 5'b11111, joystick_two = 5'b11111;
    (* ASYNC_REG = "TRUE" *) reg [1:0] disc_one_meta = 2'b11, disc_one = 2'b11;
    always @(posedge tia_clk) begin
        joystick_meta <= pad_one & input_keys;
        joystick <= joystick_meta;
        joystick_two_meta <= pad_two;
        joystick_two <= joystick_two_meta;
        disc_one_meta <= disc_one_horizontal;
        disc_one <= disc_one_meta;
    end

    // RIOT SWCHB bits 1 and 0 are active-low, momentary Game Select and Reset.
    wire [1:0] switch_buttons = help_requested || browser_visible || !keys[KEY_CTRL] ? 2'b11 :
                                {keys[KEY_S] && !(select_one || select_two),
                                 keys[KEY_1] && !(reset_one || reset_two)};
    (* ASYNC_REG = "TRUE" *) reg [7:0] switches_meta = 8'h3F, console_switches = 8'h3F;
    always @(posedge tia_clk) begin
        switches_meta <= {right_difficulty_a, left_difficulty_a, 2'b11, color_mode, 1'b1, switch_buttons};
        console_switches <= switches_meta;
    end

    reg [3:0] menu_pad_previous = 4'hF;
    wire [3:0] menu_pad = pad_one[3:0];
    always @(posedge clk)
        menu_pad_previous <= menu_pad;
    wire [3:0] menu_pad_pressed = menu_pad_previous & ~menu_pad;
    wire browser_busy, browser_more, browser_earlier;
    wire [2:0] browser_status;
    wire [3:0] browser_cursor, browser_count;
    wire [7:0] browser_dirs, video_entry_byte, video_path_byte;
    wire [9:0] browser_path_length, video_path_addr;
    wire [10:0] video_entry_addr;
    atari_cart_browser browser (
        .clk(clk), .reset(booting || !bus_owned),
        .open_menu(browser_open), .resume(browser_resume),
        .up((menu_keys && pressed[KEY_UP]) || menu_pad_pressed[1]),
        .down((menu_keys && pressed[KEY_DOWN]) || menu_pad_pressed[2]),
        .parent((menu_keys && (pressed[KEY_LEFT] || pressed[KEY_BACKSPACE])) || menu_pad_pressed[3]),
        .choose((menu_keys && (pressed[KEY_RETURN] || pressed[KEY_X])) || menu_pad_pressed[0]),
        .page_up(menu_keys && pressed[KEY_PGUP]), .page_down(menu_keys && pressed[KEY_PGDN]),
        .cart_done(cart_done), .cart_loaded(cart_loaded), .cart_result(cart_result),
        .start_load(start_load), .file_length(file_length), .file_mode(file_mode),
        .file_index(file_index), .file_byte(file_byte), .dir_tx(dir_tx), .dir_send(dir_send),
        .dir_ready(dir_ready), .dir_receive(dir_receive), .dir_rx(dir_rx), .uart_error(uart_error),
        .visible(browser_visible), .busy(browser_busy), .status(browser_status),
        .cursor(browser_cursor), .count(browser_count), .directories(browser_dirs),
        .more(browser_more), .earlier(browser_earlier), .path_length(browser_path_length),
        .video_clk(video_clk), .video_entry_addr(video_entry_addr), .video_entry_byte(video_entry_byte),
        .video_path_addr(video_path_addr), .video_path_byte(video_path_byte)
    );

    wire [6:0] tia_color, pixel;
    wire tia_hblank, tia_vblank, tia_vsync;
    wire [4:0] tia_audio;
    atari_console console (
        .clk(tia_clk), .reset(console_reset || cart_reset_count != 0), .joystick(joystick), .joystick_two(joystick_two),
        .pause(browser_pause_sync[1] && !console_reset && cart_reset_count == 0),
        .console_switches(console_switches),
        .sram_active(cart_active), .cart_mode(active_mode), .cart_last_bank(active_last_bank), .cart_slot(active_slot),
        .cart_paddle(active_paddle), .cart_night_driver(active_night_driver), .paddle_disc(disc_one),
        .sram_address(read_address), .sram_data(read_data), .sram_read_ram(read_ram),
        .ram_write(game_write), .ram_write_slot(game_write_slot),
        .ram_write_address(game_write_address), .ram_write_data(game_write_data),
        .color_index(tia_color),
        .hblank(tia_hblank), .vblank(tia_vblank), .vsync(tia_vsync), .audio_sample(tia_audio)
    );

    atari_audio audio (
        .clk(clk), .tia_clk(tia_clk), .tia_sample(tia_audio),
        .mute(booting || !bus_owned || external_reset || reset_count != 0 || browser_visible || help_requested),
        .audio_l(audio_l), .audio_r(audio_r)
    );

    wire video_de, video_hsync, video_vsync, picture;
    wire [9:0] video_x, video_y;
    atari_framebuffer frame (
        .tia_clk(tia_clk), .tia_hblank(tia_hblank), .tia_vblank(tia_vblank),
        .tia_vsync(tia_vsync), .tia_color(tia_color), .video_clk(video_clk),
        .video_hsync(video_hsync), .video_vsync(video_vsync), .video_de(video_de),
        .video_x(video_x), .video_y(video_y), .picture(picture), .color(pixel),
        .combine_frames(cart_active && active_night_driver)
    );

    wire [11:0] rgb;
    reg picture_palette = 0;
    always @(posedge video_clk)
        picture_palette <= picture;
    atari_ntsc_palette color_table (.clk(video_clk), .color(pixel), .rgb(rgb));

    wire [1:0] help_input_mode = cart_active && active_mode == 4'h7 ? 2'd2 :
                                 cart_active && active_paddle ? 2'd1 : 2'd0;
    (* ASYNC_REG = "TRUE" *) reg [7:0] help_meta = 0, help_sync = 0;
    always @(posedge video_clk) begin
        help_meta <= {help_requested, cart_done, cart_loaded, help_input_mode,
                      color_mode, left_difficulty_a, right_difficulty_a};
        help_sync <= help_meta;
    end
    wire [11:0] help_rgb;
    wire show_help;
    wire [7:0] help_character, browser_character, menu_glyph;
    wire [2:0] browser_font_row;
    atari_help help (
        .enabled(help_sync[7]), .cart_done(help_sync[6]), .cart_loaded(help_sync[5]),
        .input_mode(help_sync[4:3]), .color_mode(help_sync[2]),
        .left_expert(help_sync[1]), .right_expert(help_sync[0]),
        .x(video_x), .y(video_y), .glyph(menu_glyph), .character(help_character),
        .visible(show_help), .rgb(help_rgb)
    );

    wire [11:0] game_rgb = picture_palette ? rgb : 12'b0;
    wire show_browser;
    wire [11:0] browser_rgb;
    atari_cart_menu cart_menu (
        .clk(video_clk), .x(video_x), .y(video_y), .enabled(browser_visible),
        .busy(browser_busy), .more(browser_more), .earlier(browser_earlier), .status(browser_status),
        .cursor(browser_cursor), .count(browser_count), .directories(browser_dirs),
        .path_length(browser_path_length), .entry_addr(video_entry_addr), .entry_byte(video_entry_byte),
        .path_addr(video_path_addr), .path_byte(video_path_byte), .glyph(menu_glyph),
        .font_character(browser_character), .font_row(browser_font_row), .visible(show_browser), .rgb(browser_rgb)
    );
    // The two Atari panels are mutually exclusive on screen and use the same font.
    atari_help_font menu_font (
        .character(show_browser ? browser_character : help_character),
        .row(show_browser ? browser_font_row : video_y[3:1]), .bits(menu_glyph)
    );
    wire [11:0] screen_rgb = show_browser ? browser_rgb : show_help ? help_rgb : game_rgb;

    aqp_overlay overlay (
        .video_clk(video_clk), .video_r(screen_rgb[11:8]),
        .video_g(screen_rgb[7:4]), .video_b(screen_rgb[3:0]),
        .video_de(video_de), .video_hsync(video_hsync), .video_vsync(video_vsync),
        .video_newframe(1'b0), .video_oddline(1'b0), .video_mode(1'b1), .ovl_clk(clk),
        .ovl_text_addr(text_address), .ovl_text_wrdata(text_data), .ovl_text_wr(text_write),
        .ovl_font_addr(font_address), .ovl_font_wrdata(font_data), .ovl_font_wr(font_write),
        .ovl_palette_addr(palette_address), .ovl_palette_wrdata(palette_data), .ovl_palette_wr(palette_write),
        .vga_r(vga_r), .vga_g(vga_g), .vga_b(vga_b), .vga_hsync(vga_hsync), .vga_vsync(vga_vsync)
    );
endmodule

`default_nettype wire
