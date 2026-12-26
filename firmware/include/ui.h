#pragma once

#include <LovyanGFX.hpp>
#include "model.h"
extern int uiFailureLine;
bool uiTests(LGFX_Sprite& s);
void drawDevicePage(LGFX_Sprite& s, const DeviceHealth& device);
void drawAboutPage(LGFX_Sprite& s, int section);
void drawVideoPage(LGFX_Sprite& s);
void drawHelpPreview(LGFX_Sprite& s,const Model& m);
void drawWarmupPreview(LGFX_Sprite& s);

// A negative x means no tap. The view has read-only access to the live model.
void drawUI(LGFX_Sprite& s, const Model& model, int turn, bool push,
            int x, int y, uint32_t ms, UiOutput& out);
