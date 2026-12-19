// meter.cpp  -  SWR task
#include "meter.h"
#include "i2c_lock.h"

// ADS1115 single-ended input -> MUX setting
static uint16_t muxFor(uint8_t ch) {
    switch (ch) {
        case 0:  return ADS1X15_REG_CONFIG_MUX_SINGLE_0;
        case 1:  return ADS1X15_REG_CONFIG_MUX_SINGLE_1;
        case 2:  return ADS1X15_REG_CONFIG_MUX_SINGLE_2;
        default: return ADS1X15_REG_CONFIG_MUX_SINGLE_3;
    }
}
static const uint8_t CH_REF[BAND_COUNT] = { ADC_CH_REF, ADC_CH_REF2 };
static const uint8_t CH_FWD[BAND_COUNT] = { ADC_CH_FWD, ADC_CH_FWD2 };

bool Meter::begin() {
    {
        I2cLock lock;
        Wire.begin(SDA_PIN, SCL_PIN, I2C_CLOCK_HZ);
        _adcOk = _ads.begin(ADS_ADDR, &Wire);
    }
    if (_adcOk) {
        I2cLock lock;
        _ads.setGain(GAIN_TWOTHIRDS);           // +-6.144 V, 0.1875 mV/bit (same as tuner)
        _ads.setDataRate(RATE_ADS1115_860SPS);  // ~1.2 ms per conversion
        log_i("ADS1115 found at 0x%02X", ADS_ADDR);
    } else {
        log_w("ADS1115 NOT found at 0x%02X - simulation mode", ADS_ADDR);
    }
#if FEATURE_TUNER
    _tuner.begin(this);                         // MCP23017 on the same bus, owned by this task
#endif
    return _adcOk;
}

// Start a single-shot conversion and sleep (1 tick) while the ADS1115 converts.
// The CPU is free for the UI task during that time.
// The I2C bus is locked only for each transfer, not while the ADS1115 converts,
// so the GT911 touch (CrowPanel) can use the shared bus in between.
bool Meter::readChannel(uint16_t mux, uint16_t& value) {
    { I2cLock lock; _ads.startADCReading(mux, false); }
    uint32_t t0 = millis();
    do {
        vTaskDelay(1);
        I2cLock lock;
        if (_ads.conversionComplete()) {
            int16_t v = _ads.getLastConversionResults();
            value = v < 0 ? 0 : (uint16_t)v;    // single ended may read slightly negative
            return true;
        }
    } while (millis() - t0 < ADC_TIMEOUT_MS);
    value = 0;
    return false;
}

