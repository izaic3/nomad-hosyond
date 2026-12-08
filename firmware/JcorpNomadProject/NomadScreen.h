#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include "NomadBoard.h"

constexpr int SCREEN_W = NomadBoard::kPanelWidth;
constexpr int SCREEN_H = NomadBoard::kPanelHeight;

void screenBegin();
void screenFlip(bool upsideDown);
void screenBacklight(uint8_t percent);

extern volatile uint32_t g_lcdFlushes;
