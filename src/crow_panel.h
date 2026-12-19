// crow_panel.h  -  Elecrow CrowPanel ESP32 5.0" HMI (DIS07050H): 800x480 RGB panel + GT911 touch
//   The UI is unchanged: it draws its 320x240 screens with TFT_eSPI into an off-screen
//   canvas sprite in PSRAM. crowFlush() copies the rows that changed since the last
//   flush to the panel framebuffer at 2x size (640x480), centred (80 px black margins).
//   crowTouch() reads the GT911 and maps the point back to 320x240 UI coordinates.
//   Panel pins, timing and the bounce buffer come from ESP32_PwrMon_CrowPanel5 (proven).
#pragma once
#include "config.h"
#if CROW_PANEL
#include <TFT_eSPI.h>

bool crowBegin(TFT_eSprite& canvas);        // panel + backlight + canvas sprite (call once, UI task)
void crowFlush();                           // copy changed canvas rows to the panel (2x)
void crowTouchBegin();                      // GT911 on I2C
bool crowTouch(int16_t& x, int16_t& y);     // true while touched; x, y in 320x240 UI coordinates

// Native (full-resolution) drawing for part of the screen, e.g. the CROSS meter:
//   crowNativeBand(y0, y1): canvas rows y0..y1-1 are drawn natively, crowFlush() skips them.
//                           crowNativeBand(0, 0) ends it; those rows are copied from the canvas again.
//   crowPushNative():       copy a w x h sprite 1:1 to panel position (px, py), changed rows only.
void crowNativeBand(int y0, int y1);
void crowPushNative(TFT_eSprite& spr, int px, int py, int w, int h);

#endif
