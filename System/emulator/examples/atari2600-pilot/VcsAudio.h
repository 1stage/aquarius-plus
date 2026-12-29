#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Two sound clocks per line for up to two nominal NTSC frames in vcsFrame.
enum { vcsAudioCpuCycles = 38, vcsAudioMaxTicks = 2 * 2 * 262 };

typedef struct {
    uint16_t poly9;
    uint8_t poly4;
    uint8_t poly5;
    uint8_t divider;
    uint8_t third;
    bool pulse;
} VcsAudioChannel;

typedef struct {
    VcsAudioChannel channels[2];
    uint8_t levels[vcsAudioMaxTicks];
    unsigned count;
    unsigned cycles;
    uint8_t level;
    uint8_t startLevel;
    int32_t dc;
} VcsAudio;

// Registers are AUDC0/1, AUDF0/1 and AUDV0/1 in TIA address order.
void vcsAudioTick(VcsAudio *audio, const uint8_t *registers);
void vcsAudioOutput(VcsAudio *audio, int16_t *stereo, unsigned frames);

#ifdef __cplusplus
}
#endif
