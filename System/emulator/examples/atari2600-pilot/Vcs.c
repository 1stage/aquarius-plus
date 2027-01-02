#define CHIPS_IMPL
#include "Vcs.h"

#include <string.h>

enum {
    tiaVsync = 0x00, tiaVblank = 0x01, tiaWsync = 0x02, tiaRsync = 0x03,
    tiaNusiz0 = 0x04, tiaColup0 = 0x06, tiaColup1 = 0x07, tiaColupf = 0x08,
    tiaColubk = 0x09, tiaCtrlpf = 0x0A, tiaRefp0 = 0x0B, tiaPf0 = 0x0D, tiaPf1 = 0x0E, tiaPf2 = 0x0F,
    tiaResp0 = 0x10, tiaAudc0 = 0x15, tiaGrp0 = 0x1B, tiaGrp1 = 0x1C, tiaEnam0 = 0x1D, tiaEnabl = 0x1F,
    tiaHmp0 = 0x20, tiaVdelp0 = 0x25, tiaVdelbl = 0x27, tiaResmp0 = 0x28,
    tiaHmove = 0x2A, tiaHmclr = 0x2B, tiaCxclr = 0x2C, tiaInpt0 = 0x08, tiaInpt4 = 0x0C,
    objP0 = 1, objP1 = 2, objM0 = 4, objM1 = 8, objBall = 16, objField = 32,
    clocksPerLine = 228, firstPixel = 68, cyclesPerNtscFrame = (228 / 3) * 262,
    e0FirstHotspot = 0x1fe0, f8FirstHotspot = 0x1ff8, f0Hotspot = 0x1ff0,
    cartHalfSize = 2048, tigervisionHotspot = 0x003f,
    e7FirstHotspot = 0x1fe0, e7RamHotspot = 0x1fe7, e7RamBankHotspot = 0x1fe8,
    e7LowerRam = e7RamHotspot - e7FirstHotspot, e7LowerRamSize = 1024, e7RamBankSize = 256,
    dpcProgramSize = 8192, dpcDisplaySize = 2048, dpcPayloadSize = dpcProgramSize + dpcDisplaySize,
    dpcMaxTrailerSize = 256, dpcOscillatorHz = 20000,
    paddleTripCharge = 1 << 24, paddleMinCycles = 52, paddleMaxCycles = 379 * (clocksPerLine / 3),
};

static bool dpc_image_size(size_t size) {
    return size >= dpcPayloadSize && size <= dpcPayloadSize + dpcMaxTrailerSize;
}

static bool tigervision_image_size(size_t size) {
    return size >= 2 * cartHalfSize && size <= vcsMaxCartSize && (size & (size - 1)) == 0;
}

static bool e7_image_size(size_t size) {
    return size == 4 * cartHalfSize || size == 6 * cartHalfSize || size == 8 * cartHalfSize;
}

VcsMapper vcsMapperForSize(size_t size) {
    switch (size) {
        case 1024: return vcsFlat1K;
        case 2048: return vcsFlat2K;
        case 4096: return vcsFlat4K;
        case 8192: return vcsF8;
        case 12288: return vcsFA;
        case 16384: return vcsF6;
        case 32768: return vcsF4;
        default:
            if (vcsSuperchargerSize(size)) return vcsAR;
            return dpc_image_size(size) ? vcsDPC : vcsUnsupported;
    }
}

typedef struct {
    uint8_t banks;
    uint8_t startupBank;
    uint16_t hotspot;
    uint16_t ramSize;
} CartMapper;

static const CartMapper mappers[] = {
    [vcsUnsupported] = {0},
    [vcsFlat2K] = {1, 0, 0, 0},
    [vcsFlat4K] = {1, 0, 0, 0},
    [vcsF8]     = {2, 1, f8FirstHotspot, 0},
    [vcsF6]     = {4, 0, 0x1ff6, 0},
    [vcsF4]     = {8, 0, 0x1ff4, 0},
    [vcsF8SC]   = {2, 1, f8FirstHotspot, 128},
    [vcsF6SC]   = {4, 0, 0x1ff6, 128},
    [vcsF4SC]   = {8, 0, 0x1ff4, 128},
    [vcsFA]     = {3, 2, 0x1ff8, 256},
    [vcsEF]     = {16, 1, 0x1fe0, 0},
    [vcsEFSC]   = {16, 1, 0x1fe0, 128},
    [vcsE0]     = {2, 1, 0, 0},
    [vcsFE]     = {2, 0, 0, 0},
    [vcsDPC]    = {2, 1, 0x1ff8, 0},
    [vcsFlat1K] = {1, 0, 0, 0},
    [vcsAR]     = {0},
    [vcs3F]     = {0},
    [vcsE7]     = {0},
    [vcsUA]     = {2, 0, 0, 0},
    [vcsF0]     = {16, 0, f0Hotspot, 0},
    [vcs32In1]  = {1, 0, 0, 0},
    [vcs8In1]   = {2, 0, f8FirstHotspot, 0},
    [vcs4In1_2K] = {1, 0, 0, 0},
    [vcs4In1_4K] = {1, 0, 0, 0},
};

static unsigned rom_window_size(VcsMapper mapper) {
    if (mapper == vcsFlat1K)
        return 1024;
    return (mapper == vcsFlat2K || mapper == vcs32In1 || mapper == vcs4In1_2K) ? cartHalfSize : vcsCartSize;
}

unsigned vcsMulticartGameCount(VcsMapper mapper) {
    if (mapper == vcs32In1)
        return 32;
    if (mapper == vcs8In1)
        return 8;
    if (mapper == vcs4In1_2K || mapper == vcs4In1_4K)
        return 4;
    return 1;
}

static size_t cart_game_size(VcsMapper mapper) {
    return mappers[mapper].banks * rom_window_size(mapper);
}

size_t vcsMapperSize(VcsMapper mapper) {
    if (mapper == vcsAR)
        return vcsArBlockSize;
    if (mapper == vcs3F)
        return 4 * cartHalfSize;
    if (mapper == vcsE7)
        return 8 * cartHalfSize;
    if (mapper == vcsDPC)
        return dpcPayloadSize;
    return cart_game_size(mapper) * vcsMulticartGameCount(mapper);
}

