// SPDX-License-Identifier: BSD-2-Clause
// TIA waveform logic adapted from Juha Turunen's audio_argh2600 (2014).
// See TIA_AUDIO_LICENSE.txt for the copyright and license terms.

#include "VcsAudio.h"

static unsigned advance_polynomial(unsigned state, unsigned width, unsigned tap) {
    if (state == 0)
        return (1u << width) - 1;
    const unsigned feedback = (state ^ (state >> tap)) & 1;
    return (state >> 1) | (feedback << (width - 1));
}

static void step_channel(VcsAudioChannel *channel, unsigned control, unsigned frequency) {
    if (channel->divider != frequency) {
        // The divider wraps at 32 even if a write lowers AUDF below its current count.
        channel->divider = (channel->divider + 1) & 31;
        return;
    }
    channel->divider = 0;

    const bool divide31 = channel->poly5 == 31 || channel->poly5 == 16;
    const bool poly5Edge = (channel->poly5 >> 1) == 6;
    if ((control != 2 || divide31) && (control != 3 || (channel->poly5 & 1)))
        channel->poly4 = (uint8_t)advance_polynomial(channel->poly4, 4, 1);
    channel->poly5 = (uint8_t)advance_polynomial(channel->poly5, 5, 2);
    channel->poly9 = (uint16_t)advance_polynomial(channel->poly9, 9, 4);

    bool everyThird = false;
    if (control != 14 || divide31) {
        channel->third = (channel->third + 1) % 3;
        everyThird = channel->third == 2;
    }

    const bool toggle = control == 4 || control == 5 ||
                        ((control == 6 || control == 10) && divide31) ||
                        ((control == 12 || control == 13 || control == 14) && everyThird) ||
                        (control == 15 && poly5Edge);
    if (toggle)
        channel->pulse = !channel->pulse;
}

static bool channel_high(const VcsAudioChannel *channel, unsigned control) {
    switch (control) {
        case 0: case 11: return true;
        case 1: case 2: case 3: return (channel->poly4 & 1) != 0;
        case 7: case 9: return (channel->poly5 & 1) != 0;
        case 8: return (channel->poly9 & 1) != 0;
        default: return channel->pulse;
    }
}

void vcsAudioTick(VcsAudio *audio, const uint8_t *registers) {
    unsigned mono = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const unsigned control = registers[i] & 15;
        VcsAudioChannel *channel = &audio->channels[i];
        step_channel(channel, control, registers[i + 2] & 31);
        if (channel_high(channel, control))
            mono += registers[i + 4] & 15;
    }
    audio->level = (uint8_t)mono;
    if (audio->count < vcsAudioMaxTicks)
        audio->levels[audio->count++] = audio->level;
}

void vcsAudioOutput(VcsAudio *audio, int16_t *stereo, unsigned frames) {
    const int gain = 720; // Maximum mixed output is 30 * gain, with headroom for the host.
    for (unsigned i = 0; i < frames; ++i) {
        // Map the completed guest frame into the host's PCM block. Use the
        // previous frame's final level at the boundary to keep phase continuous.
        const uint64_t phase = (uint64_t)(i + 1) * audio->count;
        const unsigned tick = (unsigned)(phase / frames);
        const int left = tick ? audio->levels[tick - 1] : audio->startLevel;
        const int right = tick < audio->count ? audio->levels[tick] : left;
        const int64_t fraction = (int64_t)(phase % frames);
        const int interpolated = left * gain + (int)((right - left) * gain * fraction / frames);

        // AC coupling removes the unipolar DAC's DC component and leaves silence
        // after a constant output. Retain the filter state across host frames.
        const int32_t fixed = interpolated * 256;
        audio->dc += (fixed - audio->dc) / 256;
        const int16_t sample = (int16_t)((fixed - audio->dc) / 256);
        if (stereo) {
            stereo[0] = stereo[1] = sample;
            stereo += 2;
        }
    }
}
