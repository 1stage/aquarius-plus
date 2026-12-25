#define CHIPS_IMPL
#include "Vcs.h"

#include <string.h>

enum {
    tiaVsync = 0x00, tiaVblank = 0x01, tiaWsync = 0x02, tiaRsync = 0x03,
    tiaNusiz0 = 0x04, tiaColup0 = 0x06, tiaColup1 = 0x07, tiaColupf = 0x08,
    tiaColubk = 0x09, tiaCtrlpf = 0x0A, tiaRefp0 = 0x0B, tiaPf0 = 0x0D, tiaPf1 = 0x0E, tiaPf2 = 0x0F,
    tiaResp0 = 0x10, tiaGrp0 = 0x1B, tiaGrp1 = 0x1C, tiaEnam0 = 0x1D, tiaEnabl = 0x1F,
    tiaHmp0 = 0x20, tiaVdelp0 = 0x25, tiaVdelbl = 0x27, tiaResmp0 = 0x28,
    tiaHmove = 0x2A, tiaHmclr = 0x2B, tiaCxclr = 0x2C, tiaInpt4 = 0x0C,
    objP0 = 1, objP1 = 2, objM0 = 4, objM1 = 8, objBall = 16, objField = 32,
    clocksPerLine = 228, firstPixel = 68, firstVisibleLine = 40, cyclesPerNtscFrame = (228 / 3) * 262,
};

static bool playfield_pixel(const Vcs *vcs, unsigned x) {
    unsigned cell = x / 4;
    if (cell >= 20)
        cell = vcs->playfieldReflect ? 39 - cell : cell - 20;
    if (cell < 4)
        return (vcs->tia[tiaPf0] & (1u << (cell + 4))) != 0;
    if (cell < 12)
        return (vcs->tia[tiaPf1] & (1u << (11 - cell))) != 0;
    return (vcs->tia[tiaPf2] & (1u << (cell - 12))) != 0;
}

static int wrap_position(int position) {
    return (position + vcsWidth) % vcsWidth;
}

static int copy_pixel(int position, int x, unsigned mode, int width) {
    const int copies[] = {1, 2, 2, 3, 2, 1, 3, 1};
    const int spacing[] = {0, 16, 32, 16, 64, 0, 32, 0};
    const int distance = wrap_position(x - position);
    for (int copy = 0; copy < copies[mode]; ++copy) {
        const int pixel = distance - copy * spacing[mode];
        if (pixel >= 0 && pixel < width)
            return pixel;
    }
    return -1;
}

static bool player_pixel(const Vcs *vcs, int x, unsigned player) {
    const unsigned mode = vcs->tia[tiaNusiz0 + player] & 7;
    const int scale = mode == 5 ? 2 : mode == 7 ? 4 : 1;
    const int pixel = copy_pixel(vcs->position[player], x, mode, 8 * scale);
    if (pixel < 0)
        return false;
    const uint8_t graphic = (vcs->tia[tiaVdelp0 + player] & 1) ? vcs->delayedGraphics[player] : vcs->tia[tiaGrp0 + player];
    const int bit = pixel / scale;
    return (graphic & ((vcs->tia[tiaRefp0 + player] & 8) ? 1 << bit : 0x80 >> bit)) != 0;
}

static bool missile_pixel(const Vcs *vcs, int x, unsigned missile) {
    if (!(vcs->tia[tiaEnam0 + missile] & 2) || (vcs->tia[tiaResmp0 + missile] & 2))
        return false;
    const unsigned size = vcs->tia[tiaNusiz0 + missile];
    return copy_pixel(vcs->position[2 + missile], x, size & 7, 1 << ((size >> 4) & 3)) >= 0;
}

