#define CHIPS_IMPL
#include "Vcs.h"

#include <string.h>

enum {
    tiaVsync = 0x00, tiaVblank = 0x01, tiaWsync = 0x02, tiaColupf = 0x08,
    tiaColubk = 0x09, tiaCtrlpf = 0x0A, tiaPf0 = 0x0D, tiaPf1 = 0x0E, tiaPf2 = 0x0F,
    tiaInpt4 = 0x0C,
    clocksPerLine = 228, firstPixel = 68, cyclesPerNtscFrame = (228 / 3) * 262,
};

static bool playfield_pixel(const Vcs *vcs, unsigned x) {
    unsigned cell = x / 4;
    if (cell >= 20)
        cell = (vcs->tia[tiaCtrlpf] & 1) ? 39 - cell : cell - 20;
    if (cell < 4)
        return (vcs->tia[tiaPf0] & (1u << (cell + 4))) != 0;
    if (cell < 12)
        return (vcs->tia[tiaPf1] & (1u << (11 - cell))) != 0;
    return (vcs->tia[tiaPf2] & (1u << (cell - 12))) != 0;
}

static void color_clock(Vcs *vcs) {
    if (vcs->drawing && vcs->drawingLine < vcsHeight && vcs->horizontalClock >= firstPixel) {
        const unsigned x = vcs->horizontalClock - firstPixel;
        vcs->pictures[vcs->pictureIndex ^ 1][vcs->drawingLine * vcsWidth + x] =
            vcs->tia[playfield_pixel(vcs, x) ? tiaColupf : tiaColubk] & 0xfe;
    }
    if (++vcs->horizontalClock == clocksPerLine) {
        vcs->horizontalClock = 0;
        vcs->waitForScanline = false;
        ++vcs->scanlines;
        if (vcs->drawing)
            ++vcs->drawingLine;
    }
}

static void tia_write(Vcs *vcs, unsigned address, uint8_t value) {
    const uint8_t old = vcs->tia[address];
    vcs->tia[address] = value;
    if (address == tiaWsync) {
        vcs->waitForScanline = true;
    } else if (address == tiaVsync && (old & 2) == 0 && (value & 2) != 0) {
        if (vcs->hasSync)
            vcs->linesBetweenSync = vcs->scanlines - vcs->lastSyncLine;
        vcs->lastSyncLine = vcs->scanlines;
        vcs->hasSync = true;
    } else if (address == tiaVblank && ((old ^ value) & 2) != 0) {
        if ((value & 2) == 0) {
            vcs->drawing = true;
            vcs->drawingLine = 0;
            memset(vcs->pictures[vcs->pictureIndex ^ 1], 0, sizeof(vcs->pictures[0]));
        } else if (vcs->drawing) {
            vcs->drawing = false;
            vcs->renderedLines = vcs->drawingLine;
            vcs->pictureIndex ^= 1;
            ++vcs->frames;
        }
    }
}

static uint8_t joystick_port(unsigned keys) {
    uint8_t port = 0xff;
    if (keys & vcsUp) port &= 0xef;
    if (keys & vcsDown) port &= 0xdf;
    if (keys & vcsLeft) port &= 0xbf;
    if (keys & vcsRight) port &= 0x7f;
    return port;
}

static void cpu_cycle(Vcs *vcs) {
    if (vcs->waitForScanline)
        vcs->pins |= M6502_RDY;
    else
        vcs->pins &= ~M6502_RDY;
    vcs->pins = m6502_tick(&vcs->cpu, vcs->pins);

    const unsigned address = M6502_GET_ADDR(vcs->pins) & 0x1fff;
    if ((vcs->pins & M6502_RW) != 0) {
        uint8_t data = 0;
        if (address & 0x1000u)
            data = vcs->cart[address & 0xfff];
        else if ((address & 0x0280) == 0x0080)
            data = vcs->ram[address & 0x7f];
        else if ((address & 0x029f) == 0x0280)
            data = joystick_port(vcs->joystick);
        else if ((address & 0x008f) == tiaInpt4)
            data = (vcs->joystick & vcsFire) ? 0 : 0x80;
        M6502_SET_DATA(vcs->pins, data);
    } else if ((address & 0x1000u) == 0) {
        const uint8_t data = M6502_GET_DATA(vcs->pins);
        if ((address & 0x0280) == 0x0080)
            vcs->ram[address & 0x7f] = data;
        else if ((address & 0x0080) == 0)
            tia_write(vcs, address & 0x3f, data);
    }

    for (int i = 0; i < 3; ++i)
        color_clock(vcs);
}

void vcsReset(Vcs *vcs, const uint8_t *cart4k) {
    const m6502_desc_t config = {0};
    memset(vcs, 0, sizeof(*vcs));
    vcs->cart = cart4k;
    vcs->pins = m6502_init(&vcs->cpu, &config);
    vcs->tia[tiaVblank] = 2;
}

bool vcsFrame(Vcs *vcs, unsigned joystick) {
    const unsigned before = vcs->frames;
    vcs->joystick = joystick;
    // Bound the work even if a cartridge fails to drive the vertical signals.
    for (int cycle = 0; cycle < 2 * cyclesPerNtscFrame && vcs->frames == before; ++cycle)
        cpu_cycle(vcs);
    return vcs->frames != before;
}

const uint8_t *vcsPicture(const Vcs *vcs) {
    return vcs->pictures[vcs->pictureIndex];
}