bool vcsMapperAcceptsSize(VcsMapper mapper, size_t size) {
    if (mapper == vcsAR)
        return vcsSuperchargerSize(size);
    if (mapper == vcs3F)
        return tigervision_image_size(size);
    if (mapper == vcsE7)
        return e7_image_size(size);
    if (mapper == vcsDPC)
        return dpc_image_size(size);
    return mapper != vcsUnsupported && size == vcsMapperSize(mapper);
}

static unsigned rom_word(const uint8_t *bytes) {
    return bytes[0] | ((unsigned)bytes[1] << 8);
}

static bool uses_tigervision_banks(const uint8_t *rom, size_t size) {
    if (!(rom_word(rom + size - 4) & 0x1000))
        return false;

    // The fixed window can select different banks without switching away from
    // its own instructions. Require two distinct immediate bank selections.
    const uint8_t *fixed = rom + size - cartHalfSize;
    const unsigned bankCount = (unsigned)(size / cartHalfSize);
    unsigned firstBank = bankCount;
    for (unsigned i = 0; i + 3 < cartHalfSize - 6; ++i) {
        if (fixed[i] != 0xa9 || fixed[i + 2] != 0x85 || fixed[i + 3] != tigervisionHotspot)
            continue; // LDA #bank followed by STA $3F.
        const unsigned bank = fixed[i + 1];
        if (bank >= bankCount)
            continue;
        if (firstBank != bankCount && firstBank != bank)
            return true;
        firstBank = bank;
    }
    return false;
}

static bool absolute_hotspot_access(uint8_t opcode) {
    return opcode == 0x8d || opcode == 0xad || opcode == 0x0c; // STA, LDA, NOP absolute
}

static bool uses_e7_rom_banks(const uint8_t *rom, size_t size) {
    // Require a reset into the fixed ROM and several distinct bank accesses
    // from there. E0 shares these addresses and is checked separately.
    const unsigned fixedSize = cartHalfSize - 2 * e7RamBankSize;
    if ((rom_word(rom + size - 4) & 0x1fff) < 0x2000 - fixedSize)
        return false;
    const uint8_t *fixed = rom + size - fixedSize;
    const unsigned first = size == 4 * cartHalfSize ? e7FirstHotspot + 4 : e7FirstHotspot;
    unsigned banks = 0;
    unsigned distinct = 0;
    for (unsigned i = 0; i + 2 < fixedSize - 6; ++i) {
        if (!absolute_hotspot_access(fixed[i]) && fixed[i] != 0x2c) // BIT absolute
            continue;
        const unsigned address = rom_word(fixed + i + 1) & 0x1fff;
        if (address < first || address >= e7RamHotspot)
            continue;
        const unsigned bit = 1u << (address - e7FirstHotspot);
        if (banks & bit)
            continue;
        banks |= bit;
        if (++distinct == 3)
            return true;
    }
    return false;
}

static bool uses_e0_hotspots(const uint8_t *rom) {
    uint32_t hotspots = 0;
    unsigned distinct = 0;
    unsigned windows = 0;
    for (size_t offset = 0; offset + 2 < 2 * vcsCartSize; ++offset) {
        if (!absolute_hotspot_access(rom[offset]))
            continue;
        const unsigned address = rom_word(rom + offset + 1) & 0x1fff;
        if (address < e0FirstHotspot || address >= f8FirstHotspot)
            continue;
        const unsigned hotspot = address - e0FirstHotspot;
        const uint32_t bit = UINT32_C(1) << hotspot;
        if (!(hotspots & bit))
            ++distinct;
        hotspots |= bit;
        windows |= 1u << (hotspot / 8);
    }
    // E7 shares the low addresses. Require the third E0 window and evidence
    // in an earlier window before treating operand bytes as banking code.
    return distinct >= 3 && (windows & 4) && (windows & 3);
}

static bool uses_fe_calls(const uint8_t *rom) {
    // A common FE layout starts in the Fxxx mirror of bank 0 and uses
    // JSR into the Dxxx mirror to select bank 1 through the stack bus.
    if ((rom[vcsCartSize - 3] & 0xf0) != 0xf0)
        return false;

    bool startupBankUsesFMirror = false;
    unsigned f8Hotspots = 0;
    unsigned f8BankOneStores = 0;
    for (unsigned bank = 0; bank < 2; ++bank) {
        const uint8_t *code = rom + bank * vcsCartSize;
        unsigned firstDTarget = 0;
        bool hasAnotherDTarget = false;
        for (size_t offset = 0; offset + 2 < vcsCartSize; ++offset) {
            const uint8_t opcode = code[offset];
            if (opcode == 0x20) { // JSR absolute
                const unsigned target = rom_word(code + offset + 1);
                if ((target & 0xf000) == 0xd000) {
                    if (!firstDTarget)
                        firstDTarget = target;
                    hasAnotherDTarget |= target != firstDTarget;
                }
                if (bank == 0 && (target & 0xf000) == 0xf000)
                    startupBankUsesFMirror = true;
            } else if (absolute_hotspot_access(opcode)) {
                const unsigned address = rom_word(code + offset + 1) & 0x1fff;
                if (address >= f8FirstHotspot && address < f8FirstHotspot + 2) {
                    f8Hotspots |= 1u << (address - f8FirstHotspot);
                    if (opcode == 0x8d && address == f8FirstHotspot + 1)
                        ++f8BankOneStores;
                }
            }
        }
        if (!hasAnotherDTarget)
            return false;
    }
    // Both F8 hotspots, or repeated bank-1 stores, are stronger evidence
    // for F8 than mirrored subroutine addresses are for FE.
    return startupBankUsesFMirror && f8Hotspots != 3 && f8BankOneStores < 2;
}