static uint8_t picture_pixel(Vcs *vcs, int x) {
    const uint8_t ball = (vcs->tia[tiaVdelbl] & 1) ? vcs->delayedGraphics[2] : vcs->tia[tiaEnabl];
    const unsigned control = vcs->tia[tiaCtrlpf];
    const unsigned objects = (player_pixel(vcs, x, 0) ? objP0 : 0) |
                             (player_pixel(vcs, x, 1) ? objP1 : 0) |
                             (missile_pixel(vcs, x, 0) ? objM0 : 0) |
                             (missile_pixel(vcs, x, 1) ? objM1 : 0) |
                             ((ball & 2) && wrap_position(x - vcs->position[4]) < (1 << ((control >> 4) & 3)) ? objBall : 0) |
                             (vcs->playfieldOn ? objField : 0);
    static const uint8_t high[] = {objM0 | objP1, objM1 | objP0, objP0 | objField, objP1 | objField,
                                   objM0 | objField, objM1 | objField, objBall | objField, objP0 | objP1};
    static const uint8_t low[] = {objM0 | objP0, objM1 | objP1, objP0 | objBall, objP1 | objBall,
                                  objM0 | objBall, objM1 | objBall, 0, objM0 | objM1};
    if (objects & (objects - 1)) {
        for (unsigned i = 0; i < 8; ++i) {
            if ((objects & high[i]) == high[i]) vcs->collisions[i] |= 0x80;
            if (low[i] && (objects & low[i]) == low[i]) vcs->collisions[i] |= 0x40;
        }
    }

    const unsigned fieldColor = (control & 2) && (objects & objField) ? (x < 80 ? tiaColup0 : tiaColup1) : tiaColupf;
    if ((control & 4) && (objects & (objField | objBall))) return vcs->tia[fieldColor];
    if (objects & (objP0 | objM0)) return vcs->tia[tiaColup0];
    if (objects & (objP1 | objM1)) return vcs->tia[tiaColup1];
    if (objects & (objField | objBall)) return vcs->tia[fieldColor];
    return vcs->tia[tiaColubk];
}

static void color_clock(Vcs *vcs) {
    for (unsigned i = 0; i < 3; ++i) {
        if (vcs->playfieldDelay[i] && --vcs->playfieldDelay[i] == 0)
            vcs->tia[tiaPf0 + i] = vcs->playfieldWrite[i];
    }
    const unsigned y = vcs->scanlines - vcs->lastSyncLine - firstVisibleLine;
    const bool blank = (vcs->tia[tiaVblank] & 2) || (vcs->tia[tiaVsync] & 2);
    if (!blank && vcs->horizontalClock >= firstPixel) {
        const int x = (int)vcs->horizontalClock - firstPixel;
        if (x == 0 || x == 80)
            vcs->playfieldReflect = (vcs->tia[tiaCtrlpf] & 1) != 0;
        if ((x & 3) == 0)
            vcs->playfieldOn = playfield_pixel(vcs, x);
        const uint8_t color = picture_pixel(vcs, x);
        if (vcs->hasSync && y < vcsHeight)
            vcs->pictures[vcs->pictureIndex ^ 1][y * vcsWidth + x] = vcs->hmoveBlank && x < 8 ? 0 : color & 0xfe;
    }
    if (++vcs->horizontalClock == clocksPerLine) {
        vcs->horizontalClock = 0;
        vcs->waitForScanline = false;
        vcs->hmoveBlank = false;
        ++vcs->scanlines;
        if (!blank && vcs->hasSync && y < vcsHeight)
            ++vcs->visibleLines;
    }
}

