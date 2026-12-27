#pragma once

#include "Menu.h"
#include <nvs_flash.h>
#include "Keyboard.h"

class GitHubUpdateMenu : public Menu {
public:
    GitHubUpdateMenu() : Menu("Select firmware version", 38) {
    }

    void onEnter() override;

private:
    void doUpdate(const char *tag);
};
