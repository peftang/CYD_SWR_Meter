// tune_types.h  -  tuner data shared by SWR (owner), UI and COMMS tasks
#pragma once
#include <stdint.h>
#include "config.h"

enum TuneState : uint8_t {
    TS_IDLE = 0, TS_MEMSCAN, TS_COARSE, TS_FINE,          // MEMSCAN..FINE = tuning in progress (COARSE = log grid, FINE = pattern search)
    TS_DONE, TS_FAILED, TS_ABORTED, TS_NO_RF, TS_HI_PWR, TS_COUNT
};
static const char* const TUNE_STATE_NAME[TS_COUNT] = {
    "IDLE", "MEM SCAN", "GRID", "SEARCH", "DONE", "FAILED", "ABORTED", "NO RF", "HIGH PWR" };
inline bool tuneBusy(TuneState s) { return s == TS_MEMSCAN || s == TS_COARSE || s == TS_FINE; }

// L and C are 7-bit numbers: bit i = 1 means component i is IN the network
// (the relay polarity is handled in tuner.cpp). ant: 0 = C bank on TX side, 1 = antenna side.
struct LcSet { uint8_t L, C, ant; };

#define TMEM_VALID  0x80
#define TMEM_ANT    0x01
struct TuneMem { uint8_t L, C, flags, swr10; };       // swr10 = SWR*10 when stored (0 = unknown)

struct TuneStatus {
    TuneState state;
    LcSet     cur;                  // relays now
    bool      hwOk;                 // MCP23017 found
    uint16_t  step, steps;          // progress of the current phase
    float     swrStart, swrBest, swrNow;
    uint32_t  timeMs;               // duration of the last tune
    uint8_t   memSel;               // selected memory slot (0 .. TUNE_MEM_COUNT-1)
    TuneMem   memSelEntry;
    uint8_t   memUsed;
    int8_t    memHit;               // slot that gave the last result, -1 = algorithm
    uint8_t   msgSeq;               // increments when msg changes (UI flashes it)
    char      msg[24];
    uint32_t  seq;
};

// Component values from config.h (same values as ANT_tuner)
inline float tuneL_uH(uint8_t L) {
    static const uint16_t nh[7] = TUNE_L_NH;
    uint32_t s = 0; for (int i = 0; i < 7; i++) if (L & (1 << i)) s += nh[i];
    return s / 1000.0f;
}
inline uint16_t tuneC_pF(uint8_t C) {
    static const uint16_t pf[7] = TUNE_C_PF;
    uint16_t s = 0; for (int i = 0; i < 7; i++) if (C & (1 << i)) s += pf[i];
    return s;
}
