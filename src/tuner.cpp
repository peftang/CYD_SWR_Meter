// tuner.cpp  -  L-network tuner (runs in the SWR task)
#include "tuner.h"
#if FEATURE_TUNER

#include <Wire.h>
#include <esp_sleep.h>
#include <stdarg.h>
#include "meter.h"
#include "ipc.h"

// MCP23017 registers (IOCON.BANK = 0, sequential addressing = power-on default)
#define MCP_IODIRA  0x00
#define MCP_OLATA   0x14

static const uint8_t L_PIN[7] = TUNE_L_PINS;
static const uint8_t C_PIN[7] = TUNE_C_PINS;

// Survives deep sleep: relays are released while sleeping and restored on wake-up
RTC_DATA_ATTR static uint32_t rtcMagic = 0;
RTC_DATA_ATTR static LcSet    rtcLc = {0, 0, 0};
#define RTC_MAGIC 0x7E57A11Bu

// ---------------- hardware ----------------
void Tuner::writeRaw(uint16_t bits) {
    if (!_hwOk) return;
    Wire.beginTransmission(TUNE_MCP_ADDR);
    Wire.write(MCP_OLATA);
    Wire.write((uint8_t)(bits & 0xFF));         // OLATA (GPA0..7)
    Wire.write((uint8_t)(bits >> 8));           // OLATB (GPB0..7), auto-increment
    Wire.endTransmission();
}

// LcSet -> relay bits. bit i of L/C = component IN the network.
void Tuner::writeRelays(const LcSet& s) {
    if (_sleeping) return;                      // nothing may switch after prepareSleep()
    uint16_t bits = 0;
    for (int i = 0; i < 7; i++) {
        bool lIn = s.L & (1 << i);
        bool lRelay = TUNE_L_RELAY_SHORTS ? !lIn : lIn;   // ANT_tuner: energized relay shorts the coil
        if (lRelay) bits |= 1u << L_PIN[i];
        if (s.C & (1 << i)) bits |= 1u << C_PIN[i];       // energized relay = capacitor in
    }
    bool sideRelay = TUNE_CSIDE_ANT_WHEN_ON ? s.ant : !s.ant;
    if (sideRelay) bits |= 1u << TUNE_CSIDE_PIN;
    writeRaw(bits);
}

void Tuner::begin(Meter* m) {
    _m = m;
    Wire.beginTransmission(TUNE_MCP_ADDR);
    _hwOk = Wire.endTransmission() == 0;
    if (_hwOk) {
        writeRaw(0);                            // latch first, then make the pins outputs (no glitch)
        Wire.beginTransmission(TUNE_MCP_ADDR);
        Wire.write(MCP_IODIRA);
        Wire.write(0x00);                       // IODIRA: all outputs
        Wire.write(0x00);                       // IODIRB: all outputs
        Wire.endTransmission();
        log_i("MCP23017 found at 0x%02X", TUNE_MCP_ADDR);
    } else {
        log_w("MCP23017 NOT found at 0x%02X - relays simulated", TUNE_MCP_ADDR);
    }
    loadMem();
    bool wake = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
    if (wake && rtcMagic == RTC_MAGIC) {
        _cur = rtcLc;                           // same match as before deep sleep
        log_i("Tuner restored after sleep: L %u C %u %s", _cur.L, _cur.C, _cur.ant ? "ANT" : "TX");
    } else {
        _cur = {0, 0, 0};                       // power on: bypass (no L, no C)
    }
    rtcMagic = 0;
    writeRelays(_cur);
    _st.memHit = -1;
    publish(true);
}

// ---------------- memories (own NVS namespace, owned by this task) ----------------
void Tuner::loadMem() {
    memset(_mem, 0, sizeof(_mem));
    _prefs.begin("tunmem", true);
    size_t n = _prefs.getBytesLength("m");
    if (n == sizeof(_mem)) _prefs.getBytes("m", _mem, sizeof(_mem));
    _prefs.end();
    log_i("Tuner memories: %d of %d used", memUsed(), TUNE_MEM_COUNT);
}

void Tuner::saveMem() {
    _prefs.begin("tunmem", false);
    _prefs.putBytes("m", _mem, sizeof(_mem));
    _prefs.end();
}

int Tuner::memUsed() const {
    int n = 0;
    for (int i = 0; i < TUNE_MEM_COUNT; i++) if (_mem[i].flags & TMEM_VALID) n++;
    return n;
}

void Tuner::memSelect(int delta) {
    int s = ((int)_st.memSel + delta) % TUNE_MEM_COUNT;
    if (s < 0) s += TUNE_MEM_COUNT;
    _st.memSel = s;
    publish(true);
}

