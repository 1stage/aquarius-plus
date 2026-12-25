#pragma once

#include "Vcs.h"

constexpr int vcsCanvasWidth = 640;
constexpr int vcsCanvasHeight = 480;

void resetJoystickCart(Vcs &vcs);
void vcsPixels(const Vcs &vcs, void *buffer, int pitch);
