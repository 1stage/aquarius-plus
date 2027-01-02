#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    vcsArBankSize = 2048, vcsArBiosBank = 3, vcsArRamSize = vcsArBiosBank * vcsArBankSize,
    vcsArHeaderOffset = 8192, vcsArBlockSize = 8448,
    vcsArPageSize = 256, vcsArPageMapOffset = 16, vcsArPageChecksumOffset = 64,
    vcsArLoadEntry = 0xf800, vcsArResetEntry = 0xf80a,
};

typedef struct {
    uint8_t ram[vcsArRamSize];
    uint8_t config;
    uint8_t latch;
    uint8_t addressChanges;
    uint8_t loadId;
    uint8_t jumpBytes;
    uint16_t lastAddress;
    uint16_t entry;
    unsigned blockIndex;
    bool writePending;
    bool loadFailed;
} VcsSupercharger;

bool vcsSuperchargerSize(size_t size);
bool vcsValidSuperchargerImage(const uint8_t *image, size_t size);
bool vcsSuperchargerLoad(VcsSupercharger *ar, const uint8_t *image, size_t size, bool startup, uint8_t loadId);
void vcsSuperchargerAccess(VcsSupercharger *ar, unsigned address);
unsigned vcsSuperchargerBank(uint8_t config, unsigned address);

#ifdef __cplusplus
}
#endif
