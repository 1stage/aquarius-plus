#pragma once

#include <cstdint>

namespace CoreWorker {
constexpr uint32_t protocolVersion = 1;
constexpr int maxWidth = 1920;
constexpr int maxHeight = 1080;
constexpr unsigned maxAudioFrames = 4096;
constexpr unsigned maxSpiBytes = 8192;

enum class Command : uint32_t {
    reset, emulateFrame, videoSize, pixels, spiSelect, spiWrite, spiRead, stop
};

enum class Response : uint32_t { complete, rejected, uartRead, uartWrite };

// The request and response events transfer ownership of this block. The
// worker may request UART service while a host command is in progress.
struct Channel {
    uint32_t version;
    Command command;
    Response response;
    uint32_t count;
    int32_t width;
    int32_t height;
    uint8_t enabled;
    uint8_t uartControl;
    uint8_t uartValue;
    uint8_t spi[maxSpiBytes];
    int16_t audio[maxAudioFrames * 2];
    uint32_t video[maxWidth * maxHeight];
};

inline bool validVideoSize(int width, int height) {
    return width > 0 && width <= maxWidth && height > 0 && height <= maxHeight;
}
}
