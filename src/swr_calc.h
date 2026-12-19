// swr_calc.h  -  pure math, no Arduino dependencies (unit-testable on a PC)
#pragma once

#include <stdint.h>
#include <math.h>

enum Detector : uint8_t { DET_RMS = 0, DET_PEAK = 1, DET_AVG = 2, DET_INST = 3, DET_COUNT = 4 };

static const char* const DET_NAME[DET_COUNT] = { "RMS", "PEAK", "AVG", "INST" };

struct Reading {                    // one detector result
    float fwd;                      // forward power  W
    float ref;                      // reflected power W
    float swr;                      // 0.0 = no carrier, else 1.0 .. SWR_MAX
};

// Band = which bridge the reading comes from: HF on A0/A1, VHF/UHF on A2/A3
enum Band : uint8_t { BAND_HF = 0, BAND_VHF = 1, BAND_COUNT = 2 };
static const char* const BAND_NAME[BAND_COUNT] = { "HF", "VHF/UHF" };   // display
static const char* const BAND_KEY[BAND_COUNT]  = { "HF", "VHF" };       // MQTT "band"

struct Results {
    Reading det[DET_COUNT];         // RMS, PEAK, AVG, INST
    uint16_t adcFwd;                // latest raw counts
    uint16_t adcRef;
    uint32_t samples;               // total samples taken
    uint32_t seq;                   // increments on every new result
    float    rate;                  // sample pairs per second
    float    calF, calR;            // calibration in use
    bool     carrier;               // forward power above threshold
    bool     adcOk;                 // ADS1115 present (false = simulated data)
    uint8_t  band;                  // Band: which bridge (HF has priority)
};

// Bridge voltages -> power:  P = V^2 * k   
inline float swrPower(float v, float k) { return v * v * k; }

// SWR from forward / reflected power.  0 = no carrier.
inline float swrFromPower(float pf, float pr, float minFwd, float swrMax) {
    if (pf < minFwd) return 0.0f;
    if (pr <= 0.0f)  return 1.0f;
    if (pr >= pf)    return swrMax;
    float g = sqrtf(pr / pf);                   // |reflection coefficient|
    float s = (1.0f + g) / (1.0f - g);
    if (s > swrMax) s = swrMax;
    if (s < 1.0f)   s = 1.0f;
    return s;
}

// Instantaneous reading from one FWD/REF sample pair (both read back to back)
inline Reading swrInstant(uint16_t f, uint16_t r, float lsb, float calF, float calR,
                          float k, float minFwd, float swrMax) {
    Reading o;
    o.fwd = swrPower(f * lsb * calF, k);
    o.ref = swrPower(r * lsb * calR, k);
    o.swr = swrFromPower(o.fwd, o.ref, minFwd, swrMax);
    return o;
}

// Compute RMS / PEAK / AVG / INST over a window of raw ADC counts.
//   vf/vr  : forward / reflected counts, n samples, vf[n-1]/vr[n-1] = newest
//   lsb    : volts per count, calF/calR : calibration factors (multiply voltage)
// AVG  = power from the mean detector voltage  (average-reading meter)
// RMS  = power from the RMS detector voltage   (true average power of the envelope)
// PEAK = power from the highest envelope sample (PEP); SWR uses ref at the same instant
// INST = power and SWR from the newest FWD/REF pair only (no window, no hold)
inline void swrComputeWindow(const uint16_t* vf, const uint16_t* vr, int n,
                             float lsb, float calF, float calR, float k,
                             float minFwd, float swrMax, Reading out[DET_COUNT]) {
    if (n <= 0) { for (int d = 0; d < DET_COUNT; d++) out[d] = {0, 0, 0}; return; }
    double sf = 0, sr = 0, qf = 0, qr = 0;
    uint16_t pkF = 0, pkRatSameF = 0, pkR = 0;
    for (int i = 0; i < n; i++) {
        double f = vf[i], r = vr[i];
        sf += f; sr += r; qf += f * f; qr += r * r;
        if (vf[i] > pkF) { pkF = vf[i]; pkRatSameF = vr[i]; }
        if (vr[i] > pkR) pkR = vr[i];
    }
    float lf = lsb * calF, lr = lsb * calR;

    float avgF = (float)(sf / n) * lf,       avgR = (float)(sr / n) * lr;
    float rmsF = (float)sqrt(qf / n) * lf,   rmsR = (float)sqrt(qr / n) * lr;

    out[DET_AVG].fwd = swrPower(avgF, k);
    out[DET_AVG].ref = swrPower(avgR, k);
    out[DET_AVG].swr = swrFromPower(out[DET_AVG].fwd, out[DET_AVG].ref, minFwd, swrMax);

    out[DET_RMS].fwd = swrPower(rmsF, k);
    out[DET_RMS].ref = swrPower(rmsR, k);
    out[DET_RMS].swr = swrFromPower(out[DET_RMS].fwd, out[DET_RMS].ref, minFwd, swrMax);

    out[DET_PEAK].fwd = swrPower(pkF * lf, k);
    out[DET_PEAK].ref = swrPower(pkR * lr, k);
    out[DET_PEAK].swr = swrFromPower(out[DET_PEAK].fwd, swrPower(pkRatSameF * lr, k), minFwd, swrMax);

    out[DET_INST] = swrInstant(vf[n - 1], vr[n - 1], lsb, calF, calR, k, minFwd, swrMax);
}