void Tuner::memStore(float swr) {
    if (_busy) return;
    TuneMem& e = _mem[_st.memSel];
    e.L = _cur.L; e.C = _cur.C;
    e.flags = TMEM_VALID | (_cur.ant ? TMEM_ANT : 0);
    e.swr10 = swr > 0 ? (uint8_t)constrain(lroundf(swr * 10), 10, 255) : 0;
    saveMem();
    msg("Stored in M%02u", _st.memSel);
    publish(true);
}

void Tuner::memRecall() {
    if (_busy) return;
    const TuneMem& e = _mem[_st.memSel];
    if (!(e.flags & TMEM_VALID)) { msg("M%02u is empty", _st.memSel); publish(true); return; }
    if (apply({e.L, e.C, (uint8_t)(e.flags & TMEM_ANT ? 1 : 0)})) msg("M%02u recalled", _st.memSel);
    publish(true);
}

void Tuner::memClear() {
    if (_busy) return;
    memset(&_mem[_st.memSel], 0, sizeof(TuneMem));
    saveMem();
    msg("M%02u cleared", _st.memSel);
    publish(true);
}

void Tuner::memClearAll() {
    if (_busy) return;
    memset(_mem, 0, sizeof(_mem));
    saveMem();
    msg("All memories cleared");
    publish(true);
}

// Store a new tune result: update a slot with (almost) the same setting, else first free slot
void Tuner::autoStore(const LcSet& s, float swr) {
    int freeSlot = -1;
    for (int i = 0; i < TUNE_MEM_COUNT; i++) {
        TuneMem& e = _mem[i];
        if (!(e.flags & TMEM_VALID)) { if (freeSlot < 0) freeSlot = i; continue; }
        if (((e.flags & TMEM_ANT) ? 1 : 0) == s.ant && abs(e.L - s.L) <= 1 && abs(e.C - s.C) <= 1) {
            e.L = s.L; e.C = s.C; e.swr10 = (uint8_t)constrain(lroundf(swr * 10), 10, 255);
            saveMem();
            msg("Updated M%02u", i);
            return;
        }
    }
    if (freeSlot < 0) { msg("Memory full"); return; }
    _mem[freeSlot] = { s.L, s.C, (uint8_t)(TMEM_VALID | (s.ant ? TMEM_ANT : 0)),
                       (uint8_t)constrain(lroundf(swr * 10), 10, 255) };
    saveMem();
    _st.memSel = freeSlot;
    msg("Stored in M%02u", freeSlot);
}

// ---------------- manual control ----------------
// Hot-switch protection: relays never switch above TUNE_MAX_W forward power.
bool Tuner::canSwitch() { return _m->fwdNow() <= TUNE_MAX_W; }

bool Tuner::apply(const LcSet& s) {
    if (!canSwitch()) { msg("Power > %d W: no switch", (int)TUNE_MAX_W); publish(true); return false; }
    _cur = s;
    writeRelays(_cur);
    _st.state = TS_IDLE;
    publish(true);
    return true;
}

void Tuner::manual(int dL, int dC, bool toggleAnt) {
    if (_busy) return;
    LcSet s = _cur;
    s.L = (uint8_t)constrain((int)s.L + dL, 0, 127);
    s.C = (uint8_t)constrain((int)s.C + dC, 0, 127);
    if (toggleAnt) s.ant ^= 1;
    apply(s);
}

void Tuner::bypass() {
    if (_busy) return;
    if (apply({0, 0, _cur.ant})) msg("Bypass");
}

void Tuner::prepareSleep() {
    _abort = true;
    rtcLc = _busy ? _start : _cur;
    rtcMagic = RTC_MAGIC;
#if TUNE_RELEASE_ON_SLEEP
    writeRaw(0);                                // all relays off: no relay current while sleeping
#endif
    _sleeping = true;
    log_i("Tuner: state saved for deep sleep, relays %s", TUNE_RELEASE_ON_SLEEP ? "released" : "kept");
}

// ---------------- tune algorithm ----------------
// Set relays, wait, measure. Returns TS_IDLE when OK, else the reason to stop.
TuneState Tuner::tryLc(const LcSet& s, float& swr) {
    if (_abort) return TS_ABORTED;
    _cur = s;
    writeRelays(s);
    vTaskDelay(pdMS_TO_TICKS(RELAY_SETTLE_MS));
    uint32_t t0 = millis();
    Reading r;
    for (;;) {
        _m->measure(r);
        if (_abort) return TS_ABORTED;
        if (r.fwd > TUNE_MAX_W) return TS_HI_PWR;          // stop switching at once
        if (r.fwd >= TUNE_MIN_W) break;
        if (millis() - t0 > TUNE_NORF_MS) return TS_NO_RF;  // carrier gone
    }
    swr = r.swr > 0 ? r.swr : SWR_MAX;
    _st.step++;
    _searchSteps++;
    _st.swrNow = swr;
    publish(false);
    return TS_IDLE;
}

