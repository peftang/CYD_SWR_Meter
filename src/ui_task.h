// ui_task.h  -  UI task: display, touch, LEDs, backlight, settings (NVS)
//   Owner of SPI (TFT + touch), the LEDs, the backlight and NVS. Runs on UI_CORE.
//   Reads qResults, qNetStatus, qUiEvent. Sends to qSwrCtrl and qComms.
#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#if !CROW_PANEL
#include <TFT_eTouch.h>
#endif
#include "config.h"
#include "ipc.h"
#include "ui.h"

class UiTask {
  public:
    UiTask();
    void run();                                 // task body, never returns

  private:
#if CROW_PANEL
    TFT_eSPI             _tftDev;               // never initialised, only the parent of the canvas
    TFT_eSprite          _tft{&_tftDev};        // 320x240 canvas in PSRAM, shown 2x on the panel
#else
    TFT_eSPI             _tft;
    SPIClass             _hspi{HSPI};
    TFT_eTouch<TFT_eSPI> _touch;
#endif
    Ui                   _ui;
    Preferences          _prefs;

    Detector  _det = DET_RMS;
    Screen    _mainView = SCR_METER;
    float     _cal[BAND_COUNT][2] = { {1.0f, 1.0f}, {1.0f, 1.0f} };   // [band][FWD, REF], UI copy
    float     _menuCal[BAND_COUNT][2];         // values when MENU was opened (BACK restores them)
    uint8_t   _calBand = BAND_HF;              // band shown / calibrated (fixed while in MENU)
    bool      _penDown = false;
    bool      _backlightOn = true;
    uint32_t  _lastActivity = 0;
    uint32_t  _lastFrame = 0;
    uint32_t  _lastSeq = 0;
    Results   _res = {};
    NetStatus _net = {false, false, 0, 0};
    TuneStatus _tune = {};
    uint8_t   _tuneMsgSeq = 0;
    uint32_t  _clrAllArmed = 0;                 // CLEAR ALL needs a second tap within 3 s

    void initHardware();
    void bootScreen();
    void loadSettings();
    void saveSettings();
    void sendCal();
    void sendTune(SwrCtrlType t, int8_t a = 0, int8_t b = 0, int8_t c = 0);
    void sendComms(CommsMsgType t, uint8_t v);
    void backlight(bool on);
    void setLeds();
    void pollTouch();
    void pollEvents();
    void handleAction(UiAction a);
    void frame();
    void deepSleep();                           // FEATURE_DEEP_SLEEP: never returns
};

void uiTask(void* ui);                          // FreeRTOS entry, param = UiTask*


