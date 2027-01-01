#pragma once

#include "chips/m6502.h"
#include "VcsAudio.h"
#include "VcsSupercharger.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { vcsWidth = 160, vcsNtscHeight = 264, vcsMaxHeight = 312, vcsCartSize = 4096, vcsMaxCartSize = 65536 };
enum { vcsCartRamSize = 2048 };
enum { vcsUp = 1, vcsDown = 2, vcsLeft = 4, vcsRight = 8, vcsFire = 16, vcsSelect = 32, vcsConsoleReset = 64 };
enum { vcsColor = 0x08, vcsLeftExpert = 0x40, vcsRightExpert = 0x80 };

typedef enum {
    vcsUnsupported, vcsFlat2K, vcsFlat4K, vcsF8, vcsF6, vcsF4,
    vcsF8SC, vcsF6SC, vcsF4SC, vcsFA, vcsEF, vcsEFSC, vcsE0, vcsFE, vcsDPC, vcsFlat1K,
    vcsAR, vcs3F, vcsE7, vcsUA, vcsF0, vcs32In1, vcs8In1, vcs4In1_2K, vcs4In1_4K
} VcsMapper;

typedef struct {
    uint16_t counter;
    uint8_t top;
    uint8_t bottom;
    bool flag;
    bool music;
} VcsDpcFetcher;

typedef struct {
    VcsDpcFetcher fetchers[8];
    unsigned oscillatorPhase;
    uint8_t random;
} VcsDpc;

typedef struct {
    uint8_t address;
    uint8_t value;
    uint8_t clocks;
} VcsTiaWrite;

typedef struct {
    uint8_t phase;
    uint8_t repeat;
    int8_t direction;
} VcsDrivingController;

typedef struct {
    m6502_t cpu;
    uint64_t pins;
    const uint8_t *cart;
    size_t cartSize;
    size_t cartOffset;
    unsigned bank;
    VcsMapper mapper;
    uint8_t cartRam[vcsCartRamSize];
    uint8_t cartSegments[3];
    uint8_t e7RamBank;
    bool feArmed;
    VcsDpc dpc;
    VcsSupercharger supercharger;
    uint8_t ram[128];
    uint8_t riotPort[4];
    uint8_t tia[64];
    uint8_t collisions[8];
    uint8_t delayedGraphics[3];
    VcsTiaWrite tiaWrites[3];
    unsigned tiaWriteCount;
    int position[5];
    bool skipPrimaryPlayerCopy[2];
    unsigned motionClock;
    unsigned movingObjects;
    unsigned joystick;
    unsigned joystick2;
    uint8_t consoleSwitches;
    uint8_t dataBus;
    unsigned horizontalClock;
    unsigned scanlines;
    unsigned lastSyncLine;
    unsigned linesBetweenSync;
    unsigned firstPictureLine;
    unsigned captureHeight;
    unsigned visibleLines;
    unsigned pictureTop;
    unsigned pictureHeight;
    unsigned renderedLines;
    unsigned frames;
    unsigned pictureIndex;
    unsigned videoProbeFrames;
    unsigned palSignalFrames;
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
    bool fireLatched[2];
    uint32_t paddleCharge;
    uint32_t paddleChargePerCycle;
    bool drivingControllers;
    VcsDrivingController driving[2];
    bool pal;
    VcsAudio audio;
    uint8_t pictures[2][vcsWidth * vcsMaxHeight];
} Vcs;

enum { vcsPaddleMaxPosition = 255 };
void vcsSetPaddlePosition(Vcs *vcs, unsigned position);
void vcsUpdateDriving(Vcs *vcs, unsigned leftController);
void vcsReset(Vcs *vcs, const uint8_t *cart4k);
void vcsResetCart(Vcs *vcs, const uint8_t *rom, VcsMapper mapper);
void vcsResetCartImage(Vcs *vcs, const uint8_t *rom, size_t size, VcsMapper mapper);
void vcsResetCartGame(Vcs *vcs, const uint8_t *rom, size_t size, VcsMapper mapper, unsigned game);
unsigned vcsMulticartGameCount(VcsMapper mapper);
bool vcsValidMulticartGame(const uint8_t *rom, VcsMapper mapper, unsigned game);
VcsMapper vcsMapperForSize(size_t size);
VcsMapper vcsDetectMapper(const uint8_t *rom, size_t size);
uint32_t vcsCartridgeCrc(const uint8_t *rom, size_t size);
size_t vcsMapperSize(VcsMapper mapper);
bool vcsMapperAcceptsSize(VcsMapper mapper, size_t size);
bool vcsValidCartImage(const uint8_t *rom, size_t size, VcsMapper mapper);
bool vcsValidResetVector(const uint8_t *rom, VcsMapper mapper);
bool vcsFrame(Vcs *vcs, unsigned joystick);
bool vcsRunCycles(Vcs *vcs, unsigned joystick, unsigned cycles);
const uint8_t *vcsPicture(const Vcs *vcs);

#ifdef __cplusplus
}
#endif