TuneState Tuner::scanMemories(LcSet& best, float& bestSwr) {
    _st.state = TS_MEMSCAN; _st.step = 0; _st.steps = memUsed();
    publish(true);
    for (int i = 0; i < TUNE_MEM_COUNT; i++) {
        const TuneMem& e = _mem[i];
        if (!(e.flags & TMEM_VALID)) continue;
        float swr;
        TuneState rc = tryLc({e.L, e.C, (uint8_t)(e.flags & TMEM_ANT ? 1 : 0)}, swr);
        if (rc != TS_IDLE) return rc;
        if (swr < bestSwr) { bestSwr = swr; best = _cur; _st.memHit = i; _st.swrBest = swr; }
        if (bestSwr <= TUNE_GOOD_SWR) break;
    }
    return TS_IDLE;
}

// ---------------- search: logarithmic grid + multi-start pattern search ----------------
// Why not a linear 4+3 bit split: the needed L and C span ~100:1 between 160 m and 10 m.
// A linear grid (0.8 uH / ~80 pF steps) jumps over the narrow match area on the high
// bands. Simulation (tools/tune_sim): 4+3 bits 60-80 % success, ~590 steps; this method
// 94-99 % success, ~210 steps. See README "Tune algorithm".

static const uint8_t GRID[] = TUNE_GRID;
static const int     NG = sizeof(GRID) / sizeof(GRID[0]);
static_assert(2 * NG * NG <= TUNE_MAX_CAND, "TUNE_MAX_CAND must be >= 2 * (TUNE_GRID values)^2");

// 1) all grid points on both C-bank sides, snake order (one relay group changes per step)
TuneState Tuner::scanGrid() {
    _st.state = TS_COARSE; _st.step = 0; _st.steps = 2 * NG * NG;
    publish(true);
    _nCand = 0;
    _searchSteps = 0;                           // the step budget starts here (memory scan not counted)
    for (uint8_t ant = 0; ant < 2; ant++)
        for (int il = 0; il < NG; il++)
            for (int k = 0; k < NG; k++) {
                int ic = (il & 1) ? NG - 1 - k : k;
                float swr;
                TuneState rc = tryLc({GRID[il], GRID[ic], ant}, swr);
                if (rc != TS_IDLE) return rc;
                if (_nCand < TUNE_MAX_CAND) _cand[_nCand++] = { swr, {GRID[il], GRID[ic], ant}, (uint8_t)il, (uint8_t)ic };
            }
    // sort by SWR (insertion sort, ~100 entries)
    for (int i = 1; i < _nCand; i++) {
        Cand c = _cand[i]; int j = i - 1;
        while (j >= 0 && _cand[j].swr > c.swr) { _cand[j + 1] = _cand[j]; j--; }
        _cand[j + 1] = c;
    }
    return TS_IDLE;
}

// 2) pattern search from one start point: 8 neighbours (diagonals follow the sloping
//    SWR valley) at value*(1 +- r), r = 1/2, 1/4, ... down to +-1 step.
TuneState Tuner::searchFrom(LcSet& p, float& pSwr) {
    static const int8_t DIR[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1} };
    float r = 0.5f;
    for (;;) {
        int dl = max(1, (int)lroundf(p.L * r));
        int dc = max(1, (int)lroundf(p.C * r));
        LcSet centre = p;
        bool improved = false;
        for (auto& d : DIR) {
            if (_searchSteps >= TUNE_MAX_STEPS) return TS_IDLE;          // step budget used
            int l = centre.L + d[0] * dl, c = centre.C + d[1] * dc;
            if (l < 0 || l > 127 || c < 0 || c > 127) continue;
            float swr;
            TuneState rc = tryLc({(uint8_t)l, (uint8_t)c, centre.ant}, swr);
            if (rc != TS_IDLE) return rc;
            if (swr < pSwr - 0.001f) { pSwr = swr; p = _cur; improved = true; }
        }
        if (improved) continue;                 // same step size again around the new point
        if (dl == 1 && dc == 1) return TS_IDLE; // converged
        r *= 0.5f;
    }
}

// 3) search from the TUNE_STARTS best grid points; a start next to an already used one
//    (same side, neighbouring grid index in both L and C) is the same valley: skipped.
TuneState Tuner::searchStarts(LcSet& best, float& bestSwr) {
    _st.state = TS_FINE; _st.step = 0; _st.steps = TUNE_MAX_STEPS - _searchSteps;
    publish(true);
    int used[TUNE_STARTS]; int nUsed = 0;
    for (int i = 0; i < _nCand && nUsed < TUNE_STARTS; i++) {
        const Cand& c = _cand[i];
        bool same = false;
        for (int u = 0; u < nUsed; u++) {
            const Cand& o = _cand[used[u]];
            if (o.s.ant == c.s.ant && abs(o.il - c.il) <= 1 && abs(o.ic - c.ic) <= 1) same = true;
        }
        if (same) continue;
        used[nUsed++] = i;
        LcSet p = c.s; float pSwr = c.swr;
        if (pSwr < bestSwr) { bestSwr = pSwr; best = p; }
        TuneState rc = searchFrom(p, pSwr);
        if (pSwr < bestSwr) { bestSwr = pSwr; best = p; _st.swrBest = pSwr; }
        if (rc != TS_IDLE) return rc;
        if (bestSwr <= TUNE_STOP_SWR || _searchSteps >= TUNE_MAX_STEPS) break;
    }
    return TS_IDLE;
}