VcsMapper vcsDetectMapper(const uint8_t *rom, size_t size) {
    if (size == 65536) {
        const uint8_t *signature = rom + size - 8;
        if (!memcmp(signature, "EFEF", 4) || !memcmp(signature, "EF\0\0", 4))
            return vcsEF;
        if (!memcmp(signature, "EFSC", 4))
            return vcsEFSC;
        const uint32_t crc = vcsCartridgeCrc(rom, size);
        if (crc == 0x26914ce0u) // Dynacom MegaBoy.
            return vcsF0;
        if (crc == 0xeaef28eau || crc == 0x05438099u) // Atari 32 in 1 cartridge and console ROM.
            return vcs32In1;
        if (crc == 0x5ddf79f5u) // Atari Supergames 8 in 1 prototype.
            return vcs8In1;
    }
    const VcsMapper plain = vcsMapperForSize(size);
    if (plain == vcsF8) {
        const uint32_t crc = vcsCartridgeCrc(rom, size);
        if (crc == 0xb53b33f1u || crc == 0x35589cecu) // Funky Fish and Pleiades.
            return vcsUA;
        if (crc == 0x8b304851u) // Atari 4 in 1 prototype.
            return vcs4In1_2K;
    }
    if (plain == vcsF6) {
        const uint32_t crc = vcsCartridgeCrc(rom, size);
        if (crc == 0xcaf86fa7u || crc == 0x69ca1a92u) // Bitcorp 4 Game in One releases.
            return vcs4In1_4K;
    }
    // E0 code can have empty padding where the Superchip RAM ports would be.
    if (plain == vcsF8 && uses_e0_hotspots(rom))
        return vcsE0;
    if (size > vcsCartSize && tigervision_image_size(size) && uses_tigervision_banks(rom, size))
        return vcs3F;
    if (e7_image_size(size) && uses_e7_rom_banks(rom, size))
        return vcsE7;
    if (plain != vcsF8 && plain != vcsF6 && plain != vcsF4)
        return plain;
    // The Superchip's two RAM ports cover the first 256 bytes of each bank.
    // Common dumps repeat the first 128 bytes in the second port's space.
    for (size_t bank = 0; bank < size; bank += vcsCartSize) {
        if (memcmp(rom + bank, rom + bank + 128, 128))
            return plain == vcsF8 && uses_fe_calls(rom) ? vcsFE : plain;
    }
    switch (plain) {
        case vcsF8: return vcsF8SC;
        case vcsF6: return vcsF6SC;
        default: return vcsF4SC;
    }
}

uint32_t vcsCartridgeCrc(const uint8_t *rom, size_t size) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= rom[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool lowBit = (crc & 1) != 0;
            crc >>= 1;
            if (lowBit)
                crc ^= 0xedb88320u;
        }
    }
    return ~crc;
}

static unsigned startup_bank(const uint8_t *rom, size_t size, VcsMapper mapper) {
    // The 1982 Racer prototype loops in its BRK handler when started in bank 1.
    if (mapper == vcsF8 && size == 2 * vcsCartSize && rom_word(rom + size - 4) == 0 &&
        vcsCartridgeCrc(rom, size) == 0x794ed26du)
        return 0;
    return mappers[mapper].startupBank;
}

bool vcsValidResetVector(const uint8_t *rom, VcsMapper mapper) {
    return vcsValidCartImage(rom, vcsMapperSize(mapper), mapper);
}

bool vcsValidMulticartGame(const uint8_t *rom, VcsMapper mapper, unsigned game) {
    const unsigned gameCount = vcsMulticartGameCount(mapper);
    if (gameCount < 2 || game >= gameCount)
        return false;
    const size_t offset = game * cart_game_size(mapper);
    const unsigned pc = rom_word(rom + offset + rom_window_size(mapper) - 4);
    // The Centipede slot in Atari's 8 in 1 prototype has an erased vector.
    return (pc & 0x1000) != 0 && (mapper != vcs8In1 || pc != 0xffff);
}

bool vcsValidCartImage(const uint8_t *rom, size_t size, VcsMapper mapper) {
    if (!vcsMapperAcceptsSize(mapper, size))
        return false;
    if (mapper == vcsAR)
        return vcsValidSuperchargerImage(rom, size);
    if (mapper == vcs3F || mapper == vcsE7)
        return (rom_word(rom + size - 4) & 0x1000) != 0;
    if (mapper == vcs8In1)
        return vcsValidMulticartGame(rom, mapper, 0);
    const unsigned gameCount = vcsMulticartGameCount(mapper);
    if (gameCount > 1) {
        for (unsigned game = 0; game < gameCount; ++game) {
            if (!vcsValidMulticartGame(rom, mapper, game))
                return false;
        }
        return true;
    }
    const unsigned window = rom_window_size(mapper);
    const unsigned vector = startup_bank(rom, size, mapper) * window + window - 4;
    const unsigned pc = rom_word(rom + vector);
    if (pc == 0 && (mapper == vcsFlat4K || mapper == vcsF8)) {
        // At startup $0000 reads as zero (BRK) from the TIA. These dumps
        // reach the cartridge through the BRK vector without rewriting ROM.
        return (rom_word(rom + vector + 2) & 0x1000) != 0;
    }
    return (pc & 0x1000) != 0 && (mapper != vcsDPC || (pc & 0xfff) >= 0x40);
}

static void dpc_select(VcsDpc *dpc) {
    const unsigned bits = dpc->random;
    const unsigned parity = (bits >> 7) ^ (bits >> 5) ^ (bits >> 4) ^ (bits >> 3);
    dpc->random = (uint8_t)((bits << 1) | (1u ^ (parity & 1u)));
}

static void dpc_tick(Vcs *vcs) {
    // The cartridge oscillator continues while the 6507 is stopped by WSYNC.
    // Count in TIA color clocks so the oscillator keeps its rate in PAL too.
    const unsigned colorClockHz = vcs->pal ? 3546894 : 3579575;
    VcsDpc *dpc = &vcs->dpc;
    dpc->oscillatorPhase += dpcOscillatorHz * 3;
    if (dpc->oscillatorPhase < colorClockHz)
        return;
    dpc->oscillatorPhase -= colorClockHz;

    for (unsigned i = 5; i < 8; ++i) {
        VcsDpcFetcher *fetcher = &dpc->fetchers[i];
        if (!fetcher->music)
            continue;
        const unsigned current = fetcher->counter & 0xff;
        const unsigned next = current ? current - 1 : fetcher->top;
        fetcher->counter = (uint16_t)((fetcher->counter & 0x700) | next);
        if (next <= fetcher->top || next <= fetcher->bottom)
            fetcher->flag = next > fetcher->bottom;
    }
}

