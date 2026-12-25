#pragma once

#include "chips/m6502.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { vcsWidth = 160, vcsHeight = 192, vcsCartSize = 4096, vcsMaxCartSize = 32768 };
enum { vcsUp = 1, vcsDown = 2, vcsLeft = 4, vcsRight = 8, vcsFire = 16, vcsSelect = 32, vcsConsoleReset = 64 };
enum { vcsColor = 0x08, vcsLeftExpert = 0x40, vcsRightExpert = 0x80 };

typedef enum {
    vcsUnsupported, vcsFlat2K, vcsFlat4K, vcsF8, vcsF6, vcsF4
} VcsMapper;

typedef struct {
    uint8_t address;
    uint8_t value;
    uint8_t clocks;
} VcsTiaWrite;

typedef struct {
    m6502_t cpu;
    uint64_t pins;
    const uint8_t *cart;
    unsigned bank;
    VcsMapper mapper;
    uint8_t ram[128];
    uint8_t riotPort[4];
    uint8_t tia[64];
    uint8_t collisions[8];
    uint8_t delayedGraphics[3];
    VcsTiaWrite tiaWrites[3];
    unsigned tiaWriteCount;
    int position[5];
    int motion[5];
    unsigned motionClock;
    bool moving;
    unsigned joystick;
    uint8_t consoleSwitches;
    uint8_t dataBus;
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
void vcsResetCart(Vcs *vcs, const uint8_t *rom, VcsMapper mapper);
VcsMapper vcsMapperForSize(size_t size);
bool vcsValidResetVector(const uint8_t *rom, VcsMapper mapper);
bool vcsFrame(Vcs *vcs, unsigned joystick);
const uint8_t *vcsPicture(const Vcs *vcs);

#ifdef __cplusplus
}
#endif
