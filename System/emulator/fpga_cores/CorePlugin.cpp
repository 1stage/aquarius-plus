#include "EmuState.h"
#include "CorePlugin.h"
#include "UartProtocol.h"

#include <SDL.h>
#include <filesystem>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
const AqplusCoreHost host = {
    [](int control) { return control ? UartProtocol::instance()->readCtrl() : UartProtocol::instance()->readData(); },
    [](int control, uint8_t value) {
        if (control)
            UartProtocol::instance()->writeCtrl(value);
        else
            UartProtocol::instance()->writeData(value);
    },
};

struct UnloadModule {
    void operator()(void *module) const { SDL_UnloadObject(module); }
};

using Module = std::unique_ptr<void, UnloadModule>;

Module openPluginModule(const std::filesystem::path &path) {
    const auto filename = path.u8string();
#ifdef _WIN32
    DWORD previousMode;
    const bool restoreMode = SetThreadErrorMode(GetThreadErrorMode() | SEM_FAILCRITICALERRORS, &previousMode);
#endif
    Module module(SDL_LoadObject(filename.c_str()));
#ifdef _WIN32
    if (restoreMode)
        SetThreadErrorMode(previousMode, nullptr);
#endif
    return module;
}

class PluginEmuState : public EmuState {
public:
    PluginEmuState(Module module, const AqplusCorePlugin *api)
        : module(std::move(module)), api(api), core(api->create(&host)) {}

    ~PluginEmuState() override {
        if (core)
            api->destroy(core);
    }

    bool ready() const { return core != nullptr; }
    void reset(bool cold) override { api->reset(core, cold); }
    void emulateFrame(int16_t *audio, unsigned frames) override { api->emulate_frame(core, audio, frames); }
    void getVideoSize(int &width, int &height) override { api->get_video_size(core, &width, &height); }
    void getPixels(void *pixels, int pitch) override { api->get_pixels(core, pixels, pitch); }
    void spiSel(bool selected) override { api->spi_select(core, selected); }
    void spiTx(const void *data, size_t size) override { api->spi_write(core, data, size); }
    void spiRx(void *data, size_t size) override { api->spi_read(core, data, size); }
    void dbgMenu() override {}
    void dbgWindows() override {}

private:
    Module module;
    const AqplusCorePlugin *api;
    void *core;
};
}

std::shared_ptr<EmuState> loadCorePlugin(const std::string &name) {
    const char *pluginDirectory = SDL_getenv("AQPLUS_EMU_PLUGIN_DIR");
    if (!pluginDirectory || !*pluginDirectory)
        return nullptr;

    // Resolve plugins only within the explicitly configured desktop directory.
    const std::filesystem::path coreName(name);
    if (coreName.filename() != coreName || coreName.extension() != ".core")
        return nullptr;

    auto directory = std::filesystem::u8path(pluginDirectory);
    if (!directory.is_absolute()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "AQPLUS_EMU_PLUGIN_DIR must be absolute");
        return nullptr;
    }

    auto path = directory / coreName.stem();
#if defined(_WIN32)
    path += ".dll";
#elif defined(__APPLE__)
    path += ".dylib";
#else
    path += ".so";
#endif

    auto module = openPluginModule(path);
    if (!module) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot load core plugin for %s: %s", name.c_str(), SDL_GetError());
        return nullptr;
    }

    auto entry = reinterpret_cast<AqplusGetCorePlugin>(SDL_LoadFunction(module.get(), AQPLUS_CORE_PLUGIN_ENTRY));
    const auto *api = entry ? entry(AQPLUS_CORE_PLUGIN_ABI) : nullptr;
    if (!api || api->abi_version != AQPLUS_CORE_PLUGIN_ABI || !api->create || !api->destroy ||
        !api->reset || !api->emulate_frame || !api->get_video_size || !api->get_pixels ||
        !api->spi_select || !api->spi_write || !api->spi_read) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Incompatible core plugin for %s", name.c_str());
        return nullptr;
    }

    auto state = std::make_shared<PluginEmuState>(std::move(module), api);
    if (!state->ready()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Core plugin initialization failed for %s", name.c_str());
        return nullptr;
    }
    SDL_Log("Loaded core plugin for %s", name.c_str());
    return state;
}