static uint8_t dpc_read(Vcs *vcs, unsigned offset) {
    VcsDpc *dpc = &vcs->dpc;
    const unsigned index = offset & 7;
    VcsDpcFetcher *fetcher = &dpc->fetchers[index];
    const unsigned low = fetcher->counter & 0xff;
    if (low == fetcher->top)
        fetcher->flag = true;
    else if (low == fetcher->bottom)
        fetcher->flag = false;

    uint8_t data = 0;
    switch (offset >> 3) {
        case 0:
            if (index < 4) {
                data = dpc->random;
            } else {
                // The CPU can use this amplitude to drive the TIA volume.
                for (unsigned i = 5; i < 8; ++i)
                    if (dpc->fetchers[i].music && dpc->fetchers[i].flag)
                        data += (uint8_t)(i - 1);
            }
            break;
        case 1:
        case 2:
            if ((offset >> 3) == 1 || fetcher->flag)
                data = vcs->cart[dpcPayloadSize - 1 - fetcher->counter];
            break;
        case 7:
            data = fetcher->flag ? 0xff : 0;
            break;
        default:
            break;
    }
    if (!fetcher->music)
        fetcher->counter = (uint16_t)((fetcher->counter - 1u) & 0x7ff);
    return data;
}

static void dpc_write(VcsDpc *dpc, unsigned offset, uint8_t data) {
    const unsigned index = offset & 7;
    VcsDpcFetcher *fetcher = &dpc->fetchers[index];
    switch (offset & 0x38) {
        case 0x00:
            fetcher->top = data;
            fetcher->flag = false;
            break;
        case 0x08:
            fetcher->bottom = data;
            break;
        case 0x10:
            fetcher->counter = (uint16_t)((fetcher->counter & 0x700) | (fetcher->music ? fetcher->top : data));
            break;
        case 0x18:
            fetcher->counter = (uint16_t)((fetcher->counter & 0xff) | ((data & 7) << 8));
            fetcher->music = index >= 5 && (data & 0x10) != 0;
            break;
        case 0x30:
            dpc->random = 1;
            break;
        default:
            break;
    }
}

static void cart_hotspot(Vcs *vcs, unsigned address) {
    if (vcs->mapper == vcsF0) {
        if (address == f0Hotspot)
            vcs->bank = (vcs->bank + 1) & 15;
        return;
    }
    if (vcs->mapper == vcsUA) {
        // UA watches mirrored addresses on the console side of the bus.
        const unsigned select = address & 0x1260;
        if (select == 0x0220 || select == 0x0240)
            vcs->bank = select == 0x0240;
        return;
    }
    if (vcs->mapper == vcsE7) {
        if (address >= e7RamBankHotspot && address < e7RamBankHotspot + 4) {
            vcs->e7RamBank = (uint8_t)(address - e7RamBankHotspot);
        } else if (address == e7RamHotspot) {
            vcs->bank = e7LowerRam;
        } else if (address >= e7FirstHotspot && address < e7RamHotspot) {
            const unsigned bank = address - e7FirstHotspot;
            switch (vcs->cartSize / cartHalfSize) {
                case 4:
                    if (bank >= 4)
                        vcs->bank = bank - 4;
                    break;
                case 6:
                    vcs->bank = bank < 2 ? bank : bank - 2;
                    break;
                case 8:
                    vcs->bank = bank;
                    break;
            }
        }
        return;
    }
    if (vcs->mapper == vcsE0) {
        if (address >= e0FirstHotspot && address < f8FirstHotspot)
            vcs->cartSegments[(address - e0FirstHotspot) >> 3] = address & 7;
        return;
    }
    const CartMapper *mapper = &mappers[vcs->mapper];
    if (mapper->hotspot && address >= mapper->hotspot && address - mapper->hotspot < mapper->banks)
        vcs->bank = address - mapper->hotspot;
}

typedef struct {
    uint8_t *cell;
    bool writable;
} CartRamPort;

static CartRamPort cart_ram_port(Vcs *vcs, unsigned offset) {
    if (vcs->mapper == vcsE7) {
        if (offset >= cartHalfSize && offset < cartHalfSize + 2 * e7RamBankSize) {
            const unsigned base = e7LowerRamSize + vcs->e7RamBank * e7RamBankSize;
            return (CartRamPort){vcs->cartRam + base + (offset & (e7RamBankSize - 1)), !(offset & e7RamBankSize)};
        }
        if (offset < cartHalfSize && vcs->bank == e7LowerRam)
            return (CartRamPort){vcs->cartRam + (offset & (e7LowerRamSize - 1)), offset < e7LowerRamSize};
        return (CartRamPort){0};
    }
    const unsigned size = mappers[vcs->mapper].ramSize;
    if (offset < 2 * size) {
        const bool writable = offset < size;
        return (CartRamPort){vcs->cartRam + (writable ? offset : offset - size), writable};
    }
    return (CartRamPort){0};
}

static uint8_t cart_read(Vcs *vcs, unsigned address) {
    const unsigned window = rom_window_size(vcs->mapper);
    const unsigned offset = address & (window - 1);
    if (vcs->mapper == vcsDPC && offset < 0x40)
        return dpc_read(vcs, offset);
    if (vcs->mapper == vcsE0) {
        const unsigned segment = offset >> 10;
        const unsigned bank = segment == 3 ? 7 : vcs->cartSegments[segment];
        return vcs->cart[bank * 1024 + (offset & 0x3ff)];
    }
    const CartRamPort port = cart_ram_port(vcs, offset);
    if (port.cell) {
        // A read from the write port leaves the data bus undriven but writes
        // the value already on the bus into the selected RAM byte.
        if (port.writable)
            *port.cell = vcs->dataBus;
        return *port.cell;
    }
    if (vcs->mapper == vcs3F || vcs->mapper == vcsE7) {
        const size_t bankOffset = (address & cartHalfSize)
            ? vcs->cartSize - cartHalfSize : vcs->bank * cartHalfSize;
        return vcs->cart[bankOffset + (address & (cartHalfSize - 1))];
    }
    return vcs->cart[vcs->cartOffset + vcs->bank * window + offset];
}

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

