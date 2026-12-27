#include "EmuState.h"
#include "CorePlugin.h"
#include "UartProtocol.h"
#include "VFS.h"
#include "cJSON.h"

#include <SDL.h>
#include <algorithm>
#include <filesystem>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
#include "worker/PackageApproval.h"
std::shared_ptr<EmuState> startCoreWorker(const std::filesystem::path &dll, const std::string &startingDirectory);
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
namespace fs = std::filesystem;

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
bool isWithin(const fs::path &directory, const fs::path &file) {
    const auto ends = std::mismatch(directory.begin(), directory.end(), file.begin(), file.end());
    return ends.first == directory.end() && ends.second != file.end();
}

struct PackagePlugin {
    fs::path dll;
    CoreWorker::ApprovedFile approvedFile;
    std::string startingDirectory;
};

PackagePlugin resolvePackagePlugin(const char *devRoot, const std::string &name, const std::string &requestedPath) {
    std::string sdPath;
    const auto hostPath = VFSContext::getDefault()->resolveSDCardHostPath(requestedPath, &sdPath);
    if (hostPath.empty())
        return {};

    std::error_code error;
    const auto package = fs::canonical(fs::u8path(hostPath).parent_path(), error);
    if (error)
        return {};
    if (devRoot) {
        const auto configuredRoot = fs::u8path(devRoot);
        if (!configuredRoot.is_absolute())
            return {};
        const auto allowedRoot = fs::canonical(configuredRoot, error);
        if (error || (package != allowedRoot && !isWithin(allowedRoot, package)))
            return {};
    }

    const auto emulatorDirectory = fs::canonical(package / "emulator", error);
    if (error || !isWithin(package, emulatorDirectory))
        return {};

    const auto manifestPath = fs::canonical(emulatorDirectory / "plugin.json", error);
    if (error || !isWithin(emulatorDirectory, manifestPath) || !fs::is_regular_file(manifestPath, error))
        return {};

    constexpr size_t maxManifestBytes = 16 * 1024;
    std::array<char, maxManifestBytes + 1> data{};
    std::ifstream input(manifestPath, std::ios::binary);
    input.read(data.data(), data.size());
    const auto bytes = input.gcount();
    if (!input.eof() || input.bad() || bytes <= 0 || bytes > static_cast<std::streamsize>(maxManifestBytes) ||
        std::find(data.data(), data.data() + bytes, '\0') != data.data() + bytes)
        return {};

    if (!devRoot) {
        const auto signature = fs::canonical(emulatorDirectory / "plugin.sig", error);
        if (error || !isWithin(emulatorDirectory, signature) || !fs::is_regular_file(signature, error) ||
            !CoreWorker::verifyManifest({data.data(), static_cast<size_t>(bytes)}, signature))
            return {};
    }

    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> manifest(
        cJSON_ParseWithLengthOpts(data.data(), static_cast<size_t>(bytes) + 1, nullptr, true),
        cJSON_Delete);
    const auto schema = cJSON_GetObjectItemCaseSensitive(manifest.get(), "schemaVersion");
    const auto core = cJSON_GetObjectItemCaseSensitive(manifest.get(), "core");
    const auto abi = cJSON_GetObjectItemCaseSensitive(manifest.get(), "pluginAbi");
    const auto plugins = cJSON_GetObjectItemCaseSensitive(manifest.get(), "plugins");
    const auto hostPlugin = cJSON_GetObjectItemCaseSensitive(plugins, "windows-x64");
    const auto path = cJSON_GetObjectItemCaseSensitive(hostPlugin, "path");
    const auto workingDirectory = cJSON_GetObjectItemCaseSensitive(hostPlugin, "sdWorkingDirectory");
    if (!cJSON_IsNumber(schema) || schema->valuedouble != 1 || !cJSON_IsString(core) || name != core->valuestring ||
        !cJSON_IsNumber(abi) || abi->valuedouble != AQPLUS_CORE_PLUGIN_ABI || !cJSON_IsString(path) ||
        strchr(path->valuestring, ':'))
        return {};

    std::string startingDirectory;
    if (workingDirectory) {
        if (!cJSON_IsString(workingDirectory) || strcmp(workingDirectory->valuestring, "package") != 0)
            return {};
        const auto separator = sdPath.rfind('/');
        if (separator != std::string::npos)
            startingDirectory = sdPath.substr(0, separator);
    }

    const auto relative = fs::u8path(path->valuestring);
    if (relative.has_root_path() || relative.extension() != ".dll")
        return {};
    for (const auto &component : relative) {
        if (component == ".." || component == ".")
            return {};
    }

    const auto dll = fs::canonical(emulatorDirectory / relative, error);
    if (error || !isWithin(emulatorDirectory, dll) || !fs::is_regular_file(dll, error))
        return {};

    if (devRoot)
        return {dll, {}, std::move(startingDirectory)};

    const auto coreHash = cJSON_GetObjectItemCaseSensitive(manifest.get(), "coreSha256");
    const auto launcher = cJSON_GetObjectItemCaseSensitive(manifest.get(), "launcher");
    const auto launcherHash = cJSON_GetObjectItemCaseSensitive(manifest.get(), "launcherSha256");
    const auto dllHash = cJSON_GetObjectItemCaseSensitive(hostPlugin, "sha256");
    if (!cJSON_IsString(coreHash) || !cJSON_IsString(launcher) || !cJSON_IsString(launcherHash) || !cJSON_IsString(dllHash) ||
        strchr(launcher->valuestring, ':'))
        return {};

    const auto launcherName = fs::u8path(launcher->valuestring);
    if (launcherName.filename() != launcherName || launcherName.extension() != ".aqx")
        return {};

    const auto launcherPath = fs::canonical(package / launcherName, error);
    if (error || !isWithin(package, launcherPath) || !fs::is_regular_file(launcherPath, error))
        return {};

    const auto actualCore = fs::canonical(fs::u8path(hostPath), error);
    if (error || !isWithin(package, actualCore) || !fs::is_regular_file(actualCore, error) ||
        !CoreWorker::verifyFile(actualCore, coreHash->valuestring) ||
        !CoreWorker::verifyFile(launcherPath, launcherHash->valuestring))
        return {};

    const auto verifiedDll = CoreWorker::verifyFile(dll, dllHash->valuestring);
    return verifiedDll ? PackagePlugin{dll, verifiedDll, std::move(startingDirectory)} : PackagePlugin{};
}
#endif

