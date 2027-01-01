// SPDX-License-Identifier: GPL-3.0-or-later
`default_nettype none
`timescale 1ns / 1ps

module atari_sd_loader #(
    parameter STARTUP_CYCLES = 28636360,
    parameter TIMEOUT_CYCLES = 57272720
) (
    input  wire        clk,
    input  wire        reset,
    output wire        esp_tx,
    input  wire        esp_rx,
    output wire        esp_rts,
    input  wire        esp_cts,
    input  wire        cart_ready,
    output wire        cart_write,
    output wire [14:0] cart_address,
    output wire [7:0]  cart_data,
    output wire        cart_write_ram,
    output reg         cart_loaded = 0,
    output reg  [3:0]  cart_mode = 0,
    output reg         cart_paddle = 0,
    output reg         cart_night_driver = 0,
    output reg  [3:0]  cart_last_bank = 0,
    output reg         cart_slot = 0,
    output reg         cart_commit = 0,
    output wire        write_slot,
    output wire        cart_done,
    output reg  [1:0]  cart_result = 0,
    input  wire        start,
    input  wire [9:0]  path_length,
    input  wire [4:0]  required_mode,
    output wire [9:0]  path_index,
    input  wire [7:0]  path_data,
    input  wire [8:0]  dir_tx,
    input  wire        dir_send,
    output wire        dir_ready,
    output wire [7:0]  dir_rx,
    output wire        dir_receive,
    output wire        uart_error
);
    localparam CART_PATH = "/cores/2600/roms/CART.BIN";
    localparam PATH_BYTES = 25;
    localparam [3:0] BOOT = 0, SEND_OPEN = 1, OPEN_RESULT = 2,
                     SEND_READ = 3, READ_RESULT = 4, COUNT_LOW = 5,
                     COUNT_HIGH = 6, PAYLOAD = 7, SEND_CLOSE = 8,
                     CLOSE_RESULT = 9, DONE = 10, CLEAR_RAM = 11, COMMIT = 12;
    // Keep these values in sync with atari_cart_map and the browser's suffixes.
    localparam [3:0] FLAT4K = 0, FLAT2K = 1, F8 = 2, F6 = 3, F4 = 4, FLAT1K = 5,
                     FA = 6, DRIVING_2K = 7, F8SC = 8, F6SC = 9, F4SC = 10, E0 = 11,
                     FE = 12, TIGERVISION = 13, E7 = 14, DPC = 15;
    localparam [4:0] AUTO = 16;
    localparam [15:0] DPC_PAYLOAD = 10240, DPC_MAX_SIZE = DPC_PAYLOAD + 256;

    reg [3:0] state = BOOT;
    reg [25:0] wait_count = 0;
    reg [10:0] tx_index = 0;
    reg [7:0] file_id;
    reg [7:0] size_low;
    reg [15:0] size, received;
    reg accepted_size = 0;
    reg size_vector_ok = 0, last_vector_ok = 0, first_vector_ok = 0;
    reg dpc_vector_low_ok = 0;
    reg use_selected_path = 0;
    reg [3:0] size_mode = 0;
    reg [10:0] clear_address;
    reg [3:0] last_bank;
    reg [31:0] rom_crc;
    reg [3:0] crc_bits = 0;

    wire full, empty, overflow, framing_error;
    wire [8:0] rx_word;
    reg rx_ready = 0;
    wire response_byte = rx_ready && !rx_word[8];
    wire [7:0] rx_data = rx_word[7:0];
    wire [15:0] count_value = {rx_data, size_low};
    reg [8:0] tx_word;
    wire sending = state == SEND_OPEN || state == SEND_READ || state == SEND_CLOSE;
    wire send_word = sending && !full;
    wire [10:0] open_length = use_selected_path ? {1'b0, path_length} : PATH_BYTES;
    wire [14:0] vector_high_address = size_mode == FLAT1K ? 15'h03FD :
                                      size_mode == FLAT2K ? 15'h07FD :
                                      size_mode == F8 || size_mode == DPC ? 15'h1FFD :
                                      size_mode == FA     ? 15'h2FFD : 15'h0FFD;
    wire [4:0] detected_mode = count_value == 1024  ? FLAT1K :
                               count_value == 2048  ? FLAT2K :
                               count_value == 4096  ? FLAT4K :
                               count_value == 8192  ? F8 :
                               count_value == 12288 ? FA :
                               count_value == 16384 ? F6 :
                               count_value == 32768 ? F4 :
                               count_value >= DPC_PAYLOAD && count_value <= DPC_MAX_SIZE ? DPC : AUTO;
    wire automatic_mode = !use_selected_path || required_mode == AUTO;
    wire [3:0] required_size_mode = required_mode == F8SC || required_mode == E0 || required_mode == FE ? F8 :
                                    required_mode == F6SC ? F6 :
                                    required_mode == F4SC ? F4 : required_mode[3:0];
    wire tigervision_size = size_mode == F8 || size_mode == F6 || size_mode == F4;
    wire e7_size = size_mode == F8 || size_mode == FA || size_mode == F6;
    wire superchip, e0, fe, tigervision, e7;
    // Identify controller wiring from the complete 2 KiB NTSC image.
    wire driving = size_mode == FLAT2K && rom_crc == ~32'hB43DA2A3;
    wire kaboom = size_mode == FLAT2K && rom_crc == ~32'h813F00F6;
    wire night_driver = size_mode == FLAT2K && rom_crc == ~32'h600D8A96;
    wire [3:0] selected_mode = !automatic_mode ? required_mode[3:0] :
                               driving ? DRIVING_2K :
                               size_mode == F8 && e0 ? E0 :
                               tigervision_size && tigervision ? TIGERVISION :
                               e7_size && e7 ? E7 :
                               size_mode == F8 && superchip ? F8SC :
                               size_mode == F6 && superchip ? F6SC :
                               size_mode == F4 && superchip ? F4SC :
                               size_mode == F8 && fe ? FE : size_mode;
    wire vector_ok = selected_mode == TIGERVISION || selected_mode == E7 ? last_vector_ok :
                     selected_mode == FE ? first_vector_ok : size_vector_ok;
    wire has_cart_ram = selected_mode == FA || selected_mode == F8SC ||
                        selected_mode == F6SC || selected_mode == F4SC || selected_mode == E7;
    wire [10:0] final_ram_address = selected_mode == E7 ? 11'h7FF : 11'h0FF;
    wire in_payload = size_mode != DPC || received < DPC_PAYLOAD;
    wire write_rom = state == PAYLOAD && accepted_size && response_byte && in_payload && cart_ready;

    // UART bytes are spaced far apart. Reuse one CRC stage for all eight
    // bits, leaving the complete checksum ready before the file closes.
    always @(posedge clk) begin
        if (state == COUNT_HIGH && response_byte) begin
            rom_crc <= 32'hFFFFFFFF;
            crc_bits <= 0;
        end else if (write_rom && size_mode == FLAT2K) begin
            rom_crc[7:0] <= rom_crc[7:0] ^ rx_data;
            crc_bits <= 8;
        end else if (crc_bits != 0) begin
            rom_crc <= (rom_crc >> 1) ^ (rom_crc[0] ? 32'hEDB88320 : 32'b0);
            crc_bits <= crc_bits - 1'b1;
        end
    end

    assign path_index = tx_index[9:0] - 10'd3;
    assign dir_ready = state == DONE && !start && !full;
    assign dir_rx = rx_data;
    assign dir_receive = state == DONE && response_byte;
    assign uart_error = overflow || framing_error;

    atari_cart_detect detector (
        .clk(clk), .begin_image(state == COUNT_HIGH && response_byte), .byte_valid(write_rom),
        .address(received[14:0]), .data(rx_data), .last_bank(last_bank), .superchip(superchip),
        .e0(e0), .fe(fe), .tigervision(tigervision), .e7(e7)
    );

    aqp_esp_uart uart (
        .clk(clk), .reset(reset), .txfifo_data(state == DONE ? dir_tx : tx_word),
        .txfifo_wr(send_word || (dir_send && dir_ready)),
        .txfifo_full(full), .rxfifo_data(rx_word), .rxfifo_rd(!empty), .rxfifo_empty(empty),
        .rxfifo_overflow(overflow), .rx_framing_error(framing_error),
        .esp_tx(esp_tx), .esp_rx(esp_rx), .esp_rts(esp_rts), .esp_cts(esp_cts)
    );

    // In the ESP protocol the ninth bit requests a new frame. A READ of
    // 32769 bytes distinguishes supported sizes from larger images at EOF.
    always @* begin
        tx_word = 9'h100;
        if (tx_index != 0) begin
            case (state)
                SEND_OPEN: begin
                    if (tx_index == 1)
                        tx_word = 9'h010;
                    else if (tx_index <= 2 || tx_index == open_length + 11'd3)
                        tx_word = 9'h000;
                    else if (use_selected_path)
                        tx_word = {1'b0, path_data};
                    else
                        tx_word = {1'b0, CART_PATH[(PATH_BYTES + 2 - tx_index) * 8 +: 8]};
                end
                SEND_READ: begin
                    case (tx_index)
                        1: tx_word = 9'h012;
                        2: tx_word = {1'b0, file_id};
                        3: tx_word = 9'h001;
                        default: tx_word = 9'h080;
                    endcase
                end
                SEND_CLOSE: tx_word = tx_index == 1 ? 9'h011 : {1'b0, file_id};
                default: tx_word = 9'h000;
            endcase
        end
    end

    assign cart_write_ram = state == CLEAR_RAM;
    assign cart_write = (write_rom || (cart_write_ram && cart_ready)) && !uart_error;
    assign cart_address = cart_write_ram ? {4'b0, clear_address} : received[14:0];
    assign cart_data = cart_write_ram ? 8'b0 : rx_data;
    assign write_slot = cart_loaded && !cart_slot;
    assign cart_done = state == DONE;

    always @(posedge clk) begin
        rx_ready <= !empty;
        if (reset) begin
            state <= BOOT;
            wait_count <= 0;
            tx_index <= 0;
            rx_ready <= 0;
            accepted_size <= 0;
            size_vector_ok <= 0;
            dpc_vector_low_ok <= 0;
            last_vector_ok <= 0;
            first_vector_ok <= 0;
            use_selected_path <= 0;
            cart_loaded <= 0;
            cart_mode <= 0;
            cart_paddle <= 0;
            cart_night_driver <= 0;
            cart_last_bank <= 0;
            cart_slot <= 0;
            cart_commit <= 0;
            cart_result <= 0;
        end else if (state == DONE) begin
            if (start) begin
                state <= SEND_OPEN;
                tx_index <= 0;
                wait_count <= 0;
                accepted_size <= 0;
                size_vector_ok <= 0;
                dpc_vector_low_ok <= 0;
                last_vector_ok <= 0;
                first_vector_ok <= 0;
                use_selected_path <= 1;
                cart_result <= 0;
            end
        end else begin
            wait_count <= (response_byte || send_word || cart_write) ? 26'd0 : wait_count + 1'b1;
            if (state != BOOT && (overflow || framing_error || wait_count == TIMEOUT_CYCLES - 1)) begin
                state <= DONE;
                cart_result <= 3;
            end else begin
                case (state)
                    BOOT: if (wait_count == STARTUP_CYCLES - 1) begin
                        state <= SEND_OPEN;
                        wait_count <= 0;
                    end
                    SEND_OPEN: if (send_word) begin
                        if (tx_index == open_length + 11'd3) begin
                            state <= OPEN_RESULT;
                            tx_index <= 0;
                        end else tx_index <= tx_index + 1'b1;
                    end
                    OPEN_RESULT: if (response_byte) begin
                        file_id <= rx_data;
                        state <= rx_data[7] ? DONE : SEND_READ;
                        if (rx_data[7]) cart_result <= 2;
                    end
                    SEND_READ: if (send_word) begin
                        if (tx_index == 4) begin
                            state <= READ_RESULT;
                            tx_index <= 0;
                        end else tx_index <= tx_index + 1'b1;
                    end
                    READ_RESULT: if (response_byte)
                        state <= rx_data == 0 ? COUNT_LOW : SEND_CLOSE;
                    COUNT_LOW: if (response_byte) begin
                        size_low <= rx_data;
                        state <= COUNT_HIGH;
                    end
                    COUNT_HIGH: if (response_byte) begin
                        size <= count_value;
                        received <= 0;
                        size_mode <= detected_mode[3:0];
                        last_bank <= count_value[14:11] - 1'b1;
                        accepted_size <= detected_mode != AUTO &&
                                         (automatic_mode || required_size_mode == detected_mode ||
                                          (required_mode == TIGERVISION &&
                                           (detected_mode == FLAT4K || detected_mode == F8 ||
                                            detected_mode == F6 || detected_mode == F4)) ||
                                          (required_mode == E7 &&
                                           (detected_mode == F8 || detected_mode == FA || detected_mode == F6)));
                        if (count_value == 0) state <= SEND_CLOSE;
                        else if (count_value <= 32769) state <= PAYLOAD;
                        else begin
                            state <= DONE;
                            cart_result <= 3;
                        end
                    end
                    PAYLOAD: if (response_byte) begin
                        received <= received + 1'b1;
                        if (size_mode == DPC && received == 16'h1FFC)
                            dpc_vector_low_ok <= |rx_data[7:6];
                        if (received[14:0] == vector_high_address)
                            size_vector_ok <= rx_data[4] &&
                                (size_mode != DPC || (|rx_data[3:0]) || dpc_vector_low_ok);
                        if (received[14:0] == 15'h0FFD) first_vector_ok <= rx_data[4];
                        if (received[14:11] == last_bank && received[10:0] == 11'h7FD)
                            last_vector_ok <= rx_data[4];
                        if (accepted_size && in_payload && !cart_ready) begin
                            state <= DONE;
                            cart_result <= 3;
                        end
                        else if (received == size - 1'b1) state <= SEND_CLOSE;
                    end
                    SEND_CLOSE: if (send_word) begin
                        if (tx_index == 2) state <= CLOSE_RESULT;
                        else tx_index <= tx_index + 1'b1;
                    end
                    CLOSE_RESULT: if (response_byte) begin
                        if (accepted_size && vector_ok && rx_data == 0) begin
                            clear_address <= 0;
                            state <= has_cart_ram ? CLEAR_RAM : COMMIT;
                        end else begin
                            cart_result <= 2;
                            state <= DONE;
                        end
                    end
                    CLEAR_RAM: if (cart_ready) begin
                        // The previous game keeps its own slot and RAM until
                        // the new cartridge is complete and ready to commit.
                        clear_address <= clear_address + 1'b1;
                        if (clear_address == final_ram_address) state <= COMMIT;
                    end
                    COMMIT: if (cart_ready) begin
                        cart_loaded <= 1;
                        cart_mode <= selected_mode;
                        cart_paddle <= automatic_mode && (kaboom || night_driver);
                        cart_night_driver <= automatic_mode && night_driver;
                        cart_last_bank <= last_bank;
                        cart_slot <= write_slot;
                        cart_commit <= !cart_commit;
                        cart_result <= 1;
                        state <= DONE;
                    end
                    default: state <= DONE;
                endcase
            end
        end
    end
endmodule

`default_nettype wire
