// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_top (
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
    assign audio_l      = 1'b0;
    assign audio_r      = 1'b0;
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
        .sysinfo_version_major(8'h00), .sysinfo_version_minor(8'h02),
        .core_name("Atari 2600 Test "),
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

    reg [63:0] keys = {64{1'b1}};
    reg [7:0] esp_controller = 8'hFF;
    reg [7:0] reset_count = 0;
    reg help_requested = 0;
    always @(posedge clk) begin
        if (spi_msg_end && spi_cmd == 8'h10) begin
            if (keys[55] && !spi_rxdata[55] && spi_rxdata[61])
                help_requested <= !help_requested;
            keys <= spi_rxdata;
        end
        if (spi_msg_end && spi_cmd == 8'h11)
            esp_controller <= spi_rxdata[55:48];
        if (spi_msg_end && spi_cmd == 8'h01)
            reset_count <= 8'hFF;
        else if (reset_count != 0)
            reset_count <= reset_count - 1'b1;
    end

    wire bus_owned, cart_write, cart_ready, cart_loaded, cart_mirror, cart_done;
    wire [11:0] cart_address, read_address;
    wire [7:0] cart_data, read_data;
    atari_sd_loader sd_loader (
        .clk(clk), .reset(booting || !bus_owned), .esp_tx(esp_tx), .esp_rx(esp_rx),
        .esp_rts(esp_rts), .esp_cts(esp_cts), .cart_write(cart_write),
        .cart_ready(cart_ready), .cart_address(cart_address), .cart_data(cart_data),
        .cart_loaded(cart_loaded), .cart_mirror(cart_mirror), .cart_done(cart_done)
    );
    atari_cart_sram cart_sram (
        .clk(clk), .booting(booting), .has_z80(has_z80), .ebus_busack_n(ebus_busack_n),
        .ebus_busreq_n(ebus_busreq_n), .ebus_a(ebus_a), .ebus_d(ebus_d),
        .ebus_rd_n(ebus_rd_n), .ebus_wr_n(ebus_wr_n), .ebus_mreq_n(ebus_mreq_n),
        .ebus_ba(ebus_ba), .ebus_ram_ce_n(ebus_ram_ce_n), .ebus_ram_we_n(ebus_ram_we_n),
        .bus_owned(bus_owned), .cart_write(cart_write), .cart_ready(cart_ready),
        .cart_address(cart_address), .cart_data(cart_data), .cart_loaded(cart_loaded),
        .read_address(read_address), .read_data(read_data)
    );

    (* ASYNC_REG = "TRUE" *) reg [1:0] cart_load_sync = 0, cart_mirror_sync = 0;
    reg cart_active = 0;
    reg cart_small = 0;
    reg [4:0] cart_reset_count = 0;
    always @(posedge tia_clk) begin
        cart_load_sync <= {cart_load_sync[0], cart_loaded};
        cart_mirror_sync <= {cart_mirror_sync[0], cart_mirror};
        if (cart_load_sync[1] != cart_active) begin
            cart_active <= cart_load_sync[1];
            cart_small <= cart_mirror_sync[1];
            cart_reset_count <= 31;
        end else if (cart_reset_count != 0)
            cart_reset_count <= cart_reset_count - 1'b1;
    end

    wire console_reset;
    reset_sync cartridge_reset (
        .async_rst_in(booting || external_reset || reset_count != 0),
        .clk(tia_clk), .reset_out(console_reset)
    );

    // Stock AQMS active-low direction and X mappings. Space is also fire.
    wire [4:0] input_pins = {hc1[1], hc1[3], hc1[0], hc1[2], hc1[6]};
    wire [4:0] input_esp = {esp_controller[1], esp_controller[3], esp_controller[0],
                            esp_controller[2], esp_controller[6]};
    wire [4:0] input_keys = {keys[15], keys[22], keys[23], keys[14], keys[45] && keys[52]};
    (* ASYNC_REG = "TRUE" *) reg [4:0] joystick_meta = 5'b11111;
    (* ASYNC_REG = "TRUE" *) reg [4:0] joystick = 5'b11111;
    always @(posedge tia_clk) begin
        joystick_meta <= input_pins & input_esp & input_keys;
        joystick <= joystick_meta;
    end

    wire [6:0] tia_color, pixel;
    wire tia_hblank, tia_vblank, tia_vsync;
    atari_console console (
        .clk(tia_clk), .reset(console_reset || cart_reset_count != 0), .joystick(joystick),
        .sram_active(cart_active), .sram_mirror(cart_small), .sram_address(read_address), .sram_data(read_data),
        .color_index(tia_color),
        .hblank(tia_hblank), .vblank(tia_vblank), .vsync(tia_vsync)
    );

    wire video_de, video_hsync, video_vsync, picture;
    wire [9:0] video_x, video_y;
    atari_framebuffer frame (
        .tia_clk(tia_clk), .tia_hblank(tia_hblank), .tia_vblank(tia_vblank),
        .tia_vsync(tia_vsync), .tia_color(tia_color), .video_clk(video_clk),
        .video_hsync(video_hsync), .video_vsync(video_vsync), .video_de(video_de),
        .video_x(video_x), .video_y(video_y), .picture(picture), .color(pixel)
    );

    wire [23:0] rgb;
    reg picture_palette = 0;
    always @(posedge video_clk)
        picture_palette <= picture;
    VGAColorTable color_table (
        .clk(video_clk), .lum({1'b0, pixel[2:0]}), .hue(pixel[6:3]), .mode(2'b00), .outColor(rgb)
    );

    (* ASYNC_REG = "TRUE" *) reg [2:0] help_meta = 0, help_sync = 0;
    always @(posedge video_clk) begin
        help_meta <= {help_requested, cart_done, cart_loaded};
        help_sync <= help_meta;
    end
    wire [11:0] help_rgb;
    wire show_help;
    atari_help help (
        .enabled(help_sync[2]), .cart_done(help_sync[1]), .cart_loaded(help_sync[0]),
        .x(video_x), .y(video_y), .visible(show_help), .rgb(help_rgb)
    );

    wire [11:0] game_rgb = picture_palette ? {rgb[23:20], rgb[15:12], rgb[7:4]} : 12'b0;
    wire [11:0] screen_rgb = show_help ? help_rgb : game_rgb;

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
