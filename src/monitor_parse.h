// monitor_parse.h  -  monitor build: JSON from AT1000/swr -> Results
//   No Arduino dependency apart from ArduinoJson, so it can be tested on a PC.
//   Accepts two formats on the same topic:
//   1) this SWR meter:  {"msgtype":1,"pwr":..,"swr":..,"src":"SWR",
//                        "rms":{"fpwr","rpwr","swr"},"peak":{..},"avg":{..},"inst":{..},
//                        "adc_fwd":..,"adc_ref":..}         -> all four detectors
//   2) ANT_tuner:       {"msgtype":1,"pwr":<W>,"swr":<swr>,"L":..,"C":..}
//                                                           -> pwr/swr for every detector
#pragma once
#include <ArduinoJson.h>
#include <string.h>
#include "swr_calc.h"
#include "config.h"

// Fills the measurement part of r (det[], adcFwd/Ref, carrier, calF/R).
// seq, samples, rate and adcOk are set by the caller. Returns false if the
// message is not valid JSON or not a measurement (msgtype != 1).
inline bool monitorParse(const uint8_t* payload, size_t len, Results& r) {
    JsonDocument doc;
    if (deserializeJson(doc, payload, len)) return false;
    if ((doc["msgtype"] | 0) != 1) return false;
    static const char* const KEY[DET_COUNT] = { "rms", "peak", "avg", "inst" };
    if (doc["rms"].is<JsonObject>()) {
        for (int d = 0; d < DET_COUNT; d++) {
            JsonObject o = doc[KEY[d]];
            r.det[d].fwd = o["fpwr"] | 0.0f;
            r.det[d].ref = o["rpwr"] | 0.0f;
            r.det[d].swr = o["swr"]  | 0.0f;
        }
        r.adcFwd = doc["adc_fwd"] | 0;
        r.adcRef = doc["adc_ref"] | 0;
    } else if (!doc["pwr"].isNull()) {
        float fwd = doc["pwr"] | 0.0f;
        float swr = doc["swr"] | 0.0f;
        float g = swr > 1.0f ? (swr - 1.0f) / (swr + 1.0f) : 0.0f;
        Reading x;
        x.fwd = fwd;
        x.ref = fwd * g * g;
        x.swr = fwd >= MIN_FWD_W ? (swr < 1.0f ? 1.0f : swr) : 0.0f;
        for (int d = 0; d < DET_COUNT; d++) r.det[d] = x;
        r.adcFwd = r.adcRef = 0;
    } else {
        return false;
    }
    const char* band = doc["band"] | "HF";     // missing (older meter, ANT_tuner) = HF
    r.band = strcmp(band, BAND_KEY[BAND_VHF]) == 0 ? BAND_VHF : BAND_HF;
    r.carrier = r.det[DET_PEAK].fwd >= MIN_FWD_W;
    r.calF = r.calR = 1.0f;                     // calibration is applied at the source
    return true;
}