static int copy_pixel(int position, int x, unsigned mode, int width, int firstCopy) {
    const int copies[] = {1, 2, 2, 3, 2, 1, 3, 1};
    const int spacing[] = {0, 16, 32, 16, 64, 0, 32, 0};
    const int distance = wrap_position(x - position);
    for (int copy = firstCopy; copy < copies[mode]; ++copy) {
        const int pixel = distance - copy * spacing[mode];
        if (pixel >= 0 && pixel < width)
            return pixel;
    }
    return -1;
}

static bool player_pixel(const Vcs *vcs, int x, unsigned player) {
    const unsigned mode = vcs->tia[tiaNusiz0 + player] & 7;
    const int scale = mode == 5 ? 2 : mode == 7 ? 4 : 1;
    const int pixel = copy_pixel(vcs->position[player], x, mode, 8 * scale, vcs->skipPrimaryPlayerCopy[player]);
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
    return copy_pixel(vcs->position[2 + missile], x, size & 7, 1 << ((size >> 4) & 3), 0) >= 0;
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

    if ((control & 4) && (objects & (objField | objBall))) return vcs->tia[tiaColupf];
    if (objects & (objP0 | objM0)) return vcs->tia[tiaColup0];
    if ((control & 2) && (objects & objField)) return vcs->tia[x < 80 ? tiaColup0 : tiaColup1];
    if (objects & (objP1 | objM1)) return vcs->tia[tiaColup1];
    if (objects & (objField | objBall)) return vcs->tia[tiaColupf];
    return vcs->tia[tiaColubk];
}

static void apply_tia_write(Vcs *vcs, unsigned address, uint8_t value);

static void tick_tia_writes(Vcs *vcs) {
    unsigned active = 0;
    for (unsigned i = 0; i < vcs->tiaWriteCount; ++i) {
        VcsTiaWrite write = vcs->tiaWrites[i];
        if (write.clocks == 0)
            apply_tia_write(vcs, write.address, write.value);
        else {
            --write.clocks;
            vcs->tiaWrites[active++] = write;
        }
    }
    vcs->tiaWriteCount = active;
}

static void tick_motion(Vcs *vcs) {
    if (!vcs->movingObjects || (vcs->horizontalClock & 3) != 0)
        return;
    // Extra object clocks move the counters while their normal clocks are blanked.
    // The pulse sequence can carry from a late HMOVE into the next scanline.
    const unsigned blankEnd = firstPixel + (vcs->hmoveBlank ? 8 : 0);
    const unsigned counter = vcs->motionClock & 15;
    for (unsigned i = 0; i < 5; ++i) {
        const unsigned object = 1u << i;
        if (!(vcs->movingObjects & object))
            continue;
        // HMxx writes and HMCLR can change when a moving object stops.
        // An object that already stopped waits for the next HMOVE strobe.
        const unsigned stop = (vcs->tia[tiaHmp0 + i] >> 4) ^ 8;
        if (counter == stop)
            vcs->movingObjects &= ~object;
        else if (vcs->horizontalClock < blankEnd)
            vcs->position[i] = wrap_position(vcs->position[i] - 1);
    }
    if (vcs->motionClock < 16)
        ++vcs->motionClock;
}

static void color_clock(Vcs *vcs) {
    tick_tia_writes(vcs);
    tick_motion(vcs);
    const bool blank = (vcs->tia[tiaVblank] & 2) || (vcs->tia[tiaVsync] & 2);
    if (vcs->horizontalClock >= firstPixel) {
        const int x = (int)vcs->horizontalClock - firstPixel;
        if (x == 0 || x == 79)
            vcs->playfieldReflect = (vcs->tia[tiaCtrlpf] & 1) != 0;
        if ((x & 3) == 0)
            vcs->playfieldOn = playfield_pixel(vcs, x);
        if (!blank) {
            const uint8_t color = picture_pixel(vcs, x);
            // The HMOVE bar hides these pixels, but their object overlaps
            // still latch collisions. Kernels can use them to clip at the edge.
            if (vcs->hasSync && !(vcs->hmoveBlank && x < 8)) {
                // Start at the first unblanked scanline and retain any blank lines
                // inside the picture. Shorter frames never expose an older tail.
                if (vcs->captureHeight == 0)
                    vcs->firstPictureLine = vcs->scanlines;
                const unsigned y = vcs->scanlines - vcs->firstPictureLine;
                const unsigned maxHeight = vcs->pal ? vcsMaxHeight : vcsNtscHeight;
                if (y < maxHeight) {
                    if (y >= vcs->captureHeight) {
                        vcs->captureHeight = y + 1;
                        ++vcs->visibleLines;
                    }
                    vcs->pictures[vcs->pictureIndex ^ 1][y * vcsWidth + x] = color & 0xfe;
                }
            }
        }
    }
    if (++vcs->horizontalClock == clocksPerLine) {
        vcs->horizontalClock = 0;
        vcs->waitForScanline = false;
        vcs->hmoveBlank = false;
        vcs->skipPrimaryPlayerCopy[0] = false;
        vcs->skipPrimaryPlayerCopy[1] = false;
        ++vcs->scanlines;
    }
}

