#include "Common.h"
#if _WIN32
#include <Windows.h>
#include <shlobj.h>
#else
#undef main
#endif
#include "UI.h"
#include "Config.h"
#include <cstdlib>
#include <filesystem>

#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
#include "EmuState.h"
#include "VFS.h"

std::shared_ptr<EmuState> loadCorePlugin(const std::string &name, const std::string &requestedPath);
#endif

int main(int argc, char *argv[]) {

    // Get app data path
    std::string appDataPath;
    const char *profilePath = std::getenv("AQPLUS_EMU_PROFILE");
    if (profilePath && *profilePath) {
        std::error_code error;
        std::filesystem::create_directories(profilePath, error);
        if (error) {
            fprintf(stderr, "Cannot create emulator profile directory: %s\n", profilePath);
            return 1;
        }
        appDataPath = profilePath;
    } else {
#ifndef _WIN32
    {
        std::string homeDir = getpwuid(getuid())->pw_dir;
        appDataPath         = homeDir + "/.config";
        mkdir(appDataPath.c_str(), 0755);
#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
        appDataPath += "/AquariusPlusEmu-MacBeta";
#else
        appDataPath += "/AquariusPlusEmu";
#endif
        mkdir(appDataPath.c_str(), 0755);
    }
#else
    {
        PWSTR path = NULL;
        char  path2[MAX_PATH];
        SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, NULL, &path);
        WideCharToMultiByte(CP_UTF8, 0, path, -1, path2, sizeof(path2), NULL, NULL);
        CoTaskMemFree(path);

        appDataPath = path2;
#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
        appDataPath += "/AquariusPlusEmu-MacBeta";
#else
        appDataPath += "/AquariusPlusEmu";
#endif
        mkdir(appDataPath.c_str());
    }
#endif
    }

    auto config = Config::instance();
    config->init(appDataPath);

#ifdef __APPLE__
    if (config->sdCardPath.empty()) {
        std::unique_ptr<char, decltype(&SDL_free)> appDirectory(SDL_GetBasePath(), SDL_free);
        if (appDirectory) {
            const auto bundledSd = std::filesystem::u8path(appDirectory.get()) / "sdcard";
            std::error_code error;
            if (std::filesystem::is_directory(bundledSd, error))
                config->sdCardPath = bundledSd.u8string();
        }
    }
#endif

    std::string typeInStr;
    const char *options = "hu:t:";
#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
    options = "hu:t:v:";
    std::string verifyCore;
#endif

    int  opt;
    bool paramsOk = true;
    bool showHelp = false;
    while ((opt = getopt(argc, argv, options)) != -1) {
        if (opt == '?' || opt == ':') {
            paramsOk = false;
            break;
        }
        switch (opt) {
            case 'h': showHelp = true; break;
            case 'u': {
#if _WIN32
                char pathbuf[1024];
                auto path = _fullpath(pathbuf, optarg, sizeof(pathbuf));
                if (path) {
                    config->sdCardPath = path;
                }
#else
                auto path = realpath(optarg, nullptr);
                if (path) {
                    config->sdCardPath = path;
                    free(path);
                }
#endif
                break;
            }
#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
            case 'v': verifyCore = optarg; break;
#endif
            case 't': {
                const char *p = optarg;
                while (*p) {
                    if (p[0] == '\\' && p[1] == 'n') {
                        typeInStr.push_back('\n');
                        p += 2;
                    } else {
                        typeInStr.push_back(p[0]);
                        p++;
                    }
                }
                break;
            }
            default: paramsOk = false; break;
        }
    }

    if (optind != argc || showHelp) {
        paramsOk = false;
    }

    if (!paramsOk) {
        fprintf(stderr, "Usage: %s <options>\n\n", argv[0]);
        fprintf(stderr, "Options:\n");
        fprintf(stderr, "-h          This help screen\n");
        fprintf(stderr, "-u <path>   SD card base path (default: %s)\n", config->sdCardPath.c_str());
        fprintf(stderr, "-t <string> Type in string.\n");
        fprintf(stderr, "\n");
#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
        fprintf(stderr, "-v <path>   Verify and start a signed core on the mounted SD card.\n");
#endif
        exit(1);
    }

#if defined(__APPLE__) && defined(AQPLUS_MARK_TEST_BUILD)
    if (!verifyCore.empty()) {
        setSDCardPath(config->sdCardPath);
        const auto name = std::filesystem::u8path(verifyCore).filename().u8string();
        auto core = loadCorePlugin(name, verifyCore);
        if (!core)
            return 1;
        core->reset(true);
        core->emulateFrame(nullptr, 0);
        int width = 0, height = 0;
        core->getVideoSize(width, height);
        if (width <= 0 || height <= 0 || width > 4096 || height > 4096)
            return 1;
        std::vector<uint32_t> pixels(static_cast<size_t>(width) * height);
        core->getPixels(pixels.data(), width * sizeof(uint32_t));
        uint32_t checksum = 0;
        for (const auto pixel : pixels)
            checksum = checksum * 31 + pixel;
        printf("Core frame checksum: %08x\n", static_cast<unsigned>(checksum));
        return 0;
    }
#endif

    UI::instance()->start(typeInStr);
    config->save();

#ifdef __APPLE__
    _exit(0);   // skip static destructors
#endif
    return 0;
}
