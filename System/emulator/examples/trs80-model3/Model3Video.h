#pragma once

#include "Model3.h"

constexpr int model3CanvasWidth = 640;
constexpr int model3CanvasHeight = 480;
constexpr int model3CanvasLeft = 64;
constexpr int model3CanvasTop = 48;
constexpr uint32_t model3Ink = 0xff84e69a;
constexpr uint32_t model3Paper = 0xff10140b;

void model3TextPixels(const uint8_t *text, void *pixels, int pitch);
void model3Pixels(const Model3 &machine, void *pixels, int pitch);
