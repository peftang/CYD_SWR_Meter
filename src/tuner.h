// tuner.h  -  L-network tuner: 7 L + 7 C relays + C-bank side relay on an MCP23017
//   Runs inside the SWR task, which owns I2C (ADS1115 and MCP23017 share the bus).
//   Tune = 1) scan the stored memories, 2) logarithmic L x C grid (TUNE_GRID) on both
//   C-bank sides, 3) pattern search (8 neighbours, step 50 % -> 1) from the best grid
//   points, max TUNE_MAX_STEPS steps, then the result is re-measured.
//   Status goes to the UI on qTune.
#pragma once
#include "config.h"
#if FEATURE_TUNER

#include <Arduino.h>
#include <Preferences.h>
#include "tune_types.h"
#include "swr_calc.h"

class Meter;

class Tuner {
  public:
    void  begin(Meter* m);                      // after Wire.begin(); restores relays after deep sleep
    void  tune();                               // blocking, called from the SWR task loop
    bool  busy() const { return _busy; }
    void  abort() { _abort = true; }
    void  manual(int dL, int dC, bool toggleAnt);
    void  bypass();
    void  memSelect(int delta);
    void  memStore(float swr);
    void  memRecall();
    void  memClear();
    void  memClearAll();
    void  prepareSleep();                       // save state in RTC RAM, release all relays
    float simGamma() const;                     // simulated reflection when no ADS1115 is present

  private:
    Meter*      _m = nullptr;
    Preferences _prefs;
    TuneMem     _mem[TUNE_MEM_COUNT];
    LcSet       _cur = {0, 0, 0};
    LcSet       _start = {0, 0, 0};
    bool        _hwOk = false;
    bool        _busy = false;
    volatile bool _abort = false;
    bool        _sleeping = false;
    TuneStatus  _st = {};
    uint32_t    _lastPub = 0;
    uint16_t    _searchSteps = 0;               // grid + search steps in this tune
    struct Cand { float swr; LcSet s; uint8_t il, ic; };   // grid result, il/ic = grid index
    Cand        _cand[TUNE_MAX_CAND];
    int         _nCand = 0;

    void writeRelays(const LcSet& s);
    void writeRaw(uint16_t bits);
    bool canSwitch();
    bool apply(const LcSet& s);
    TuneState tryLc(const LcSet& s, float& swr);
    TuneState scanMemories(LcSet& best, float& bestSwr);
    TuneState scanGrid();
    TuneState searchFrom(LcSet& p, float& pSwr);
    TuneState searchStarts(LcSet& best, float& bestSwr);
    void autoStore(const LcSet& s, float swr);
    void loadMem();
    void saveMem();
    int  memUsed() const;
    void msg(const char* fmt, ...);
    void publish(bool force);
};

#endif // FEATURE_TUNER
