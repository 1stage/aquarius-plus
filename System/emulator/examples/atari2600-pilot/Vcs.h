#pragma once

#include "chips/m6502.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { vcsWidth = 160, vcsHeight = 192, vcsCartSize = 4096 };
enum { vcsUp = 1, vcsDown = 2, vcsLeft = 4, vcsRight = 8, vcsFire = 16 };

typedef struct {
    m6502_t cpu;
    uint64_t pins;
    const uint8_t *cart;
    uint8_t ram[128];
    uint8_t tia[64];
    unsigned joystick;
    unsigned horizontalClock;
    unsigned scanlines;
    unsigned lastSyncLine;
    unsigned linesBetweenSync;
    unsigned drawingLine;
    unsigned renderedLines;
    unsigned frames;
    unsigned pictureIndex;
    bool hasSync;
    bool waitForScanline;
    bool drawing;
    uint8_t pictures[2][vcsWidth * vcsHeight];
} Vcs;

void vcsReset(Vcs *vcs, const uint8_t *cart4k);
bool vcsFrame(Vcs *vcs, unsigned joystick);
const uint8_t *vcsPicture(const Vcs *vcs);

#ifdef __cplusplus
}
#endif
