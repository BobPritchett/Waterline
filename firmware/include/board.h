#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>

#include "gesture.h"
extern LGFX_Sprite canvas;
bool startBoard();
Input readBoard();
void showBoard(const uint32_t* colors, int test=-1);
void label(const char* text, int y, uint32_t color=0xffffff, int size=1);
