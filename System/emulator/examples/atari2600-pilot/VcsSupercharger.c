#include "Vcs.h"

#include <string.h>

enum { maxPages = vcsArRamSize / vcsArPageSize, writeDelay = 5 };

bool vcsSuperchargerSize(size_t size) {
    return size >= vcsArBlockSize && size <= vcsMaxCartSize && size % vcsArBlockSize == 0;
}

unsigned vcsSuperchargerBank(uint8_t config, unsigned address) {
    static const uint8_t banks[8][2] = {
        {2, vcsArBiosBank}, {0, vcsArBiosBank}, {2, 0}, {0, 2},
        {2, vcsArBiosBank}, {1, vcsArBiosBank}, {2, 1}, {1, 2},
    };
    return banks[(config >> 2) & 7][(address >> 11) & 1];
}

static uint16_t entry_address(const uint8_t *header) {
    return (uint16_t)(header[0] | (header[1] << 8));
}

static uint8_t sum_bytes(const uint8_t *data, unsigned count) {
    unsigned sum = 0;
    for (unsigned i = 0; i < count; ++i)
        sum += data[i];
    return (uint8_t)sum;
}

static bool valid_block(const uint8_t *block) {
    const uint8_t *header = block + vcsArHeaderOffset;
    const uint16_t entry = entry_address(header);
    if (!(entry & 0x1000) || vcsSuperchargerBank(header[2], entry) == vcsArBiosBank ||
        header[3] > maxPages || sum_bytes(header, 8) != 0x55)
        return false;
    for (unsigned i = 0; i < header[3]; ++i) {
        const unsigned page = header[vcsArPageMapOffset + i];
        if (page >= 32 || (page & 3) == vcsArBiosBank)
            return false;
        const unsigned sum = sum_bytes(block + i * vcsArPageSize, vcsArPageSize) + page +
                             header[vcsArPageChecksumOffset + i];
        if ((uint8_t)sum != 0x55)
            return false;
    }
    return true;
}

bool vcsValidSuperchargerImage(const uint8_t *image, size_t size) {
    if (!vcsSuperchargerSize(size))
        return false;
    for (size_t offset = 0; offset < size; offset += vcsArBlockSize) {
        if (!valid_block(image + offset))
            return false;
    }
    return true;
}

bool vcsSuperchargerLoad(VcsSupercharger *ar, const uint8_t *image, size_t size, bool startup, uint8_t loadId) {
    const unsigned count = vcsSuperchargerSize(size) ? (unsigned)(size / vcsArBlockSize) : 0;
    unsigned selected = count;
    if (count) {
        const unsigned first = startup ? 0 : ar->blockIndex + 1;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned candidate = (first + i) % count;
            if (image[candidate * vcsArBlockSize + vcsArHeaderOffset + 5] == loadId) {
                selected = candidate;
                break;
            }
        }
        // A tape may be supplied as a standalone later part with a nonzero ID.
        if (startup && selected == count)
            selected = 0;
    }
    ar->loadId = loadId;
    if (selected == count || !valid_block(image + selected * vcsArBlockSize)) {
        ar->loadFailed = true;
        return false;
    }

    const uint8_t *block = image + selected * vcsArBlockSize;
    const uint8_t *header = block + vcsArHeaderOffset;
    for (unsigned i = 0; i < header[3]; ++i) {
        const unsigned page = header[vcsArPageMapOffset + i];
        uint8_t *dest = ar->ram + (page & 3) * vcsArBankSize + (page >> 2) * vcsArPageSize;
        memcpy(dest, block + i * vcsArPageSize, vcsArPageSize);
    }
    ar->blockIndex = selected;
    ar->loadId = header[5];
    ar->config = header[2];
    ar->latch = header[2];
    ar->writePending = false;
    ar->entry = entry_address(header);
    return true;
}

void vcsSuperchargerAccess(VcsSupercharger *ar, unsigned address) {
    // The write delay counts address changes including accesses to TIA or RIOT.
    if (address != ar->lastAddress && ar->writePending && ++ar->addressChanges > writeDelay)
        ar->writePending = false;
    ar->lastAddress = (uint16_t)address;
    if (!(address & 0x1000))
        return;

    const bool writeEnabled = (ar->config & 2) != 0;
    if (!(address & 0xf00) && (!writeEnabled || !ar->writePending)) {
        ar->latch = (uint8_t)address;
        ar->writePending = true;
        ar->addressChanges = 0;
    } else if (address == 0x1ff8) {
        ar->config = ar->latch;
        ar->writePending = false;
    } else if (writeEnabled && ar->writePending && ar->addressChanges == writeDelay) {
        const unsigned bank = vcsSuperchargerBank(ar->config, address);
        if (bank != vcsArBiosBank)
            ar->ram[bank * vcsArBankSize + (address & (vcsArBankSize - 1))] = ar->latch;
        ar->writePending = false;
    }
}