fs::path resolveLegacyPlugin(const std::string &name) {
    const char *pluginDirectory = SDL_getenv("AQPLUS_EMU_PLUGIN_DIR");
    if (!pluginDirectory || !*pluginDirectory)
        return {};

    const fs::path coreName(name);
    if (coreName.filename() != coreName || coreName.extension() != ".core")
        return {};

    const auto directory = fs::u8path(pluginDirectory);
    if (!directory.is_absolute()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "AQPLUS_EMU_PLUGIN_DIR must be absolute");
        return {};
    }

    auto path = directory / coreName.stem();
#if defined(_WIN32)
    path += ".dll";
#elif defined(__APPLE__)
    path += ".dylib";
#else
    path += ".so";
#endif
    return path;
}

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

std::shared_ptr<EmuState> loadCorePlugin(const std::string &name, const std::string &requestedPath) {
#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
    const char *packageRoot = SDL_getenv("AQPLUS_EMU_PACKAGE_ROOT");
    const char *legacyRoot = SDL_getenv("AQPLUS_EMU_PLUGIN_DIR");
    if ((packageRoot && *packageRoot) || !legacyRoot || !*legacyRoot) {
        // Explicit developer roots permit unsigned test packages. Normal launches require approval.
        const auto package = resolvePackagePlugin(packageRoot && *packageRoot ? packageRoot : nullptr, name, requestedPath);
        if (package.dll.empty()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No eligible core package found for %s", name.c_str());
            return nullptr;
        }
        auto state = startCoreWorker(package.dll, package.startingDirectory);
        if (!state)
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot start the core worker for %s", name.c_str());
        return state;
    }
#endif
    const auto path = resolveLegacyPlugin(name);
    if (path.empty())
        return nullptr;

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