static void apply_tia_write(Vcs *vcs, unsigned address, uint8_t value) {
    const uint8_t old = vcs->tia[address];
    vcs->tia[address] = value;
    if (address == tiaVblank) {
        if (value & 0x80)
            vcs->paddleCharge = 0;
        if (!(value & 0x40)) {
            vcs->fireLatched[0] = false;
            vcs->fireLatched[1] = false;
        }
    } else if (address == tiaWsync) {
        // A write at the line boundary has already reached its release point.
        vcs->waitForScanline = vcs->horizontalClock != 0;
    } else if (address == tiaRsync) {
        vcs->horizontalClock = clocksPerLine - 3;
    } else if (address == tiaVsync && (old & 2) == 0 && (value & 2) != 0) {
        if (vcs->hasSync) {
            vcs->linesBetweenSync = vcs->scanlines - vcs->lastSyncLine;
            vcs->renderedLines = vcs->visibleLines;
            if (!vcs->pal && vcs->videoProbeFrames < 32) {
                ++vcs->videoProbeFrames;
                // Look for a sustained PAL-length signal during startup.
                const unsigned lines = vcs->linesBetweenSync;
                vcs->palSignalFrames = lines >= 300 && lines <= 324 ? vcs->palSignalFrames + 1 : 0;
                vcs->pal = vcs->palSignalFrames >= 6;
            }
            // A second sync during PAL vertical blank can complete an empty
            // partial frame. Keep the most recent complete screen in that case.
            if (!vcs->pal || vcs->captureHeight || vcs->linesBetweenSync >= 300) {
                vcs->pictureTop = vcs->captureHeight ? vcs->firstPictureLine - vcs->lastSyncLine : 0;
                vcs->pictureHeight = vcs->captureHeight;
                vcs->pictureIndex ^= 1;
            }
            ++vcs->frames;
        }
        vcs->lastSyncLine = vcs->scanlines;
        vcs->hasSync = true;
        vcs->captureHeight = 0;
        vcs->visibleLines = 0;
        memset(vcs->pictures[vcs->pictureIndex ^ 1], 0, sizeof(vcs->pictures[0]));
    } else if (address >= tiaResp0 && address < tiaResp0 + 5) {
        const unsigned object = address - tiaResp0;
        const int x = (int)vcs->horizontalClock - firstPixel;
        const int offset = object < 2 ? 5 : 4;
        const int blankEnd = vcs->hmoveBlank ? 8 : 0;
        if (object < 2) {
            // In active display, RESP skips the primary decode. A copy
            // already decoded in the preceding four clocks still draws,
            // with its output delay restarted by the strobe.
            const unsigned mode = vcs->tia[tiaNusiz0 + object] & 7;
            const bool copyPending = copy_pixel(vcs->position[object], x + 4, mode, 4,
                                                vcs->skipPrimaryPlayerCopy[object]) >= 0;
            vcs->skipPrimaryPlayerCopy[object] = x >= blankEnd && !copyPending;
        }
        if (x < blankEnd)
            vcs->position[object] = blankEnd + offset - (x >= 5 ? 1 : 2);
        else
            vcs->position[object] = wrap_position(x + offset);
    } else if (address == tiaGrp0) {
        vcs->delayedGraphics[1] = vcs->tia[tiaGrp1];
    } else if (address == tiaGrp1) {
        vcs->delayedGraphics[0] = vcs->tia[tiaGrp0];
        vcs->delayedGraphics[2] = vcs->tia[tiaEnabl];
    } else if (address == tiaHmove) {
        // At clock zero the new scanline clears the blanking extension.
        // A delayed HMOVE arriving on that clock still applies its motion.
        const bool extendBlank = vcs->horizontalClock != 0 && vcs->horizontalClock < firstPixel;
        const bool offsetObjects = extendBlank && !vcs->hmoveBlank;
        if (extendBlank)
            vcs->hmoveBlank = true;
        vcs->motionClock = 0;
        vcs->movingObjects = (1u << 5) - 1;
        if (offsetObjects)
            for (unsigned i = 0; i < 5; ++i)
                vcs->position[i] = wrap_position(vcs->position[i] + 8);
    } else if (address == tiaResmp0 || address == tiaResmp0 + 1) {
        if ((old & 2) && !(value & 2))
            vcs->position[2 + address - tiaResmp0] = wrap_position(vcs->position[address - tiaResmp0] + 4);
    } else if (address == tiaHmclr) {
        memset(vcs->tia + tiaHmp0, 0, 5);
    } else if (address == tiaCxclr) {
        memset(vcs->collisions, 0, sizeof(vcs->collisions));
    }
}

