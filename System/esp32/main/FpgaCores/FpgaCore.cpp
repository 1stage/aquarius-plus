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
    return currentCore;
}

void FpgaCore::unload() {
    currentCore = nullptr;
    memset(&coreInfo, 0, sizeof(coreInfo));

    Keyboard::instance()->reset();
}

std::shared_ptr<FpgaCore> FpgaCore::load(const void *data, size_t length) {
    unload();

    if (!FPGA::instance()->loadBitstream(data, length))
        return nullptr;

    FPGA::instance()->getCoreInfo(&coreInfo);
    switch ((FpgaCoreType)coreInfo.coreType) {
        case FpgaCoreType::AquariusPlus: currentCore = newCoreAquariusPlus(); break;
        case FpgaCoreType::Aquarius32: currentCore = newCoreAquarius32(); break;
        default: break;
    }

    if (!currentCore) {
        ESP_LOGE(TAG, "Error creating core handler");
        return nullptr;
    }

    getDisplayOverlay()->reinit();
    return currentCore;
}

std::shared_ptr<FpgaCore> FpgaCore::loadCore(const char *path) {
    auto vc = VFSContext::getDefault();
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

    auto newCore = FpgaCore::load(buf.get(), st.st_size);
    if (!newCore) {
        printf("Failed! Loading default bitstream\n");

        // Restore Aq+ firmware
        const auto fallback = FpgaCore::loadAqPlus();
        getDisplayOverlay()->reportCoreLoadError(
            path, "The FPGA core did not initialize.",
            fallback ? "Returned to built-in Aquarius+." : "Built-in Aquarius+ could not start.");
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
