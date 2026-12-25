#pragma once

#include "chips/m6502.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { vcsWidth = 160, vcsHeight = 192, vcsCartSize = 4096 };
enum { vcsUp = 1, vcsDown = 2, vcsLeft = 4, vcsRight = 8, vcsFire = 16, vcsSelect = 32, vcsConsoleReset = 64 };

typedef struct {
    m6502_t cpu;
    uint64_t pins;
    const uint8_t *cart;
    uint8_t ram[128];
    uint8_t riotPort[4];
    uint8_t tia[64];
    uint8_t collisions[8];
    uint8_t delayedGraphics[3];
    uint8_t playfieldWrite[3];
    uint8_t playfieldDelay[3];
    int position[5];
    unsigned joystick;
    unsigned horizontalClock;
    unsigned scanlines;
    unsigned lastSyncLine;
    unsigned linesBetweenSync;
    unsigned visibleLines;
    unsigned renderedLines;
    unsigned frames;
    unsigned pictureIndex;
    unsigned timerDivider;
    unsigned timerCycles;
    uint8_t timer;
    bool timerRunningFast;
    bool timerUnderflow;
    bool hasSync;
    bool waitForScanline;
    bool playfieldReflect;
    bool playfieldOn;
    bool hmoveBlank;
    bool fireLatched;
    uint8_t pictures[2][vcsWidth * vcsHeight];
} Vcs;

void vcsReset(Vcs *vcs, const uint8_t *cart4k);
bool vcsFrame(Vcs *vcs, unsigned joystick);
const uint8_t *vcsPicture(const Vcs *vcs);

#ifdef __cplusplus
}
#endif
