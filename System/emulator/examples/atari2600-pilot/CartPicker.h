#pragma once

#include "CorePlugin.h"
#include "Vcs.h"

#include <array>
#include <string>
#include <vector>

void drawAtariControls(void *buffer, int pitch, uint8_t switches, const Vcs &vcs, bool builtIn);

class CartPicker {
public:
    enum class Result { pending, demo, cartridge };

    explicit CartPicker(const AqplusCoreHost &host) : host(host) {}
    void show();
    void dismiss();
    void move(int steps);
    void choose();
    Result update();
    void pixels(void *buffer, int pitch, uint8_t switches) const;

    bool visible = true;
    std::string status;
    std::array<uint8_t, vcsMaxCartSize + 1> data{};
    VcsMapper mapper = vcsUnsupported;
    size_t romSize() const { return received; }

private:
    struct Entry {
        std::string name;
        bool directory;
    };

    int command(uint8_t code, int arg = -1, const std::string *path = nullptr);
    int receive() const;
    std::string folderPath() const;
    void restartScan();
    void scan();
    Result readCart();

    const AqplusCoreHost host;
    std::vector<std::string> folders;
    std::vector<Entry> entries;
    size_t selected = 0;
    unsigned visited = 0;
    size_t received = 0;
    int directory = -1;
    int file = -1;
    bool scanning = true;
    bool choseDemo = false;
};
