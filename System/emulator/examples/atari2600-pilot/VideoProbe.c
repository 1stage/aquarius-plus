#include "Vcs.h"
#include "joystick_cart.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test(bool passed, const char *name) {
    if (!passed) {
        fprintf(stderr, "FAIL: %s\n", name);
        exit(EXIT_FAILURE);
    }
    printf("PASS: %s\n", name);
}

static uint8_t pixel(const Vcs *vcs, unsigned x, unsigned y) {
    return vcsPicture(vcs)[y * vcsWidth + x];
}

int main(void) {
    Vcs vcs;
    vcsReset(&vcs, joystickCart);
    bool booted = vcsFrame(&vcs, 0) && vcsFrame(&vcs, 0);
    if (!booted || vcs.renderedLines != 192 || vcs.linesBetweenSync != 262)
        fprintf(stderr, "Frame count %u, visible lines %u, sync interval %u.\n",
                vcs.frames, vcs.renderedLines, vcs.linesBetweenSync);
    test(booted && vcs.renderedLines == 192 && vcs.pictureHeight == 192 && vcs.linesBetweenSync == 262,
         "the guest produced 192 visible lines in a 262-line NTSC frame");
    test(pixel(&vcs, 32, 72) == 0x3e && pixel(&vcs, 124, 79) == 0x3e &&
         pixel(&vcs, 31, 72) == 0x82 && pixel(&vcs, 32, 80) == 0x82,
         "the TIA playfield rendered the mirrored four-clock markers");

    uint8_t bootPicture[vcsWidth * 192];
    memcpy(bootPicture, vcsPicture(&vcs), sizeof(bootPicture));
    test(vcsFrame(&vcs, vcsRight | vcsDown | vcsFire) && pixel(&vcs, 36, 74) == 0xae &&
         pixel(&vcs, 120, 81) == 0xae && pixel(&vcs, 32, 72) == 0x82 && vcs.linesBetweenSync == 262,
         "right, down, and fire moved and recolored the guest-drawn markers without changing frame timing");
    test(vcsFrame(&vcs, vcsLeft | vcsUp) && !memcmp(bootPicture, vcsPicture(&vcs), sizeof(bootPicture)),
         "left and up returned the display to its original position");

    for (unsigned i = 0; i < 24; ++i) {
        if (!vcsFrame(&vcs, vcsRight | vcsUp))
            return EXIT_FAILURE;
    }
    test(pixel(&vcs, 76, 24) == 0x3e && pixel(&vcs, 83, 24) == 0x3e && vcs.linesBetweenSync == 262,
         "holding right stopped at the playfield edge with the expected frame length");

    vcsReset(&vcs, joystickCart);
    test(vcsFrame(&vcs, 0) && vcsFrame(&vcs, 0) && !memcmp(bootPicture, vcsPicture(&vcs), sizeof(bootPicture)),
         "reset booted the original cartridge picture again");
    return EXIT_SUCCESS;
}
