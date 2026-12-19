// meter.h  -  SWR task: ADS1115 sampling + RMS / PEAK / AVG detectors
//   Owner of the I2C bus. Runs on SWR_CORE. Publishes Results to qResults,
//   receives calibration / peak reset on qSwrCtrl.

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include "config.h"
#include "swr_calc.h"
#include "ipc.h"
#include "tuner.h"

class Meter {
  public:
    bool begin();                               // init I2C + ADS1115 (call before the task starts)
    void run();                                 // task body, never returns
    bool adcOk() const { return _adcOk; }
    bool measure(Reading& out, int pairs = TUNE_AVG_PAIRS);   // tuner: average of n ADC pairs
    float fwdNow() const { return _lastFwd; }   // latest PEAK forward power (hot-switch check)

  private:
    Adafruit_ADS1115 _ads;
    bool        _adcOk = false;
    float       _cal[BAND_COUNT][2] = { {1.0f, 1.0f}, {1.0f, 1.0f} };   // [band][0 = FWD, 1 = REF]
    uint8_t     _band = BAND_HF;            // bridge being sampled
    uint8_t     _vhfSeen = 0;               // VHF/UHF signal seen on this many checks in a row
    float       _winPeakFwd = 0;            // forward PEAK of the current window, no hold

    uint16_t    _bufF[WINDOW_SAMPLES] = {0};
    uint16_t    _bufR[WINDOW_SAMPLES] = {0};
    int         _ix = 0;
    int         _filled = 0;
    uint32_t    _samples = 0;
    uint32_t    _seq = 0;

    Reading     _peakHold = {0, 0, 0};
    uint32_t    _peakTime = 0;
    uint32_t    _rateT0 = 0, _rateN0 = 0;
    float       _rate = 0;
    int         _since = 0;
    float       _lastFwd = 0, _lastSwr = 0;
    bool        _tuneReq = false;
#if FEATURE_TUNER
    Tuner       _tuner;
#endif

    bool readChannel(uint16_t mux, uint16_t& value);   // non-blocking conversion, sleeps while ADC works
    void readPair(uint16_t& fwd, uint16_t& ref);
    void sample(uint16_t& f, uint16_t& r);      // one pair into the window, publish when due
    void handleCtrl();
    void publish(uint16_t lastF, uint16_t lastR);
    void bandCheck();                           // FEATURE_VHF: probe the other bridge, switch band
    void switchBand(uint8_t b);
    float calF() const { return _cal[_band][0]; }
    float calR() const { return _cal[_band][1]; }
    float pwrK() const { return _band == BAND_VHF ? PWR_K_VHF : PWR_K; }
};

void swrTask(void* meter);                      // FreeRTOS entry, param = Meter*


