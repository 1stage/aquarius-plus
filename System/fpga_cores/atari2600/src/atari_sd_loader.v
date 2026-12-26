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
    output wire [11:0] cart_address,
    output wire [7:0]  cart_data,
    output reg         cart_loaded = 0,
    output reg         cart_mirror = 0,
    output wire        cart_done
);
    localparam CART_PATH = "/cores/2600sd/CART.BIN";
    localparam PATH_BYTES = 22;
    localparam [3:0] BOOT = 0, SEND_OPEN = 1, OPEN_RESULT = 2,
                     SEND_READ = 3, READ_RESULT = 4, COUNT_LOW = 5,
                     COUNT_HIGH = 6, PAYLOAD = 7, SEND_CLOSE = 8,
                     CLOSE_RESULT = 9, DONE = 10;

    reg [3:0] state = BOOT;
    reg [25:0] wait_count = 0;
    reg [4:0] tx_index = 0;
    reg [7:0] file_id;
    reg [7:0] size_low;
    reg [12:0] size, received;
    reg accepted_size = 0;

    wire full, empty, overflow, framing_error;
    wire [8:0] rx_word;
    reg rx_ready = 0;
    wire response_byte = rx_ready && !rx_word[8];
    wire [7:0] rx_data = rx_word[7:0];
    wire [15:0] count_value = {rx_data, size_low};
    reg [8:0] tx_word;
    wire sending = state == SEND_OPEN || state == SEND_READ || state == SEND_CLOSE;
    wire send_word = sending && !full;

    aqp_esp_uart uart (
        .clk(clk), .reset(reset), .txfifo_data(tx_word), .txfifo_wr(send_word),
        .txfifo_full(full), .rxfifo_data(rx_word), .rxfifo_rd(!empty), .rxfifo_empty(empty),
        .rxfifo_overflow(overflow), .rx_framing_error(framing_error),
        .esp_tx(esp_tx), .esp_rx(esp_rx), .esp_rts(esp_rts), .esp_cts(esp_cts)
    );

    // In the ESP protocol the ninth bit requests a new frame. A READ of
    // 4097 bytes distinguishes 2/4 KiB carts from larger images at EOF.
    always @* begin
        tx_word = 9'h100;
        if (tx_index != 0) begin
            case (state)
                SEND_OPEN: begin
                    if (tx_index == 1)
                        tx_word = 9'h010;
                    else if (tx_index <= 2 || tx_index == PATH_BYTES + 3)
                        tx_word = 9'h000;
                    else
                        tx_word = {1'b0, CART_PATH[(PATH_BYTES + 2 - tx_index) * 8 +: 8]};
                end
                SEND_READ: begin
                    case (tx_index)
                        1: tx_word = 9'h012;
                        2: tx_word = {1'b0, file_id};
                        3: tx_word = 9'h001;
                        default: tx_word = 9'h010;
                    endcase
                end
                SEND_CLOSE: tx_word = tx_index == 1 ? 9'h011 : {1'b0, file_id};
                default: tx_word = 9'h000;
            endcase
        end
    end

    assign cart_write = state == PAYLOAD && accepted_size && response_byte && cart_ready && !overflow && !framing_error;
    assign cart_address = received[11:0];
    assign cart_data = rx_data;
    assign cart_done = state == DONE;

    always @(posedge clk) begin
        rx_ready <= !empty;
        if (reset) begin
            state <= BOOT;
            wait_count <= 0;
            tx_index <= 0;
            rx_ready <= 0;
            accepted_size <= 0;
            cart_loaded <= 0;
            cart_mirror <= 0;
        end else if (state != DONE) begin
            wait_count <= (response_byte || send_word) ? 26'd0 : wait_count + 1'b1;
            if (state != BOOT && (overflow || framing_error || wait_count == TIMEOUT_CYCLES - 1)) begin
                state <= DONE;
            end else begin
                case (state)
                    BOOT: if (wait_count == STARTUP_CYCLES - 1) begin
                        state <= SEND_OPEN;
                        wait_count <= 0;
                    end
                    SEND_OPEN: if (send_word) begin
                        if (tx_index == PATH_BYTES + 3) begin
                            state <= OPEN_RESULT;
                            tx_index <= 0;
                        end else tx_index <= tx_index + 1'b1;
                    end
                    OPEN_RESULT: if (response_byte) begin
                        file_id <= rx_data;
                        state <= rx_data[7] ? DONE : SEND_READ;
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
                        size <= count_value[12:0];
                        received <= 0;
                        accepted_size <= count_value == 2048 || count_value == 4096;
                        cart_mirror <= count_value == 2048;
                        if (count_value == 0) state <= SEND_CLOSE;
                        else if (count_value <= 4097) state <= PAYLOAD;
                        else state <= DONE;
                    end
                    PAYLOAD: if (response_byte) begin
                        received <= received + 1'b1;
                        if (accepted_size && !cart_ready) state <= DONE;
                        else if (received == size - 1'b1) state <= SEND_CLOSE;
                    end
                    SEND_CLOSE: if (send_word) begin
                        if (tx_index == 2) state <= CLOSE_RESULT;
                        else tx_index <= tx_index + 1'b1;
                    end
                    CLOSE_RESULT: if (response_byte) begin
                        cart_loaded <= accepted_size && rx_data == 0;
                        state <= DONE;
                    end
                    default: state <= DONE;
                endcase
            end
        end
    end
endmodule

`default_nettype wire
