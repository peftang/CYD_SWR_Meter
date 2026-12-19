// ui.h  -  touch UI for 320x240 CYD
#ifndef _UI_h
#define _UI_h

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "config.h"
#include "swr_calc.h"
#include "tune_types.h"

enum Screen : uint8_t { SCR_METER = 0, SCR_TABLE, SCR_MENU, SCR_TUNE, SCR_CROSS };

// Touch actions returned to main.cpp
enum UiAction : uint8_t {
    ACT_NONE = 0,
    ACT_DET,            // cycle RMS -> PEAK -> AVG
    ACT_VIEW,           // meter <-> table
    ACT_TUNE,           // MQTT ANT1000/tune
    ACT_BYPASS,         // MQTT ANT1000/bypass
    ACT_MENU,           // open setup menu
    ACT_ON,             // MQTT ANT1000/on
    ACT_OFF,            // MQTT ANT1000/off
    ACT_CALF_DN, ACT_CALF_UP,
    ACT_CALR_DN, ACT_CALR_UP,
    ACT_PEAK_RST,
    ACT_SAVE,           // save cal + settings, back
    ACT_BACK,           // back without saving
    ACT_SLEEP,          // deep sleep now (FEATURE_DEEP_SLEEP)
    // TUNE screen (FEATURE_TUNER)
    ACT_L_DN8, ACT_L_DN1, ACT_L_UP1, ACT_L_UP8,
    ACT_C_DN8, ACT_C_DN1, ACT_C_UP1, ACT_C_UP8,
    ACT_SIDE,           // C bank TX side <-> antenna side
    ACT_MEM_PREV, ACT_MEM_NEXT,
    ACT_MEM_RCL, ACT_MEM_STO, ACT_MEM_CLR, ACT_MEM_CLRALL
};

struct Button {
    int16_t x, y, w, h;
    const char* label;
    UiAction act;
    uint16_t color;
};

struct UiStatus {                   // everything the UI shows besides measurements
    bool wifi, mqtt, adc;
    IPAddress ip;
    float calF, calR;
    uint32_t published;
    uint32_t samples;
    float    rate;                  // ADC sample pairs per second
    uint8_t  band;                  // BAND_HF / BAND_VHF, shown in the upper-left corner
    TuneStatus tune;                // tuner (FEATURE_TUNER)
};

class Ui {
  public:
    explicit Ui(TFT_eSPI& tft) : _tft(tft) {}
    void begin();
    void setScreen(Screen s);
    Screen screen() const { return _screen; }
    void setDetector(Detector d) { _det = d; _dirty = true; }
    void update(const Results& r, const UiStatus& st);  // redraw dynamic parts (~10 Hz)
    UiAction hitTest(int16_t x, int16_t y);             // touch -> action (with visual feedback)
    void flash(const char* msg, uint16_t color);        // short message in header
    void (*present)() = nullptr;                // off-screen canvas (CrowPanel): show it now

  private:
    TFT_eSPI& _tft;
    Screen   _screen = SCR_METER;
    Detector _det = DET_RMS;
    bool     _dirty = true;                 // full redraw needed
    const Button* _btn = nullptr;
    int      _nBtn = 0;

    // bar state to avoid flicker
    int16_t  _barLen[3] = {-1, -1, -1};
    int16_t  _pkMark[3] = {-1, -1, -1};
    char     _valText[3][12] = {{0}};       // last value text per meter row
    uint16_t _valColor[3] = {0, 0, 0};
    float    _scaleFs[2] = {-1, -1};        // last drawn FWD / REF full scale
    float    _range[2] = {10, 10};          // FWD / REF autorange (W)
    uint32_t _rangeTime[2] = {0, 0};
    uint32_t _flashUntil = 0;
    bool     _lastWifi = false, _lastMqtt = false;
    uint8_t  _lastBand = 0xFF;                  // band label drawn in the header
    TFT_eSprite* _spr = nullptr;            // CROSS screen buffer (only while shown)
    float    _ndF = 0, _ndR = 0;            // CROSS needle deflection, damped

    void drawStatic();
    void drawHeader(const UiStatus& st, bool force);
    void drawButtons();
    void drawButton(const Button& b, bool pressed);
    void drawMeter(const Results& r);
    void drawTable(const Results& r);
    void drawMenu(const Results& r, const UiStatus& st);
    void drawTune(const Results& r, const UiStatus& st);
    void drawCross(const Results& r);           // cross-needle meter
    void crossBegin();                          // allocate the sprite
    void crossEnd();                            // free it
#if CROW_PANEL
    void drawCrossNative(TFT_eSprite& sp, const Reading& s, float fs, float fsR);   // full panel resolution
#endif
    void drawBar(int idx, int16_t y, float frac, float pkFrac, uint16_t color);
    void drawValue(int idx, int16_t y, const char* text, uint16_t color, uint8_t font);
    void drawPowerScale(int idx, int16_t y, float fs);
    float autorange(int idx, float value);
    void fmtPower(char* buf, size_t n, float w);
    void fmtNum(char* buf, size_t n, float w);
    void fmtSwr(char* buf, size_t n, float s);
    uint16_t swrColor(float s);
};

#endif