static void tia_write(Vcs *vcs, unsigned address, uint8_t value) {
    if (address >= tiaPf0 && address <= tiaPf2) {
        vcs->playfieldWrite[address - tiaPf0] = value;
        vcs->playfieldDelay[address - tiaPf0] = 2;
        return;
    }
    const uint8_t old = vcs->tia[address];
    vcs->tia[address] = value;
    if (address == tiaVblank) {
        if (!(value & 0x40))
            vcs->fireLatched = false;
    } else if (address == tiaWsync) {
        vcs->waitForScanline = true;
    } else if (address == tiaRsync) {
        vcs->horizontalClock = clocksPerLine - 3;
    } else if (address == tiaVsync && (old & 2) == 0 && (value & 2) != 0) {
        if (vcs->hasSync) {
            vcs->linesBetweenSync = vcs->scanlines - vcs->lastSyncLine;
            vcs->renderedLines = vcs->visibleLines;
            vcs->pictureIndex ^= 1;
            ++vcs->frames;
        }
        vcs->lastSyncLine = vcs->scanlines;
        vcs->hasSync = true;
        vcs->visibleLines = 0;
        memset(vcs->pictures[vcs->pictureIndex ^ 1], 0, sizeof(vcs->pictures[0]));
    } else if (address >= tiaResp0 && address < tiaResp0 + 5) {
        const int x = (int)vcs->horizontalClock - firstPixel;
        vcs->position[address - tiaResp0] = x < 0 ? 3 : wrap_position(x + (address < tiaResp0 + 2 ? 5 : 4));
    } else if (address == tiaGrp0) {
        vcs->delayedGraphics[1] = vcs->tia[tiaGrp1];
    } else if (address == tiaGrp1) {
        vcs->delayedGraphics[0] = vcs->tia[tiaGrp0];
        vcs->delayedGraphics[2] = vcs->tia[tiaEnabl];
    } else if (address == tiaHmove) {
        if (vcs->horizontalClock < firstPixel)
            vcs->hmoveBlank = true;
        for (unsigned i = 0; i < 5; ++i) {
            const int nibble = vcs->tia[tiaHmp0 + i] >> 4;
            vcs->position[i] = wrap_position(vcs->position[i] - (nibble >= 8 ? nibble - 16 : nibble));
        }
    } else if (address == tiaResmp0 || address == tiaResmp0 + 1) {
        if ((old & 2) && !(value & 2))
            vcs->position[2 + address - tiaResmp0] = wrap_position(vcs->position[address - tiaResmp0] + 4);
    } else if (address == tiaHmclr) {
        memset(vcs->tia + tiaHmp0, 0, 5);
    } else if (address == tiaCxclr) {
        memset(vcs->collisions, 0, sizeof(vcs->collisions));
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

static void tick_riot(Vcs *vcs) {
    if (vcs->timerCycles && --vcs->timerCycles == 0) {
        if (vcs->timer == 0) {
            vcs->timerUnderflow = true;
            vcs->timerRunningFast = true;
        }
        --vcs->timer;
        vcs->timerCycles = vcs->timerRunningFast ? 1 : vcs->timerDivider;
    }
}

static void cpu_cycle(Vcs *vcs) {
    tick_riot(vcs);
    if ((vcs->tia[tiaVblank] & 0x40) && (vcs->joystick & vcsFire))
        vcs->fireLatched = true;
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
        else if ((address & 0x0280) == 0x0280) {
            unsigned reg = address & 7;
            if (reg < 4) {
                if (reg & 1)
                    data = vcs->riotPort[reg];
                else {
                    uint8_t input = reg == 0 ? joystick_port(vcs->joystick) : 0xff;
                    if (reg == 2 && (vcs->joystick & vcsConsoleReset)) input &= 0xfe;
                    if (reg == 2 && (vcs->joystick & vcsSelect)) input &= 0xfd;
                    const uint8_t output = vcs->riotPort[reg + 1];
                    data = (input & ~output) | (vcs->riotPort[reg] & output);
                }
            } else if (!(reg & 1)) {
                data = vcs->timer;
                vcs->timerUnderflow = false;
                if (vcs->timerRunningFast && vcs->timer != 0xff) {
                    vcs->timerRunningFast = false;
                    vcs->timerCycles = vcs->timerDivider;
                }
            } else {
                data = vcs->timerUnderflow ? 0x80 : 0;
            }
        } else if ((address & 0x80) == 0) {
            if ((address & 0x0f) < 8) data = vcs->collisions[address & 7];
            if ((address & 0x0f) == tiaInpt4) data = ((vcs->joystick & vcsFire) || vcs->fireLatched) ? 0 : 0x80;
            if ((address & 0x0f) == tiaInpt4 + 1) data = 0x80;
        }
        M6502_SET_DATA(vcs->pins, data);
    } else if ((address & 0x1000u) == 0) {
        const uint8_t data = M6502_GET_DATA(vcs->pins);
        if ((address & 0x0280) == 0x0080)
            vcs->ram[address & 0x7f] = data;
        else if ((address & 0x0294) == 0x0294) {
            const unsigned dividers[] = {1, 8, 64, 1024};
            vcs->timer = data;
            vcs->timerDivider = dividers[address & 3];
            vcs->timerCycles = 1;
            vcs->timerUnderflow = false;
            vcs->timerRunningFast = false;
        }
        else if ((address & 0x0284) == 0x0280)
            vcs->riotPort[address & 3] = data;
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
