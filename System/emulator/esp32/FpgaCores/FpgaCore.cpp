#include "FpgaCore.h"
#include "FPGA.h"
#include "xz.h"
#include "DisplayOverlay/DisplayOverlay.h"
#include "Keyboard.h"
#include "VFS.h"
#include <limits>

static const char *TAG = "FpgaCore";

static std::shared_ptr<FpgaCore> currentCore;
CoreInfo                         FpgaCore::coreInfo;

const CoreInfo *FpgaCore::getCoreInfo() {
    return &coreInfo;
}

std::shared_ptr<FpgaCore> FpgaCore::get() {
    return std::atomic_load(&currentCore);
}

void FpgaCore::unload() {
    std::atomic_store(&currentCore, std::shared_ptr<FpgaCore>{});
    memset(&coreInfo, 0, sizeof(coreInfo));

    Keyboard::instance()->reset();
}

std::shared_ptr<FpgaCore> FpgaCore::load(const void *data, size_t length) {
    unload();

    if (!FPGA::instance()->loadBitstream(data, length))
        return nullptr;

    FPGA::instance()->getCoreInfo(&coreInfo);
    std::shared_ptr<FpgaCore> newCore;
    switch ((FpgaCoreType)coreInfo.coreType) {
        case FpgaCoreType::AquariusPlus: newCore = newCoreAquariusPlus(); break;
        case FpgaCoreType::Aquarius32: newCore = newCoreAquarius32(); break;
        default: break;
    }

    if (!newCore) {
        ESP_LOGE(TAG, "Error creating core handler");
        return nullptr;
    }

    std::atomic_store(&currentCore, newCore);
    getDisplayOverlay()->reinit();
    return newCore;
}

std::shared_ptr<FpgaCore> FpgaCore::loadCore(const char *path) {
    auto vc = VFSContext::getDefault();
#ifdef EMULATOR
    if (strcmp(path, "esp:aqplus.core") == 0) {
        auto core = loadAqPlus();
        vc->closeAll();
        return core;
    }
#endif
    struct stat st;
    int         result = vc->stat(path, &st);
    if (result < 0 || (st.st_mode & S_IFREG) == 0) {
        getDisplayOverlay()->reportCoreLoadError(path, "Cannot open the core file.", "The active core was not changed.");
        return nullptr;
    }

    if (st.st_size <= 0 || st.st_size > (std::numeric_limits<int>::max)()) {
        getDisplayOverlay()->reportCoreLoadError(path, "The core file is empty or too large.", "The active core was not changed.");
        return nullptr;
    }

    std::unique_ptr<void, decltype(&free)> buf(malloc(st.st_size), free);
    if (!buf) {
        getDisplayOverlay()->reportCoreLoadError(path, "Not enough memory to read the core.", "The active core was not changed.");
        return nullptr;
    }

    int fd = vc->open(FO_RDONLY, path);
    if (fd < 0) {
        getDisplayOverlay()->reportCoreLoadError(path, "Cannot read the core file.", "The active core was not changed.");
        return nullptr;
    }
    const int bytesRead = vc->read(fd, st.st_size, buf.get());
    vc->close(fd);
    if (bytesRead != st.st_size) {
        getDisplayOverlay()->reportCoreLoadError(path, "The core file could not be read in full.", "The active core was not changed.");
        return nullptr;
    }

    printf("Loading bitstream: %s (%u bytes)\n", path, (unsigned)st.st_size);

#ifdef EMULATOR
    auto newCore = FpgaCore::load(path, st.st_size);
#else
    auto newCore = FpgaCore::load(buf.get(), st.st_size);
#endif
    if (!newCore) {
        printf("Failed! Loading default bitstream\n");

        // Restore Aq+ firmware
#ifdef EMULATOR
        const auto fallback = FpgaCore::loadAqPlus();
        getDisplayOverlay()->reportCoreLoadError(
            path, "The plugin may be missing, damaged, or incompatible.",
            fallback ? "Returned to built-in Aquarius+." : "Built-in Aquarius+ could not start.");
#else
        newCore = FpgaCore::loadAqPlus();
#endif
    }
    vc->closeAll();

    return newCore;
}

std::shared_ptr<FpgaCore> FpgaCore::loadAqPlus() {
    const void *data   = "aqplus.core";
    size_t      length = 0;

#ifndef EMULATOR
#ifdef CONFIG_MACHINE_TYPE_AQPLUS
    auto [result, fpgaImage] = VFSContext::getDefault()->readFile("esp:aqplus.core");
    if (result == 0) {
        data   = fpgaImage.data();
        length = fpgaImage.size();
    } else {
        ESP_LOGE(TAG, "readFile returned: %d", result);
    }
#else
    extern const uint8_t fpgaImageStart[] asm("_binary_morphbook_aqplus_impl1_bit_start");
    extern const uint8_t fpgaImageEnd[] asm("_binary_morphbook_aqplus_impl1_bit_end");
    data   = fpgaImageStart;
    length = fpgaImageEnd - fpgaImageStart;
#endif
#endif

    return load(data, length);
}