static void tia_write(Vcs *vcs, unsigned address, uint8_t value) {
    // A bus write arrives every three clocks at most. Three slots cover a
    // new write arriving on the same clock that the first HMOVE becomes due.
    static const uint8_t delay[64] = {
        [tiaVblank] = 1, [tiaRefp0] = 1, [tiaRefp0 + 1] = 1,
        [tiaPf0] = 2, [tiaPf1] = 2, [tiaPf2] = 2,
        [tiaGrp0] = 1, [tiaGrp1] = 1, [tiaEnam0] = 1, [tiaEnam0 + 1] = 1, [tiaEnabl] = 1,
        [tiaHmp0] = 2, [tiaHmp0 + 1] = 2, [tiaHmp0 + 2] = 2, [tiaHmp0 + 3] = 2, [tiaHmp0 + 4] = 2,
        [tiaHmove] = 6, [tiaHmclr] = 2,
    };
    if (delay[address] != 0)
        vcs->tiaWrites[vcs->tiaWriteCount++] = (VcsTiaWrite){(uint8_t)address, value, delay[address]};
    else
        apply_tia_write(vcs, address, value);
}
static uint8_t joystick_port(const Vcs *vcs) {
    if (vcs->drivingControllers) {
        static const uint8_t grayCode[] = {3, 1, 0, 2};
        return (uint8_t)(0xcc | (grayCode[vcs->driving[0].phase] << 4) | grayCode[vcs->driving[1].phase]);
    }
    const unsigned directions = vcsUp | vcsDown | vcsLeft | vcsRight;
    const unsigned left = vcs->paddleChargePerCycle
        ? ((vcs->joystick & vcsFire) ? 0x80 : 0)
        : (vcs->joystick & directions) << 4;
    return (uint8_t)~(left | (vcs->joystick2 & directions));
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

static void write_bus(Vcs *vcs, unsigned address, uint8_t data) {
    if (address & 0x1000) {
        const unsigned offset = address & 0xfff;
        if (vcs->mapper == vcsDPC && offset >= 0x40 && offset < 0x80) {
            dpc_write(&vcs->dpc, offset, data);
        } else {
            const CartRamPort port = cart_ram_port(vcs, offset);
            if (port.writable)
                *port.cell = data;
        }
        return;
    }
    if (vcs->mapper == vcs3F && address <= tigervisionHotspot) {
        const unsigned bankCount = (unsigned)(vcs->cartSize / cartHalfSize);
        // The cartridge sees the write too. The TIA still handles its register.
        vcs->bank = data & (bankCount - 1);
    }
    if ((address & 0x0280) == 0x0080)
        vcs->ram[address & 0x7f] = data;
    else if ((address & 0x0294) == 0x0294) {
        const unsigned dividers[] = {1, 8, 64, 1024};
        vcs->timer = data;
        vcs->timerDivider = dividers[address & 3];
        vcs->timerCycles = 1;
        vcs->timerUnderflow = false;
        vcs->timerRunningFast = false;
    } else if ((address & 0x0284) == 0x0280)
        vcs->riotPort[address & 3] = data;
    else if ((address & 0x0080) == 0)
        tia_write(vcs, address & 0x3f, data);
}

static uint8_t supercharger_read(Vcs *vcs, unsigned address) {
    VcsSupercharger *ar = &vcs->supercharger;
    const bool stalled = (vcs->pins & M6502_RDY) != 0;
    if (ar->jumpBytes) {
        // The two operands finish the CPU's JMP even if this load unmapped the BIOS.
        const uint8_t data = (uint8_t)(ar->entry >> (ar->jumpBytes == 2 ? 0 : 8));
        if (!stalled)
            --ar->jumpBytes;
        return data;
    }
    const unsigned bank = vcsSuperchargerBank(ar->config, address);
    if (bank != vcsArBiosBank)
        return ar->ram[bank * vcsArBankSize + (address & (vcsArBankSize - 1))];
    if (ar->config & 1)
        return vcs->dataBus;

    if (address == 0x1ffc || address == 0x1ffe)
        return (uint8_t)vcsArResetEntry;
    if (address == 0x1ffd || address == 0x1fff)
        return vcsArResetEntry >> 8;

    const bool startup = address == (vcsArResetEntry & 0x1fff);
    if (stalled || !(vcs->pins & M6502_SYNC) || (!startup && address != (vcsArLoadEntry & 0x1fff)))
        return vcs->dataBus;

    // The BIOS reads the requested tape number from RIOT $FA. Emulate the
    // fast-load handoff directly, without a copy of the Supercharger BIOS.
    if (!vcsSuperchargerLoad(ar, vcs->cart, vcs->cartSize, startup, startup ? 0 : vcs->ram[0x7a]))
        return vcs->dataBus;
    vcs->ram[0] = ar->config;
    memset(vcs->ram + 1, 0, 0x1d);
    vcs->ram[0x7e] = (uint8_t)ar->entry;
    vcs->ram[0x7f] = (uint8_t)(ar->entry >> 8);

    m6502_set_a(&vcs->cpu, 0x9a);
    m6502_set_x(&vcs->cpu, 0xff);
    m6502_set_y(&vcs->cpu, 0);
    m6502_set_s(&vcs->cpu, 0xff);
    m6502_set_p(&vcs->cpu, M6502_IF | M6502_BF);
    vcs->timer = 0x0a;
    vcs->timerDivider = 64;
    vcs->timerCycles = 31;
    vcs->timerRunningFast = vcs->timerUnderflow = false;

    memset(vcs->tia + tiaNusiz0, 0, tiaResmp0 + 2 - tiaNusiz0);
    memset(vcs->delayedGraphics, 0, sizeof(vcs->delayedGraphics));
    memset(vcs->collisions, 0, sizeof(vcs->collisions));
    vcs->tia[tiaVblank] = 2;
    ar->jumpBytes = 2;
    return 0x4c; // JMP absolute
}

static void cpu_cycle(Vcs *vcs) {
    // m6502_tick consumes the current bus cycle and presents the next one.
    // Advance the beam before sampling this cycle's data, so a TIA write
    // lands at the end of phi2 instead of the start of the next bus access.
    const bool halted = vcs->waitForScanline;
    for (int i = 0; i < 3; ++i)
        color_clock(vcs);
    if (++vcs->audio.cycles == vcsAudioCpuCycles) {
        vcs->audio.cycles = 0;
        vcsAudioTick(&vcs->audio, vcs->tia + tiaAudc0);
    }
    tick_riot(vcs);
    if (vcs->paddleChargePerCycle && !(vcs->tia[tiaVblank] & 0x80) && vcs->paddleCharge < paddleTripCharge)
        vcs->paddleCharge += vcs->paddleChargePerCycle;
    if (vcs->tia[tiaVblank] & 0x40) {
        vcs->fireLatched[0] |= (vcs->joystick & vcsFire) != 0;
        vcs->fireLatched[1] |= (vcs->joystick2 & vcsFire) != 0;
    }
    if (halted)
        vcs->pins |= M6502_RDY;
    else
        vcs->pins &= ~M6502_RDY;

    const unsigned address = M6502_GET_ADDR(vcs->pins) & 0x1fff;
    if (vcs->mapper == vcsDPC) {
        dpc_tick(vcs);
        // The RNG is clocked by cartridge selection, including program fetches.
        if (address & 0x1000)
            dpc_select(&vcs->dpc);
    }
    if (vcs->mapper == vcsAR)
        vcsSuperchargerAccess(&vcs->supercharger, address);
    else if ((address & 0x1000) || vcs->mapper == vcsUA)
        cart_hotspot(vcs, address);
    if ((vcs->pins & M6502_RW) != 0) {
        uint8_t data = vcs->dataBus;
        if (address & 0x1000u)
            data = vcs->mapper == vcsAR ? supercharger_read(vcs, address) : cart_read(vcs, address);
        else if ((address & 0x0280) == 0x0080)
            data = vcs->ram[address & 0x7f];
        else if ((address & 0x0280) == 0x0280) {
            unsigned reg = address & 7;
            if (reg < 4) {
                if (reg & 1)
                    data = vcs->riotPort[reg];
                else {
                    uint8_t input = reg == 0 ? joystick_port(vcs) : (0x37 | vcs->consoleSwitches);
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
            const unsigned reg = address & 0x0f;
            if (reg < 8)
                data = (data & 0x3f) | vcs->collisions[reg];
            else if (reg == tiaInpt0 && vcs->paddleChargePerCycle)
                data = (data & 0x7f) | (vcs->paddleCharge >= paddleTripCharge ? 0x80 : 0);
            else if (reg == tiaInpt4 && vcs->paddleChargePerCycle)
                data |= 0x80; // Paddle Fire is routed to SWCHA, not INPT4.
            else if (reg == tiaInpt4 || reg == tiaInpt4 + 1) {
                const unsigned player = reg - tiaInpt4;
                const unsigned keys = player == 0 ? vcs->joystick : vcs->joystick2;
                data = (data & 0x7f) | (((keys & vcsFire) || vcs->fireLatched[player]) ? 0 : 0x80);
            }
        }
        vcs->dataBus = data;
        M6502_SET_DATA(vcs->pins, data);
    } else {
        const uint8_t data = M6502_GET_DATA(vcs->pins);
        vcs->dataBus = data;
        write_bus(vcs, address, data);
    }

    if (vcs->mapper == vcsFE) {
        // The stack-page hotspot latches D5 from the following bus cycle.
        if (vcs->feArmed) {
            vcs->bank = (vcs->dataBus & 0x20) == 0;
            vcs->feArmed = false;
        } else {
            vcs->feArmed = address == 0x01fe;
        }
    }

    vcs->pins = m6502_tick(&vcs->cpu, vcs->pins);
}

void vcsSetPaddlePosition(Vcs *vcs, unsigned position) {
    if (position > vcsPaddleMaxPosition)
        position = vcsPaddleMaxPosition;
    // For a fixed resistance, the time to reach the trip voltage is proportional to resistance.
    // Accumulate that fraction across changes of position until VBLANK dumps the capacitor.
    const unsigned cycles = paddleMinCycles + (paddleMaxCycles - paddleMinCycles) * position / vcsPaddleMaxPosition;
    vcs->paddleChargePerCycle = (paddleTripCharge + cycles - 1) / cycles;
}

void vcsUpdateDriving(Vcs *vcs, unsigned leftController) {
    if (!vcs->drivingControllers)
        return;

    // Step on the first update of a turn, then once per four host frames.
    // Keep the last phase when stopped so the cartridge sees no extra step.
    const unsigned inputs[] = {leftController, vcs->joystick2};
    for (unsigned port = 0; port < 2; ++port) {
        VcsDrivingController *controller = &vcs->driving[port];
        const int direction = ((inputs[port] & vcsRight) != 0) - ((inputs[port] & vcsLeft) != 0);
        if (direction != controller->direction) {
            controller->direction = (int8_t)direction;
            controller->repeat = 0;
        }
        if (!direction)
            continue;
        if (!controller->repeat)
            controller->phase = (uint8_t)((controller->phase + (direction > 0 ? 1 : 3)) & 3);
        controller->repeat = (uint8_t)((controller->repeat + 1) % 4);
    }
}

void vcsReset(Vcs *vcs, const uint8_t *cart4k) {
    vcsResetCart(vcs, cart4k, vcsFlat4K);
}

void vcsResetCart(Vcs *vcs, const uint8_t *rom, VcsMapper mapper) {
    vcsResetCartImage(vcs, rom, vcsMapperSize(mapper), mapper);
}

void vcsResetCartImage(Vcs *vcs, const uint8_t *rom, size_t size, VcsMapper mapper) {
    vcsResetCartGame(vcs, rom, size, mapper, 0);
}

void vcsResetCartGame(Vcs *vcs, const uint8_t *rom, size_t size, VcsMapper mapper, unsigned game) {
    const m6502_desc_t config = {0};
    memset(vcs, 0, sizeof(*vcs));
    vcs->cart = rom;
    vcs->cartSize = size;
    vcs->cartOffset = (game % vcsMulticartGameCount(mapper)) * cart_game_size(mapper);
    vcs->mapper = mapper;
    vcs->bank = startup_bank(rom, size, mapper);
    vcs->cartSegments[0] = 4;
    vcs->cartSegments[1] = 5;
    vcs->cartSegments[2] = 6;
    vcs->dpc.random = 1;
    vcs->consoleSwitches = vcsColor;
    // The RIOT timer runs at power-on, before the first software timer write.
    vcs->timerCycles = vcs->timerDivider = 1024;
    vcs->pins = m6502_init(&vcs->cpu, &config);
    vcs->tia[tiaVblank] = 2;
}

static void begin_audio_block(Vcs *vcs, unsigned joystick) {
    vcs->joystick = joystick;
    vcs->audio.count = 0;
    vcs->audio.startLevel = vcs->audio.level;
}

bool vcsFrame(Vcs *vcs, unsigned joystick) {
    const unsigned before = vcs->frames;
    begin_audio_block(vcs, joystick);
    // Bound the work even if a cartridge fails to drive the vertical signals.
    for (int cycle = 0; cycle < 2 * cyclesPerNtscFrame && vcs->frames == before &&
                        !vcs->supercharger.loadFailed; ++cycle)
        cpu_cycle(vcs);
    return vcs->frames != before;
}

bool vcsRunCycles(Vcs *vcs, unsigned joystick, unsigned cycles) {
    const unsigned before = vcs->frames;
    begin_audio_block(vcs, joystick);
    for (unsigned cycle = 0; cycle < cycles && !vcs->supercharger.loadFailed; ++cycle)
        cpu_cycle(vcs);
    return vcs->frames != before;
}

const uint8_t *vcsPicture(const Vcs *vcs) {
    return vcs->pictures[vcs->pictureIndex];
}