void Tuner::tune() {
    if (_busy || _sleeping) return;
    _busy = true;
    _abort = false;
    uint32_t t0 = millis();
    _start = _cur;
    _st.memHit = -1;
    _st.step = _st.steps = 0;
    _st.swrStart = _st.swrBest = _st.swrNow = 0;
    _searchSteps = 0;

    // check the carrier before any relay is switched
    Reading r;
    _m->measure(r);
    TuneState rc = TS_IDLE;
    if (r.fwd < TUNE_MIN_W)      rc = TS_NO_RF;
    else if (r.fwd > TUNE_MAX_W) rc = TS_HI_PWR;

    LcSet best = _cur;
    float bestSwr = r.swr > 0 ? r.swr : SWR_MAX;
    _st.swrStart = _st.swrBest = bestSwr;
    log_i("Tune start: L %u C %u %s  %.1f W  SWR %.2f", _cur.L, _cur.C, _cur.ant ? "ANT" : "TX", r.fwd, bestSwr);

    if (rc == TS_IDLE && bestSwr > TUNE_GOOD_SWR) rc = scanMemories(best, bestSwr);
    if (rc == TS_IDLE && bestSwr > TUNE_GOOD_SWR) {
        LcSet alg = {0, 0, 0};
        float algSwr = SWR_MAX + 1;
        rc = scanGrid();
        if (rc == TS_IDLE) rc = searchStarts(alg, algSwr);
        if (rc == TS_IDLE && algSwr < bestSwr) { best = alg; bestSwr = algSwr; _st.memHit = -1; }
    }

    TuneState end;
    if (rc == TS_IDLE) {
        // apply the result and measure it again with more averaging
        _cur = best;
        writeRelays(_cur);
        vTaskDelay(pdMS_TO_TICKS(RELAY_SETTLE_MS));
        _m->measure(r, TUNE_FINAL_PAIRS);
        if (r.fwd >= TUNE_MIN_W && r.swr > 0) bestSwr = r.swr;
        _st.swrBest = bestSwr;
        end = bestSwr <= TUNE_ACCEPT_SWR ? TS_DONE : TS_FAILED;
        _st.state = end;
        if (end == TS_DONE) {
            if (_st.memHit >= 0) { _st.memSel = _st.memHit; msg("From M%02u  SWR %.2f", _st.memHit, bestSwr); }
            else if (TUNE_AUTOSTORE) autoStore(best, bestSwr);
            else msg("Tuned  SWR %.2f", bestSwr);
        } else {
            msg("Best SWR %.2f", bestSwr);
        }
    } else {
        if (rc != TS_HI_PWR) { _cur = _start; writeRelays(_cur); }   // never switch under high power
        end = rc;
        msg("Tune %s", TUNE_STATE_NAME[rc]);
    }
    _st.state = end;
    _st.timeMs = millis() - t0;
    _busy = false;
    log_i("Tune %s: L %u C %u %s  SWR %.2f -> %.2f  %u search steps  %lu ms", TUNE_STATE_NAME[end], _cur.L, _cur.C,
          _cur.ant ? "ANT" : "TX", _st.swrStart, _st.swrBest, _searchSteps, (unsigned long)_st.timeMs);
    publish(true);
}

// ---------------- status ----------------
void Tuner::msg(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(_st.msg, sizeof(_st.msg), fmt, ap);
    va_end(ap);
    _st.msgSeq++;
}

void Tuner::publish(bool force) {
    uint32_t now = millis();
    if (!force && now - _lastPub < 100) return;          // max 10 updates/s while scanning
    _lastPub = now;
    _st.cur = _cur;
    _st.hwOk = _hwOk;
    _st.memSelEntry = _mem[_st.memSel];
    _st.memUsed = memUsed();
    _st.seq++;
    xQueueOverwrite(qTune, &_st);
}

// Simulation without ADS1115: best match at L 45, C 83, C bank on antenna side
float Tuner::simGamma() const {
    float g = 0.04f + 0.012f * abs((int)_cur.L - 45) + 0.006f * abs((int)_cur.C - 83) + (_cur.ant ? 0.0f : 0.35f);
    return g > 0.9f ? 0.9f : g;
}

#endif // FEATURE_TUNER