void Meter::readPair(uint16_t& fwd, uint16_t& ref) {
    if (_adcOk) {
        bool ok = readChannel(muxFor(CH_REF[_band]), ref);
        ok &= readChannel(muxFor(CH_FWD[_band]), fwd);
        if (!ok) log_d("ADC timeout");
    } else {
        // Simulation: SSB-like envelope bursts, SWR ~1.4, to test UI and MQTT without hardware
        static uint32_t t = 0; t++;
#if FEATURE_TUNER
        bool on = _tuner.busy() || ((t / 600) % 3) != 2;   // steady carrier while tuning
        float gamma = _tuner.simGamma();                    // SWR follows the relay setting
#else
        bool on = ((t / 600) % 3) != 2;
        float gamma = 0.09f;
#endif
        float env = on ? (0.55f + 0.45f * sinf(t * 0.21f) * sinf(t * 0.037f)) : 0.0f;
#if FEATURE_TUNER
        if (_tuner.busy()) env = 0.25f;                     // steady ~6 W tune carrier
#endif
        if (env < 0) env = 0;
        fwd = (uint16_t)(env * 16000.0f);
        ref = (uint16_t)(fwd * gamma);
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void Meter::handleCtrl() {
    SwrCtrl c;
    while (xQueueReceive(qSwrCtrl, &c, 0) == pdTRUE) {
        switch (c.type) {
            case SWR_SET_CAL: {
                uint8_t b = (uint8_t)c.a < BAND_COUNT ? (uint8_t)c.a : BAND_HF;
                _cal[b][0] = constrain(c.calF, CAL_MIN, CAL_MAX);
                _cal[b][1] = constrain(c.calR, CAL_MIN, CAL_MAX);
                break;
            }
            case SWR_RESET_PEAK:
                _peakHold = {0, 0, 0};
                _peakTime = 0;
                break;
#if FEATURE_TUNER
            // Tuner commands. During a tune only ABORT / SLEEP are accepted
            // (this function is also called from inside Tuner::tune()).
            case SWR_TUNE_START:                    // the tuner is for HF only
                if (_band != BAND_HF) log_w("Tune refused: VHF/UHF bridge active");
                else if (!_tuner.busy()) _tuneReq = true;
                break;
            case SWR_TUNE_ABORT:    _tuner.abort(); break;
            case SWR_TUNE_MANUAL:   _tuner.manual(c.a, c.b, c.c != 0); break;
            case SWR_TUNE_BYPASS:   _tuner.bypass(); break;
            case SWR_MEM_SEL:       _tuner.memSelect(c.a); break;
            case SWR_MEM_STORE:     _tuner.memStore(_lastSwr); break;
            case SWR_MEM_RECALL:    _tuner.memRecall(); break;
            case SWR_MEM_CLEAR:     _tuner.memClear(); break;
            case SWR_MEM_CLEAR_ALL: _tuner.memClearAll(); break;
            case SWR_SLEEP:         _tuner.prepareSleep(); break;
#endif
            default: break;
        }
    }
}

void Meter::publish(uint16_t lastF, uint16_t lastR) {
    Results r;
    swrComputeWindow(_bufF, _bufR, _filled, ADC_LSB_V, calF(), calR(), pwrK(), MIN_FWD_W, SWR_MAX, r.det);
    _winPeakFwd = r.det[DET_PEAK].fwd;          // before the hold: used for band switching

    // INST: newest pair (the ring buffer is not in time order, so use lastF/lastR)
    r.det[DET_INST] = swrInstant(lastF, lastR, ADC_LSB_V, calF(), calR(), pwrK(), MIN_FWD_W, SWR_MAX);

    uint32_t now = millis();                    // peak hold
    if (r.det[DET_PEAK].fwd >= _peakHold.fwd || now - _peakTime > PEAK_HOLD_MS) {
        _peakHold = r.det[DET_PEAK];
        _peakTime = now;
    }
    r.det[DET_PEAK] = _peakHold;

    if (now - _rateT0 >= 1000) {                // sample rate, once a second
        _rate = (_samples - _rateN0) * 1000.0f / (now - _rateT0);
        _rateT0 = now; _rateN0 = _samples;
    }

    r.adcFwd  = lastF;
    r.adcRef  = lastR;
    r.samples = _samples;
    r.seq     = ++_seq;
    r.rate    = _rate;
    r.calF    = calF();
    r.calR    = calR();
    r.band    = _band;
    r.carrier = r.det[DET_PEAK].fwd >= MIN_FWD_W;
    r.adcOk   = _adcOk;
    _lastFwd  = r.det[DET_PEAK].fwd;
    _lastSwr  = r.det[DET_RMS].swr;
    xQueueOverwrite(qResults, &r);              // mailbox: readers always get the newest
}

void Meter::sample(uint16_t& f, uint16_t& r) {
    readPair(f, r);
    _bufF[_ix] = f;
    _bufR[_ix] = r;
    _ix = (_ix + 1) % WINDOW_SAMPLES;
    if (_filled < WINDOW_SAMPLES) _filled++;
    _samples++;
    if (++_since >= SWR_COMPUTE_EVERY) {
        _since = 0;
        handleCtrl();
        publish(f, r);
        bandCheck();
    }
}

// FEATURE_VHF: about every 40 ms read the OTHER bridge's forward input once.
//   On VHF/UHF: any HF signal switches to HF at once (HF has priority).
//   On HF:      switch to VHF/UHF only when the HF window (~0.3 s) has no signal and
//               VHF/UHF has a signal on BAND_VHF_CONFIRM checks in a row.
// No signal anywhere: the band stays as it is. No switching during a tune.
void Meter::bandCheck() {
#if FEATURE_VHF
    if (!_adcOk) return;
#if FEATURE_TUNER
    if (_tuner.busy()) return;
#endif
    uint8_t other = _band == BAND_HF ? BAND_VHF : BAND_HF;
    uint16_t v;
    if (!readChannel(muxFor(CH_FWD[other]), v)) return;
    float p = swrPower(v * ADC_LSB_V * _cal[other][0], other == BAND_VHF ? PWR_K_VHF : PWR_K);
    if (_band == BAND_VHF) {
        if (p >= BAND_MIN_W) switchBand(BAND_HF);
    } else if (_winPeakFwd < BAND_MIN_W && p >= BAND_MIN_W) {
        if (++_vhfSeen >= BAND_VHF_CONFIRM) switchBand(BAND_VHF);
    } else {
        _vhfSeen = 0;
    }
#endif
}

void Meter::switchBand(uint8_t b) {
    _band = b;
    _vhfSeen = 0;
    _ix = 0; _filled = 0;                       // new bridge: start a fresh window
    memset(_bufF, 0, sizeof(_bufF));
    memset(_bufR, 0, sizeof(_bufR));
    _peakHold = {0, 0, 0};
    _peakTime = 0;
    _winPeakFwd = 0;
    log_i("Band: %s", BAND_NAME[b]);
}

// Tuner measurement: the samples also go into the normal window, so the
// meter screens keep updating while the tuner searches.
bool Meter::measure(Reading& out, int pairs) {
    uint32_t sf = 0, sr = 0;
    if (pairs < 1) pairs = 1;
    for (int i = 0; i < pairs; i++) {
        uint16_t f, r;
        sample(f, r);
        sf += f; sr += r;
    }
    out = swrInstant(sf / pairs, sr / pairs, ADC_LSB_V, calF(), calR(), pwrK(), MIN_FWD_W, SWR_MAX);
    return out.fwd >= MIN_FWD_W;
}

void Meter::run() {
    uint16_t f = 0, r = 0;
    _rateT0 = millis();
    for (;;) {
        sample(f, r);
#if FEATURE_TUNER
        if (_tuneReq) { _tuneReq = false; _tuner.tune(); }  // blocking; keeps sampling inside
#endif
    }
}

void swrTask(void* p) {
    static_cast<Meter*>(p)->run();
}
