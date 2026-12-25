#pragma once

#include "CorePlugin.h"
#include <algorithm>
#include <string>
#include <vector>

class Model3SdReader {
public:
    enum class Result { pending, complete, failed };

    explicit Model3SdReader(const AqplusCoreHost &uart) : uart(uart) {}

    Result step(const char *name, size_t limit) {
        if (file < 0) {
            start(0x10); // OPEN, read only.
            write(0);
            writePath(name);
            if (!receiveHandle(file))
                return Result::failed;
        }

        // Read at most 2 KiB per frame and probe for one byte beyond the limit.
        const auto count = std::min<size_t>(2048, limit + 1 - bytes.size());
        start(0x12); // READ.
        write(static_cast<uint8_t>(file));
        write(static_cast<uint8_t>(count));
        write(static_cast<uint8_t>(count >> 8));
        if (!available() || read() != 0)
            return finish(Result::failed);
        const unsigned low = read();
        const unsigned actual = low | (unsigned{read()} << 8);
        if (actual > count || actual > limit - bytes.size())
            return finish(Result::failed);
        for (unsigned i = 0; i < actual; ++i)
            bytes.push_back(read());
        if (actual == count)
            return Result::pending;
        return finish(Result::complete);
    }

    void clearFile() {
        finish(Result::complete);
        bytes.clear();
    }

    bool openDirectory() {
        start(0x16); // OPENDIR.
        writePath(".");
        return receiveHandle(directory);
    }

    Result nextFile(std::string &name) {
        start(0x18); // READDIR.
        write(static_cast<uint8_t>(directory));
        if (!available())
            return Result::failed;
        const auto status = read();
        if (status != 0)
            return status == 0xfc ? Result::complete : Result::failed;
        for (int i = 0; i < 4; ++i)
            read(); // FAT date and time.
        const auto attributes = read();
        for (int i = 0; i < 4; ++i)
            read(); // File length.
        for (size_t i = 0; i <= 255 && available(); ++i) {
            const auto ch = read();
            if (ch == 0) {
                if ((attributes & 1) || name.find_first_of("/\\:") != std::string::npos)
                    name.clear();
                return Result::pending;
            }
            name.push_back(static_cast<char>(ch));
        }
        return Result::failed;
    }

    void closeDirectory() { close(0x17, directory); }

    std::vector<uint8_t> bytes;

private:
    AqplusCoreHost uart;
    int file = -1;
    int directory = -1;

    void start(uint8_t command) {
        uart.uart_write(1, 0x80);
        write(command);
    }

    void write(uint8_t value) { uart.uart_write(0, value); }
    uint8_t read() { return uart.uart_read(0); }
    bool available() { return (uart.uart_read(1) & 1) != 0; }

    void writePath(const char *name) {
        do {
            write(static_cast<uint8_t>(*name));
        } while (*name++);
    }

    bool receiveHandle(int &handle) {
        if (!available())
            return false;
        const auto value = read();
        if (value >= 128)
            return false;
        handle = value;
        return true;
    }

    bool close(uint8_t opcode, int &handle) {
        if (handle < 0)
            return true;
        start(opcode);
        write(static_cast<uint8_t>(handle));
        handle = -1;
        return available() && read() == 0;
    }

    Result finish(Result result) { return close(0x11, file) ? result : Result::failed; }
};
