#pragma once

#include "CorePlugin.h"

#include <algorithm>
#include <string>
#include <vector>

class SdReader {
public:
    enum class Result { pending, complete, failed };

    explicit SdReader(const AqplusCoreHost &host) : host(host) {}

    Result readFile(const char *name, size_t limit) {
        if (file < 0) {
            begin(openFileCommand);
            send(0); // Read only.
            path(name);
            if (!readHandle(file))
                return Result::failed;
        }

        // Ask for one extra byte to distinguish an exact fit from an oversized file.
        const auto count = std::min(size_t{2048}, limit - data.size() + 1);
        begin(readFileCommand);
        send(static_cast<uint8_t>(file));
        send(static_cast<uint8_t>(count));
        send(static_cast<uint8_t>(count >> 8));
        if (!ready() || receive() != 0)
            return finishFile(Result::failed);
        const unsigned low = receive();
        const unsigned actual = low | (unsigned{receive()} << 8);
        if (actual > count || actual > limit - data.size())
            return finishFile(Result::failed);
        for (unsigned i = 0; i < actual; ++i)
            data.push_back(receive());
        return actual < count ? finishFile(Result::complete) : Result::pending;
    }

    void clearFile() {
        finishFile(Result::complete);
        data.clear();
    }

    bool openDirectory() {
        begin(openDirectoryCommand);
        path(".");
        return readHandle(directory);
    }

    Result nextFile(std::string &name) {
        constexpr uint8_t endOfDirectory = 0xfc; // ESP VFS ERR_EOF.
        begin(readDirectoryCommand);
        send(static_cast<uint8_t>(directory));
        if (!ready())
            return Result::failed;
        const auto status = receive();
        if (status != 0)
            return status == endOfDirectory ? Result::complete : Result::failed;

        for (int i = 0; i < 4; ++i)
            receive(); // Date and time.
        const auto attributes = receive();
        for (int i = 0; i < 4; ++i)
            receive(); // File size.
        for (size_t i = 0; i <= 255 && ready(); ++i) {
            const auto ch = receive();
            if (ch == 0) {
                if ((attributes & 1) || name.find_first_of("/\\:") != std::string::npos)
                    name.clear();
                return Result::pending;
            }
            name.push_back(static_cast<char>(ch));
        }
        return Result::failed;
    }

    void closeDirectory() { close(closeDirectoryCommand, directory); }

    std::vector<uint8_t> data;

private:
    // Aquarius+ ESP UART filesystem commands exposed by the plugin host.
    static constexpr uint8_t openFileCommand = 0x10;
    static constexpr uint8_t closeFileCommand = 0x11;
    static constexpr uint8_t readFileCommand = 0x12;
    static constexpr uint8_t openDirectoryCommand = 0x16;
    static constexpr uint8_t closeDirectoryCommand = 0x17;
    static constexpr uint8_t readDirectoryCommand = 0x18;

    AqplusCoreHost host;
    int file = -1;
    int directory = -1;

    void begin(uint8_t opcode) {
        host.uart_write(1, 0x80);
        send(opcode);
    }

    void send(uint8_t byte) { host.uart_write(0, byte); }
    uint8_t receive() { return host.uart_read(0); }
    bool ready() { return (host.uart_read(1) & 1) != 0; }

    void path(const char *name) {
        do {
            send(static_cast<uint8_t>(*name));
        } while (*name++);
    }

    bool readHandle(int &handle) {
        if (!ready())
            return false;
        const auto result = receive();
        if (result >= 128)
            return false;
        handle = result;
        return true;
    }

    bool close(uint8_t opcode, int &handle) {
        if (handle < 0)
            return true;
        begin(opcode);
        send(static_cast<uint8_t>(handle));
        handle = -1;
        return ready() && receive() == 0;
    }

    Result finishFile(Result result) {
        return close(closeFileCommand, file) ? result : Result::failed;
    }
};
