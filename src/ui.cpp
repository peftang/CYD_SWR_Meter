// ui.cpp  -  320x240 landscape touch UI
#include "ui.h"
#if CROW_PANEL
#include "crow_panel.h"
#endif

#define C_BG        TFT_BLACK
// Dark greys render as blue on the CYD panel, so backgrounds are pure black
#define C_HDR       TFT_BLACK
#define C_BARBG     TFT_BLACK
#define C_FRAME     TFT_DARKGREY
#define C_SCALE     TFT_LIGHTGREY
#define C_SWR       TFT_CYAN
#define C_FWD       TFT_GREEN
#define C_REF       TFT_ORANGE
#define C_BTN       0x0250          // dark teal
#define C_BTN_CMD   0x6000          // dark red  (sends MQTT command)
#define C_BTN_PRESS TFT_WHITE

#define HDR_H       22
#define BAR_X       4
#define BAR_W       312
#define BAR_H       12
#define ROW_Y0      26              // first row: label + value line (font 4, 26 px)
#define ROW_DY      58              // row pitch
#define BAR_DY      28              // bar offset inside a row
#define SCALE_DY    (BAR_DY + BAR_H + 4)   // scale labels below the bar
#define VAL_X       150             // value area x .. 316
#define BTN_Y       202
#define BTN_H       36
#define TBL_X0      62              // table: first detector column
#define TBL_DX      64              // column pitch (4 columns -> 318)
#define TBL_W       60              // column width

// ---------------- buttons ----------------
static const Button BTN_MAIN[] = {
    {   2, BTN_Y, 60, BTN_H, "DET",   ACT_DET,    C_BTN     },
    {  66, BTN_Y, 60, BTN_H, "VIEW",  ACT_VIEW,   C_BTN     },
#if FEATURE_MQTT || FEATURE_TUNER
    { 130, BTN_Y, 60, BTN_H, "TUNE",  ACT_TUNE,   C_BTN_CMD },
    { 194, BTN_Y, 60, BTN_H, "BYP",   ACT_BYPASS, C_BTN_CMD },
#else                                       // no tuner commands without MQTT
    { 130, BTN_Y, 60, BTN_H, "PK RST",ACT_PEAK_RST, C_BTN   },
#if FEATURE_DEEP_SLEEP
    { 194, BTN_Y, 60, BTN_H, "SLEEP", ACT_SLEEP,  C_BTN     },
#endif
#endif
    { 258, BTN_Y, 60, BTN_H, "MENU",  ACT_MENU,   C_BTN     },
};
static const Button BTN_MENU[] = {
    // row: "FWD cal" | live power | [-] cal value [+]
    { 146,  30, 44, 36, "-",         ACT_CALF_DN,  C_BTN     },
    { 272,  30, 44, 36, "+",         ACT_CALF_UP,  C_BTN     },
    { 146,  72, 44, 36, "-",         ACT_CALR_DN,  C_BTN     },
    { 272,  72, 44, 36, "+",         ACT_CALR_UP,  C_BTN     },
#if FEATURE_MQTT
    {   4, 114, 100, 36, "TUNER ON", ACT_ON,       C_BTN_CMD },
    { 110, 114, 100, 36, "TUNER OFF",ACT_OFF,      C_BTN_CMD },
#elif FEATURE_DEEP_SLEEP
    {   4, 114, 206, 36, "SLEEP NOW",ACT_SLEEP,    C_BTN     },
#endif
    { 216, 114, 100, 36, "PEAK RST", ACT_PEAK_RST, C_BTN     },
    {   2, BTN_Y, 154, BTN_H, "SAVE", ACT_SAVE,    C_BTN     },
    { 164, BTN_Y, 154, BTN_H, "BACK", ACT_BACK,    C_BTN     },
};
#if FEATURE_TUNER
// TUNE screen: manual L / C (+-1, +-8), memory slot, memory functions, bottom bar
#define TR_L    66                  // L row
#define TR_C    102                 // C row
#define TR_M    140                 // memory slot row
#define TR_F    171                 // memory function row
static const Button BTN_TUNE[] = {
    { 150, TR_L, 40, 32, "<<",  ACT_L_DN8, C_BTN },
    { 192, TR_L, 40, 32, "<",   ACT_L_DN1, C_BTN },
    { 234, TR_L, 40, 32, ">",   ACT_L_UP1, C_BTN },
    { 276, TR_L, 40, 32, ">>",  ACT_L_UP8, C_BTN },
    { 150, TR_C, 40, 32, "<<",  ACT_C_DN8, C_BTN },
    { 192, TR_C, 40, 32, "<",   ACT_C_DN1, C_BTN },
    { 234, TR_C, 40, 32, ">",   ACT_C_UP1, C_BTN },
    { 276, TR_C, 40, 32, ">>",  ACT_C_UP8, C_BTN },
    {   2, TR_M, 40, 28, "<",   ACT_MEM_PREV, C_BTN },
    { 200, TR_M, 40, 28, ">",   ACT_MEM_NEXT, C_BTN },
    { 244, TR_M, 74, 28, "RECALL", ACT_MEM_RCL, C_BTN },
    {   2, TR_F, 100, 28, "STORE",  ACT_MEM_STO, C_BTN },
    { 108, TR_F, 100, 28, "CLEAR",  ACT_MEM_CLR, C_BTN },
    { 214, TR_F, 104, 28, "CLEAR ALL", ACT_MEM_CLRALL, C_BTN_CMD },
    {   2, BTN_Y, 60, BTN_H, "TUNE", ACT_TUNE,   C_BTN_CMD },
    {  66, BTN_Y, 60, BTN_H, "BYP",  ACT_BYPASS, C_BTN_CMD },
    { 130, BTN_Y, 60, BTN_H, "SIDE", ACT_SIDE,   C_BTN     },
    { 194, BTN_Y, 60, BTN_H, "VIEW", ACT_VIEW,   C_BTN     },
    { 258, BTN_Y, 60, BTN_H, "MENU", ACT_MENU,   C_BTN     },
};
#endif
#define NBTN(a) (int)(sizeof(a) / sizeof(a[0]))

// detector badge in header doubles as a DET button
static const Button BADGE = { 126, 2, 68, 18, "", ACT_DET, TFT_ORANGE };

void Ui::begin() {
    _tft.fillScreen(C_BG);
    setScreen(SCR_METER);
}

void Ui::setScreen(Screen s) {
    if (_screen == SCR_CROSS && s != SCR_CROSS) crossEnd();     // free the sprite memory
    if (s == SCR_CROSS) crossBegin();
    _screen = s;
    if (s == SCR_MENU) { _btn = BTN_MENU; _nBtn = NBTN(BTN_MENU); }
#if FEATURE_TUNER
    else if (s == SCR_TUNE) { _btn = BTN_TUNE; _nBtn = NBTN(BTN_TUNE); }
#endif
    else               { _btn = BTN_MAIN; _nBtn = NBTN(BTN_MAIN); }
    _dirty = true;
}

void Ui::flash(const char* msg, uint16_t color) {
    _tft.fillRect(80, 0, 150, HDR_H - 1, C_HDR);
    _tft.setTextFont(2);
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextColor(color, C_HDR);
    _tft.drawString(msg, 155, HDR_H / 2);
    _flashUntil = millis() + 1500;
}

// ---------------- formatting ----------------
void Ui::fmtPower(char* b, size_t n, float w) {
    if (w < 0.05f)      snprintf(b, n, "0.0 W");
    else if (w < 10)    snprintf(b, n, "%.2f W", w);
    else if (w < 100)   snprintf(b, n, "%.1f W", w);
    else                snprintf(b, n, "%.0f W", w);
}
void Ui::fmtSwr(char* b, size_t n, float s) {
    if (s <= 0.0f)            snprintf(b, n, "---");
    else if (s >= SWR_MAX)    snprintf(b, n, ">99");
    else if (s < 10)          snprintf(b, n, "%.2f", s);
    else                      snprintf(b, n, "%.1f", s);
}
void Ui::fmtNum(char* b, size_t n, float w) {     // power without unit
    if (w < 0.05f)      snprintf(b, n, "0.0");
    else if (w < 10)    snprintf(b, n, "%.2f", w);
    else if (w < 100)   snprintf(b, n, "%.1f", w);
    else                snprintf(b, n, "%.0f", w);
}
uint16_t Ui::swrColor(float s) {
    if (s <= 0.0f) return TFT_DARKGREY;
    if (s < 1.5f)  return TFT_GREEN;
    if (s < 2.5f)  return TFT_YELLOW;
    return TFT_RED;
}

// Autorange: go up immediately, go down after 3 s below 1/3 of the next lower range
float Ui::autorange(int idx, float v) {
    static const float R[] = { 1, 5, 10, 25, 50, 100, 200, 500, 1000, 2000 };
    const int N = sizeof(R) / sizeof(R[0]);
    int cur = 0; while (cur < N - 1 && R[cur] < _range[idx]) cur++;
    uint32_t now = millis();
    if (v > R[cur] && cur < N - 1) {
        while (cur < N - 1 && v > R[cur]) cur++;
        _rangeTime[idx] = now;
    } else if (cur > 0 && v < R[cur - 1] * 0.9f) {
        if (now - _rangeTime[idx] > 3000) { cur--; _rangeTime[idx] = now; }
    } else {
        _rangeTime[idx] = now;
    }
    _range[idx] = R[cur];
    return R[cur];
}

// ---------------- drawing primitives ----------------
void Ui::drawButton(const Button& b, bool pressed) {
    uint16_t bg = pressed ? C_BTN_PRESS : b.color;
    uint16_t fg = pressed ? TFT_BLACK : TFT_WHITE;
    _tft.fillRoundRect(b.x, b.y, b.w, b.h, 6, bg);
    _tft.drawRoundRect(b.x, b.y, b.w, b.h, 6, TFT_LIGHTGREY);
    _tft.setTextFont(2);
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextColor(fg, bg);
    _tft.drawString(b.label, b.x + b.w / 2, b.y + b.h / 2);
}

void Ui::drawButtons() {
    for (int i = 0; i < _nBtn; i++) drawButton(_btn[i], false);
}

void Ui::drawBar(int idx, int16_t y, float frac, float pkFrac, uint16_t color) {
    frac   = constrain(frac, 0.0f, 1.0f);
    pkFrac = constrain(pkFrac, 0.0f, 1.0f);
    int16_t len = (int16_t)(frac * (BAR_W - 2));
    int16_t pk  = pkFrac > 0 ? (int16_t)(pkFrac * (BAR_W - 2)) : -1;
    if (len == _barLen[idx] && pk == _pkMark[idx] && !_dirty) return;
    _barLen[idx] = len; _pkMark[idx] = pk;
    _tft.fillRect(BAR_X + 1, y + 1, len, BAR_H - 2, color);
    _tft.fillRect(BAR_X + 1 + len, y + 1, BAR_W - 2 - len, BAR_H - 2, C_BARBG);
    if (pk > len) _tft.drawFastVLine(BAR_X + 1 + pk, y + 1, BAR_H - 2, TFT_WHITE);   // peak hold marker
}

// Value text right-aligned on the label line; redrawn only when text or colour changes.
// font 4 for numbers, font 2 (grey, vertically centred) for "no TX".
void Ui::drawValue(int idx, int16_t y, const char* text, uint16_t color, uint8_t font) {
    if (strcmp(text, _valText[idx]) == 0 && color == _valColor[idx]) return;
    strncpy(_valText[idx], text, sizeof(_valText[idx]) - 1);
    _valText[idx][sizeof(_valText[idx]) - 1] = 0;
    _valColor[idx] = color;
    _tft.fillRect(VAL_X, y, 320 - VAL_X, 26, C_BG);
    _tft.setTextFont(font);
    _tft.setTextDatum(MR_DATUM);
    _tft.setTextColor(color, C_BG);
    _tft.drawString(text, 316, y + 13);
}

// 0 .. FS scale under a power bar: ticks at 0/25/50/75/100 %, labels 0, FS/2, FS W
void Ui::drawPowerScale(int idx, int16_t y, float fs) {
    if (fs == _scaleFs[idx]) return;
    _scaleFs[idx] = fs;
    int16_t yt = y + BAR_DY + BAR_H;
    _tft.fillRect(0, yt, 320, SCALE_DY - BAR_DY - BAR_H + 8, C_BG);
    for (int i = 0; i <= 4; i++)
        _tft.drawFastVLine(BAR_X + i * (BAR_W - 1) / 4, yt, 3, C_SCALE);
    char b[24];
    _tft.setTextFont(1);
    _tft.setTextColor(C_SCALE, C_BG);
    _tft.setTextDatum(TL_DATUM);  _tft.drawString("0", BAR_X, y + SCALE_DY);
    snprintf(b, sizeof(b), "%g", fs / 2);
    _tft.setTextDatum(TC_DATUM);  _tft.drawString(b, BAR_X + (BAR_W - 1) / 2, y + SCALE_DY);
    snprintf(b, sizeof(b), "%g W", fs);
    _tft.setTextDatum(TR_DATUM);  _tft.drawString(b, BAR_X + BAR_W, y + SCALE_DY);
}

// ---------------- header ----------------
void Ui::drawHeader(const UiStatus& st, bool force) {
    if (force) {
        _tft.fillRect(0, 0, 320, HDR_H, C_HDR);
        _tft.drawFastHLine(0, HDR_H - 1, 320, C_FRAME);
    }
    if (force || st.band != _lastBand) {            // upper-left corner: HF or VHF/UHF
        _lastBand = st.band;
        _tft.fillRect(0, 0, 80, HDR_H - 1, C_HDR);
        _tft.setTextFont(2);
        _tft.setTextDatum(ML_DATUM);
        _tft.setTextColor(st.band == BAND_VHF ? TFT_CYAN : TFT_WHITE, C_HDR);
        _tft.drawString(BAND_NAME[st.band < BAND_COUNT ? st.band : 0], 4, HDR_H / 2);
    }
    bool flashing = _flashUntil && millis() < _flashUntil;
    if (_flashUntil && !flashing) { _flashUntil = 0; force = true; _tft.fillRect(80, 0, 150, HDR_H - 1, C_HDR); }
    if (!flashing && (force || _dirty)) {
        _tft.fillRect(80, 0, 150, HDR_H - 1, C_HDR);
        if (_screen != SCR_MENU) {
            _tft.fillRoundRect(BADGE.x, BADGE.y, BADGE.w, BADGE.h, 4, TFT_ORANGE);
            _tft.setTextFont(2);
            _tft.setTextDatum(MC_DATUM);
            _tft.setTextColor(TFT_BLACK, TFT_ORANGE);
            _tft.drawString(DET_NAME[_det], BADGE.x + BADGE.w / 2, BADGE.y + BADGE.h / 2 + 1);
        } else {
            _tft.setTextFont(2);
            _tft.setTextDatum(MC_DATUM);
            _tft.setTextColor(TFT_YELLOW, C_HDR);
            char h[20];
            snprintf(h, sizeof(h), "SETUP  %s", DET_NAME[_det]);   // detector used for live values
            _tft.drawString(h, 155, HDR_H / 2);
        }
    }
#if FEATURE_MQTT
    if (force || st.wifi != _lastWifi || st.mqtt != _lastMqtt) {
        _lastWifi = st.wifi; _lastMqtt = st.mqtt;
        _tft.setTextFont(2);
        _tft.setTextDatum(ML_DATUM);
        _tft.setTextColor(C_SCALE, C_HDR);
        _tft.fillCircle(236, HDR_H / 2, 4, st.wifi ? TFT_GREEN : TFT_RED);
        _tft.drawString("WiFi", 243, HDR_H / 2);
        _tft.fillCircle(278, HDR_H / 2, 4, st.mqtt ? TFT_GREEN : TFT_RED);
        _tft.drawString("MQTT", 285, HDR_H / 2);
    }
#else
    (void)st;
#endif
}

// ---------------- screens ----------------
void Ui::drawStatic() {
    _tft.fillRect(0, HDR_H, 320, 240 - HDR_H, C_BG);
    for (int i = 0; i < 3; i++) { _barLen[i] = -1; _pkMark[i] = -1; }

    if (_screen == SCR_METER) {
        static const char* LBL[3] = { "FWD", "REF", "SWR" };
        static const uint16_t COL[3] = { C_FWD, C_REF, C_SWR };
        for (int i = 0; i < 3; i++) {
            int16_t y = ROW_Y0 + i * ROW_DY;
            _tft.setTextFont(4);
            _tft.setTextDatum(TL_DATUM);
            _tft.setTextColor(COL[i], C_BG);
            _tft.drawString(LBL[i], BAR_X, y);
            _tft.drawRect(BAR_X, y + BAR_DY, BAR_W, BAR_H, C_FRAME);
            _valText[i][0] = 0;                 // force value redraw
        }
        _scaleFs[0] = _scaleFs[1] = -1;         // force FWD/REF scale redraw
        // SWR scale 1 .. 5 (non-linear, |gamma|): ticks and labels never change
        static const float T[] = { 1.0f, 1.5f, 2.0f, 3.0f, 5.0f };
        static const char* TL[] = { "1", "1.5", "2", "3", "5" };
        int16_t y = ROW_Y0 + 2 * ROW_DY;
        _tft.setTextFont(1);
        _tft.setTextColor(C_SCALE, C_BG);
        for (int i = 0; i < 5; i++) {
            int16_t x = BAR_X + (int16_t)(((1.0f - 1.0f / T[i]) / 0.8f) * (BAR_W - 1));
            _tft.drawFastVLine(x, y + BAR_DY + BAR_H, 3, C_SCALE);
            _tft.setTextDatum(i == 0 ? TL_DATUM : i == 4 ? TR_DATUM : TC_DATUM);
            _tft.drawString(TL[i], i == 4 ? BAR_X + BAR_W : x, y + SCALE_DY);
        }
    } else if (_screen == SCR_TABLE) {
        static const char* LBL[3] = { "FPWR", "RPWR", "SWR" };
        for (int c = 0; c < DET_COUNT; c++) {
            int16_t x = TBL_X0 + c * TBL_DX;
            bool sel = c == _det;
            _tft.fillRoundRect(x, 28, TBL_W, 24, 4, sel ? TFT_ORANGE : C_BG);
            if (!sel) _tft.drawRoundRect(x, 28, TBL_W, 24, 4, C_FRAME);
            _tft.setTextFont(2);
            _tft.setTextDatum(MC_DATUM);
            _tft.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_ORANGE : C_HDR);
            _tft.drawString(DET_NAME[c], x + TBL_W / 2, 40);
        }
        for (int r = 0; r < 3; r++) {
            int16_t y = 60 + r * 38;
            _tft.drawFastHLine(0, y + 36, 320, C_FRAME);
            _tft.setTextFont(2);
            _tft.setTextDatum(ML_DATUM);
            _tft.setTextColor(r == 0 ? C_FWD : r == 1 ? C_REF : TFT_CYAN, C_BG);
            _tft.drawString(LBL[r], 6, y + 18);
        }
    } else if (_screen == SCR_MENU) {
        _tft.setTextFont(2);
        _tft.setTextDatum(ML_DATUM);
        _tft.setTextColor(C_FWD, C_BG);
        _tft.drawString("FWD cal", 4, 48);
        _tft.drawString("W", 129, 52);
        _tft.setTextColor(C_REF, C_BG);
        _tft.drawString("REF cal", 4, 90);
        _tft.drawString("W", 129, 94);
    }
    drawButtons();
}

void Ui::drawMeter(const Results& r) {
    const Reading& s  = r.det[_det];
    const Reading& pk = r.det[DET_PEAK];
    bool showPk = _det != DET_PEAK;             // white marker = peak hold
    char b[16];

    // FWD
    int16_t y = ROW_Y0;
    float fsF = autorange(0, pk.fwd);
    fmtPower(b, sizeof(b), s.fwd);
    drawValue(0, y, b, C_FWD, 4);
    drawBar(0, y + BAR_DY, s.fwd / fsF, showPk ? pk.fwd / fsF : 0, C_FWD);
    drawPowerScale(0, y, fsF);

    // REF
    y += ROW_DY;
    float fsR = autorange(1, pk.ref);
    fmtPower(b, sizeof(b), s.ref);
    drawValue(1, y, b, C_REF, 4);
    drawBar(1, y + BAR_DY, s.ref / fsR, showPk ? pk.ref / fsR : 0, C_REF);
    drawPowerScale(1, y, fsR);

    // SWR (bar 1..5, scaled by |gamma|)
    y += ROW_DY;
    if (s.swr > 0) {
        fmtSwr(b, sizeof(b), s.swr);
        drawValue(2, y, b, swrColor(s.swr), 4);
    } else {
        drawValue(2, y, "no TX", C_SCALE, 2);
    }
    float frac = s.swr > 0 ? (1.0f - 1.0f / s.swr) / 0.8f : 0;
    drawBar(2, y + BAR_DY, frac, 0, swrColor(s.swr));
}

void Ui::drawTable(const Results& r) {
    char b[16];
    _tft.setTextFont(4);
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextPadding(TBL_W);
    for (int c = 0; c < DET_COUNT; c++) {
        int16_t x = TBL_X0 + c * TBL_DX + TBL_W / 2;
        const Reading& d = r.det[c];
        // power without unit to fit 74 px
        if (d.fwd < 10) snprintf(b, sizeof(b), "%.2f", d.fwd); else if (d.fwd < 100) snprintf(b, sizeof(b), "%.1f", d.fwd); else snprintf(b, sizeof(b), "%.0f", d.fwd);
        _tft.setTextColor(C_FWD, C_BG);  _tft.drawString(b, x, 60 + 18);
        if (d.ref < 10) snprintf(b, sizeof(b), "%.2f", d.ref); else if (d.ref < 100) snprintf(b, sizeof(b), "%.1f", d.ref); else snprintf(b, sizeof(b), "%.0f", d.ref);
        _tft.setTextColor(C_REF, C_BG);  _tft.drawString(b, x, 98 + 18);
        fmtSwr(b, sizeof(b), d.swr);
        _tft.setTextColor(swrColor(d.swr), C_BG); _tft.drawString(b, x, 136 + 18);
    }
    // raw ADC line
    char line[64];
    snprintf(line, sizeof(line), "ADC  FWD %5u  REF %5u   %.0f samples/s",
             r.adcFwd, r.adcRef, r.rate);
    _tft.setTextFont(1);
    _tft.setTextDatum(TL_DATUM);
    _tft.setTextPadding(316);
    _tft.setTextColor(TFT_LIGHTGREY, C_BG);
    _tft.drawString(line, 4, 184);
    _tft.setTextPadding(0);
}

void Ui::drawMenu(const Results& r, const UiStatus& st) {
    char b[48];
    const Reading& s = r.det[_det];

    // live power next to each calibration, so the effect of -/+ is seen at once
    _tft.setTextFont(4);
    _tft.setTextDatum(MR_DATUM);
    _tft.setTextPadding(66);
    fmtNum(b, sizeof(b), s.fwd);
    _tft.setTextColor(C_FWD, C_BG); _tft.drawString(b, 126, 48);
    fmtNum(b, sizeof(b), s.ref);
    _tft.setTextColor(C_REF, C_BG); _tft.drawString(b, 126, 90);

    // calibration factors between - and +
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextPadding(78);
    _tft.setTextColor(TFT_WHITE, C_BG);
    snprintf(b, sizeof(b), "%.2f", st.calF); _tft.drawString(b, 231, 48);
    snprintf(b, sizeof(b), "%.2f", st.calR); _tft.drawString(b, 231, 90);

    // live SWR, right side of the info area
    char sw[12];
    fmtSwr(sw, sizeof(sw), s.swr);
    snprintf(b, sizeof(b), "SWR %s", s.swr > 0 ? sw : "--");
    _tft.setTextFont(4);
    _tft.setTextDatum(MR_DATUM);
    _tft.setTextPadding(110);
    _tft.setTextColor(swrColor(s.swr), C_BG);
    _tft.drawString(b, 316, 178);

    _tft.setTextFont(1);
    _tft.setTextDatum(TL_DATUM);
    _tft.setTextPadding(200);
    _tft.setTextColor(TFT_LIGHTGREY, C_BG);
#if FEATURE_MQTT
    if (st.wifi) snprintf(b, sizeof(b), "IP %s", st.ip.toString().c_str());
    else         snprintf(b, sizeof(b), "WiFi connecting to %s ...", _SSID);
    _tft.drawString(b, 4, 158);
    snprintf(b, sizeof(b), FEATURE_MONITOR ? "MQTT %s  %lu received" : "MQTT %s  %lu sent",
             st.mqtt ? "OK" : "offline", (unsigned long)st.published);
    _tft.drawString(b, 4, 170);
#else
    _tft.drawString("WiFi/MQTT disabled (FEATURE_MQTT 0)", 4, 158);
#if FEATURE_DEEP_SLEEP
    snprintf(b, sizeof(b), "Deep sleep after %d min idle", SLEEP_TIMEOUT_MIN);
#else
    snprintf(b, sizeof(b), "Deep sleep off");
#endif
    _tft.drawString(b, 4, 170);
#endif
#if FEATURE_MONITOR
    snprintf(b, sizeof(b), "SOURCE %s %.1f msg/s", st.adc ? "OK" : "NO DATA", st.rate);
#else
    snprintf(b, sizeof(b), "ADC %s %.0f/s", st.adc ? "OK" : "SIMULATED", st.rate);
#endif
    _tft.setTextColor(st.adc ? TFT_LIGHTGREY : TFT_MAGENTA, C_BG);
    _tft.drawString(b, 4, 182);
#if FEATURE_MQTT
    snprintf(b, sizeof(b), "Cores SWR %d UI %d COMMS %d", SWR_CORE, UI_CORE, COMMS_CORE);
#else
    snprintf(b, sizeof(b), "Cores SWR %d UI %d  CPU %lu MHz", SWR_CORE, UI_CORE, (unsigned long)getCpuFrequencyMhz());
#endif
    _tft.setTextColor(TFT_LIGHTGREY, C_BG);
    _tft.drawString(b, 4, 192);
    _tft.setTextPadding(0);
}

// ---------------- TUNE screen ----------------
// Live SWR + tune state, L and C (value, number, relay bits), C-bank side,
// selected memory slot. Text is drawn with padding, so no flicker at 10 Hz.
void Ui::drawTune(const Results& r, const UiStatus& st) {
#if FEATURE_TUNER
    const TuneStatus& t = st.tune;
    const Reading& s = r.det[_det];
    char b[48], sw[12];

    // line 1: live SWR (big) and tune state (right)
    fmtSwr(sw, sizeof(sw), s.swr);
    snprintf(b, sizeof(b), "SWR %s", s.swr > 0 ? sw : "--");
    _tft.setTextFont(4);
    _tft.setTextDatum(TL_DATUM);
    _tft.setTextPadding(146);
    _tft.setTextColor(swrColor(s.swr), C_BG);
    _tft.drawString(b, 4, 25);

    uint16_t col = TFT_LIGHTGREY;
    if (tuneBusy(t.state))      { snprintf(b, sizeof(b), "%s %u/%u", TUNE_STATE_NAME[t.state], t.step, t.steps); col = TFT_YELLOW; }
    else if (t.state == TS_DONE || t.state == TS_FAILED) {
        snprintf(b, sizeof(b), "%s %.2f  %.1f s", TUNE_STATE_NAME[t.state], t.swrBest, t.timeMs / 1000.0f);
        col = t.state == TS_DONE ? TFT_GREEN : TFT_RED;
    } else {
        snprintf(b, sizeof(b), "%s", TUNE_STATE_NAME[t.state]);
        if (t.state != TS_IDLE) col = TFT_RED;
    }
    _tft.setTextFont(2);
    _tft.setTextDatum(MR_DATUM);
    _tft.setTextPadding(166);
    _tft.setTextColor(col, C_BG);
    _tft.drawString(b, 316, 37);

    // line 2: power, start / best SWR, memory use, relay board
    char pw[12];
    fmtPower(pw, sizeof(pw), s.fwd);
    if (!t.hwOk) snprintf(b, sizeof(b), "FWD %s   MCP23017 NOT FOUND", pw);
    else if (t.swrStart > 0) snprintf(b, sizeof(b), "FWD %s  start %.2f  mem %u/%d", pw, t.swrStart, t.memUsed, TUNE_MEM_COUNT);
    else snprintf(b, sizeof(b), "FWD %s   memories %u/%d", pw, t.memUsed, TUNE_MEM_COUNT);
    _tft.setTextFont(1);
    _tft.setTextDatum(TL_DATUM);
    _tft.setTextPadding(312);
    _tft.setTextColor(t.hwOk ? TFT_LIGHTGREY : TFT_MAGENTA, C_BG);
    _tft.drawString(b, 4, 54);

    // L and C rows: value, number and relay bits (MSB first)
    char bits[2][8];
    for (int k = 0; k < 2; k++) {
        uint8_t v = k == 0 ? t.cur.L : t.cur.C;
        for (int i = 0; i < 7; i++) bits[k][i] = (v & (1 << (6 - i))) ? '1' : '0';
        bits[k][7] = 0;
    }
    bool byp = t.cur.L == 0 && t.cur.C == 0;
    _tft.setTextFont(2);
    _tft.setTextPadding(144);
    _tft.setTextColor(C_FWD, C_BG);
    snprintf(b, sizeof(b), "L %.2f uH%s", tuneL_uH(t.cur.L), byp ? "  BYP" : "");
    _tft.drawString(b, 4, TR_L + 1);
    _tft.setTextColor(C_REF, C_BG);
    snprintf(b, sizeof(b), "C %u pF  %s", tuneC_pF(t.cur.C), t.cur.ant ? "ANT" : "TX");
    _tft.drawString(b, 4, TR_C + 1);
    _tft.setTextFont(1);
    _tft.setTextColor(TFT_LIGHTGREY, C_BG);
    snprintf(b, sizeof(b), "#%03u  %s", t.cur.L, bits[0]);
    _tft.drawString(b, 4, TR_L + 20);
    snprintf(b, sizeof(b), "#%03u  %s  side", t.cur.C, bits[1]);
    _tft.drawString(b, 4, TR_C + 20);

    // selected memory slot
    const TuneMem& e = t.memSelEntry;
    if (e.flags & TMEM_VALID) {
        if (e.swr10) snprintf(b, sizeof(b), "M%02u L%u C%u %s %.1f", t.memSel, e.L, e.C, (e.flags & TMEM_ANT) ? "A" : "T", e.swr10 / 10.0f);
        else         snprintf(b, sizeof(b), "M%02u L%u C%u %s", t.memSel, e.L, e.C, (e.flags & TMEM_ANT) ? "A" : "T");
    } else {
        snprintf(b, sizeof(b), "M%02u  empty", t.memSel);
    }
    _tft.setTextFont(2);
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextPadding(152);
    _tft.setTextColor((e.flags & TMEM_VALID) ? TFT_WHITE : TFT_DARKGREY, C_BG);
    _tft.drawString(b, 121, TR_M + 14);
    _tft.setTextPadding(0);
#else
    (void)r; (void)st;
#endif
}

// ---------------- CROSS screen: cross-needle meter ----------------
// Two needles as on a classic cross-needle SWR meter:
//   FWD needle pivots bottom-left and reads the green scale on the right,
//   REF needle pivots bottom-right and reads the orange scale on the left.
// With no power the needles cross at the top centre; more power moves the crossing
// down, and the dotted curve it sits on is the SWR. Deflection ~ sqrt(P / full scale)
// (= bridge voltage, as a diode meter). REF full scale = FWD full scale / CROSS_REF_RATIO.
// Drawn in an 8-bit sprite (57 kB, only while this screen is shown), pushed at 10 Hz.
// CrowPanel: drawn at full panel resolution (CR_S = 2), see drawCrossNative().
#if CROW_PANEL
#define CR_S        CROW_SCALE              // native scale on the CrowPanel
#else
#define CR_S        1
#endif
#define CR_Y0       HDR_H                   // sprite top on the screen
#define CR_H        178                     // sprite height (22 .. 199)
#define CR_LX       2.0f                    // FWD needle pivot (screen coordinates)
#define CR_RX       317.0f                  // REF needle pivot
#define CR_PY       198.0f
#define CR_C0X      159.5f                  // needles cross here with no power
#define CR_C0Y      48.0f
#define CR_SWING    0.7330f                 // full-scale swing, 42 degrees
#define CR_RS       228.0f                  // scale radius = needle length
#define CR_NCURVE   5
#define CR_NPTS     (75 * CR_S)              // dots per SWR curve
#define C_CURVE     0x05FF                  // SWR curves (light blue)
#define C_NDL_F     0x97F2                  // FWD needle (light green)
#define C_NDL_R     0xFDEB                  // REF needle (light orange)

static const float CR_SWR[CR_NCURVE] = { 1.2f, 1.5f, 2.0f, 3.0f, 5.0f };
static const char* const CR_SWR_TXT[CR_NCURVE] = { "1.2", "1.5", "2", "3", "5" };
static const float CR_LAB_Y[CR_NCURVE] = { 182, 165, 160, 160, 160 };   // label height (screen y), clear of the scales
static float   crCurve[CR_NCURVE][CR_NPTS][2];      // dotted SWR curves (screen coordinates, 320x240)
static int     crN[CR_NCURVE];
static float   crLab[CR_NCURVE][2];                 // curve label positions (screen coordinates)
static float   crPhi0 = 0;
static bool    crReady = false;

static void crPoint(float px, float phi, int side, float r, float& x, float& y) {
    x = px + side * r * sinf(phi);
    y = CR_PY - r * cosf(phi);
}
// crossing of the FWD needle (angle phiF from vertical, leaning right) and the REF needle
static bool crCross(float phiF, float phiR, float& x, float& y) {
    float ax = sinf(phiF), ay = -cosf(phiF), bx = -sinf(phiR), by = -cosf(phiR);
    float det = ax * (-by) - ay * (-bx);
    if (fabsf(det) < 1e-6f) return false;
    float t = ((CR_RX - CR_LX) * (-by)) / det;
    x = CR_LX + t * ax;
    y = CR_PY + t * ay;
    return true;
}
static void crInit() {
    crPhi0 = atan2f(CR_C0X - CR_LX, CR_PY - CR_C0Y);
    float k0 = sqrtf((float)CROSS_REF_RATIO);
    for (int c = 0; c < CR_NCURVE; c++) {
        float g = (CR_SWR[c] - 1) / (CR_SWR[c] + 1);
        float k = g * k0;                   // REF deflection / FWD deflection on this curve
        int n = 0; float best = 1e9f;
        crLab[c][0] = crLab[c][1] = -100;
        for (int i = 1; i <= 4 * CR_NPTS && n < CR_NPTS; i += 4) {
            float dF = i / (4.0f * CR_NPTS), dR = dF * k;
            if (dR > 1) break;
            float x, y;
            if (!crCross(crPhi0 + dF * CR_SWING, crPhi0 + dR * CR_SWING, x, y)) continue;
            crCurve[c][n][0] = x;
            crCurve[c][n][1] = y;
            if (fabsf(y - CR_LAB_Y[c]) < best) { best = fabsf(y - CR_LAB_Y[c]); crLab[c][0] = x; crLab[c][1] = y; }
            n++;
        }
        crN[c] = n;
    }
    crReady = true;
}

void Ui::crossBegin() {
    if (!crReady) crInit();
    if (_spr) return;
    _spr = new TFT_eSprite(&_tft);
#if CROW_PANEL
    _spr->setColorDepth(16);                    // 640x356 in PSRAM, copied 1:1 to the panel
    _spr->setAttribute(PSRAM_ENABLE, true);
#else
    _spr->setColorDepth(8);
#endif
    if (!_spr->createSprite(320 * CR_S, CR_H * CR_S)) {
        log_e("CROSS: no memory for the sprite (%u bytes free)", ESP.getFreeHeap());
        delete _spr; _spr = nullptr;
    }
#if CROW_PANEL
    if (_spr) crowNativeBand(CR_Y0, CR_Y0 + CR_H);   // the 2x canvas copy skips this band
#endif
    _ndF = _ndR = 0;
}

void Ui::crossEnd() {
#if CROW_PANEL
    crowNativeBand(0, 0);                       // band back to the 2x canvas copy
#endif
    if (!_spr) return;
    _spr->deleteSprite();
    delete _spr; _spr = nullptr;
}

void Ui::drawCross(const Results& r) {
    if (!_spr) {
        _tft.setTextFont(2); _tft.setTextDatum(MC_DATUM); _tft.setTextColor(TFT_RED, C_BG);
        _tft.drawString("Not enough memory for this view", 160, 110);
        return;
    }
    const Reading& s = r.det[_det];
    float fs  = autorange(0, r.det[DET_PEAK].fwd);          // same range logic as METER
    float fsR = fs / CROSS_REF_RATIO;
    float tF = sqrtf(constrain(s.fwd / fs, 0.0f, 1.0f));
    float tR = sqrtf(constrain(s.ref / fsR, 0.0f, 1.0f));
    _ndF += (tF - _ndF) * CROSS_DAMP;                         // needle damping
    _ndR += (tR - _ndR) * CROSS_DAMP;

    TFT_eSprite& sp = *_spr;
#if CROW_PANEL
    drawCrossNative(sp, s, fs, fsR);
    return;
#endif
    sp.fillSprite(TFT_BLACK);
    char b[24];

    // scales: FWD around the left pivot (drawn on the right), REF around the right pivot
    static const float TICK[] = { 0, 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 1 };
    for (int side = 0; side < 2; side++) {
        float px = side == 0 ? CR_LX : CR_RX;
        int dir = side == 0 ? 1 : -1;
        uint16_t col = side == 0 ? C_FWD : C_REF;
        float full = side == 0 ? fs : fsR;
        float x0, y0, x1, y1;
        crPoint(px, crPhi0, dir, CR_RS, x0, y0);
        for (int i = 1; i <= 40; i++) {                     // arc
            crPoint(px, crPhi0 + CR_SWING * i / 40, dir, CR_RS, x1, y1);
            sp.drawLine(x0, y0 - CR_Y0, x1, y1 - CR_Y0, col);
            sp.drawLine(x0 + dir, y0 - CR_Y0, x1 + dir, y1 - CR_Y0, col);
            x0 = x1; y0 = y1;
        }
        sp.setTextFont(1);
        sp.setTextDatum(MC_DATUM);
        sp.setTextColor(col);
        for (float f : TICK) {                              // ticks and labels
            float phi = crPhi0 + CR_SWING * sqrtf(f);
            crPoint(px, phi, dir, CR_RS, x0, y0);
            crPoint(px, phi, dir, CR_RS + 6, x1, y1);
            sp.drawLine(x0, y0 - CR_Y0, x1, y1 - CR_Y0, col);
            if (f == 0.05f || f == 0.75f) continue;
            crPoint(px, phi, dir, CR_RS + 15, x1, y1);
            snprintf(b, sizeof(b), "%g", full * f);
            sp.drawString(b, x1, y1 - CR_Y0);
        }
    }

    // SWR curves with labels
    for (int c = 0; c < CR_NCURVE; c++)
        for (int i = 0; i < crN[c]; i++)
            sp.drawPixel(lroundf(crCurve[c][i][0]), lroundf(crCurve[c][i][1] - CR_Y0), C_CURVE);
    sp.setTextColor(C_CURVE, TFT_BLACK);
    sp.setTextDatum(ML_DATUM);
    for (int c = 0; c < CR_NCURVE; c++)
        sp.drawString(CR_SWR_TXT[c], (int16_t)crLab[c][0] + 2, (int16_t)(crLab[c][1] - CR_Y0));

    // needles (2 px) and the crossing point
    float fx, fy, rx, ry;
    crPoint(CR_LX, crPhi0 + _ndF * CR_SWING, 1, CR_RS, fx, fy);
    crPoint(CR_RX, crPhi0 + _ndR * CR_SWING, -1, CR_RS, rx, ry);
    sp.drawLine(CR_LX, CR_PY - CR_Y0, fx, fy - CR_Y0, C_NDL_F);
    sp.drawLine(CR_LX, CR_PY - CR_Y0 - 1, fx, fy - CR_Y0 - 1, C_NDL_F);
    sp.drawLine(CR_RX, CR_PY - CR_Y0, rx, ry - CR_Y0, C_NDL_R);
    sp.drawLine(CR_RX, CR_PY - CR_Y0 - 1, rx, ry - CR_Y0 - 1, C_NDL_R);
    float cx, cy;
    if (s.swr > 0 && crCross(crPhi0 + _ndF * CR_SWING, crPhi0 + _ndR * CR_SWING, cx, cy))
        sp.drawCircle(cx, cy - CR_Y0, 3, TFT_YELLOW);

    // readouts in the top corners
    char sw[12];
    fmtSwr(sw, sizeof(sw), s.swr);
    snprintf(b, sizeof(b), "SWR %s", sw);
    sp.setTextDatum(TL_DATUM);
    sp.setTextFont(4);
    sp.setTextColor(swrColor(s.swr));
    sp.drawString(b, 4, 2);
    sp.setTextFont(2);
    sp.setTextColor(C_REF);
    fmtPower(sw, sizeof(sw), s.ref);
    snprintf(b, sizeof(b), "REF %s", sw);
    sp.drawString(b, 4, 30);
    sp.setTextDatum(TR_DATUM);
    sp.setTextColor(C_FWD);
    fmtPower(sw, sizeof(sw), s.fwd);
    snprintf(b, sizeof(b), "FWD %s", sw);
    sp.drawString(b, 316, 4);
    sp.setTextFont(1);
    sp.setTextColor(TFT_LIGHTGREY);
    snprintf(b, sizeof(b), "FS %g / %g W", fs, fsR);
    sp.drawString(b, 316, 24);

    sp.pushSprite(0, CR_Y0);
}

#if CROW_PANEL
// ---------------- CROSS at full panel resolution (CrowPanel) ----------------
// Same geometry as the 320x240 version, every coordinate x CR_S (2), drawn into a
// 640x356 sprite that is copied 1:1 to the panel (rows 44..399). Anti-aliased lines,
// finer dotted curves and real fonts instead of doubled pixels.
#define CRN_W   (320 * CR_S)
#define CRN_H   (CR_H * CR_S)
static inline float crX(float x) { return x * CR_S; }
static inline float crY(float y) { return (y - CR_Y0) * CR_S; }

void Ui::drawCrossNative(TFT_eSprite& sp, const Reading& s, float fs, float fsR) {
    char b[24];
    sp.fillSprite(TFT_BLACK);

    // scales: arcs (3 px), ticks (2 px) and labels (font 2)
    static const float TICK[] = { 0, 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 1 };
    for (int side = 0; side < 2; side++) {
        float px = side == 0 ? CR_LX : CR_RX;
        int dir = side == 0 ? 1 : -1;
        uint16_t col = side == 0 ? C_FWD : C_REF;
        float full = side == 0 ? fs : fsR;
        float x0, y0, x1, y1;
        crPoint(px, crPhi0, dir, CR_RS, x0, y0);
        for (int i = 1; i <= 80; i++) {
            crPoint(px, crPhi0 + CR_SWING * i / 80, dir, CR_RS, x1, y1);
            sp.drawWideLine(crX(x0), crY(y0), crX(x1), crY(y1), 3, col, TFT_BLACK);
            x0 = x1; y0 = y1;
        }
        sp.setTextFont(2);
        sp.setTextDatum(MC_DATUM);
        sp.setTextColor(col);
        for (float f : TICK) {
            float phi = crPhi0 + CR_SWING * sqrtf(f);
            crPoint(px, phi, dir, CR_RS, x0, y0);
            crPoint(px, phi, dir, CR_RS + 6, x1, y1);
            sp.drawWideLine(crX(x0), crY(y0), crX(x1), crY(y1), 2, col, TFT_BLACK);
            if (f == 0.05f || f == 0.75f) continue;
            crPoint(px, phi, dir, CR_RS + 15, x1, y1);
            snprintf(b, sizeof(b), "%g", full * f);
            sp.drawString(b, crX(x1), crY(y1));
        }
    }

    // SWR curves: dots of 2x2 px, labels in font 2
    for (int c = 0; c < CR_NCURVE; c++)
        for (int i = 0; i < crN[c]; i++)
            sp.fillRect(lroundf(crX(crCurve[c][i][0])) - 1, lroundf(crY(crCurve[c][i][1])) - 1, 2, 2, C_CURVE);
    sp.setTextFont(2);
    sp.setTextColor(C_CURVE, TFT_BLACK);
    sp.setTextDatum(ML_DATUM);
    for (int c = 0; c < CR_NCURVE; c++) sp.drawString(CR_SWR_TXT[c], crX(crLab[c][0]) + 5, crY(crLab[c][1]));

    // needles (4 px, blended over the curves), pivots and the crossing point
    float fx, fy, rx, ry;
    crPoint(CR_LX, crPhi0 + _ndF * CR_SWING, 1, CR_RS, fx, fy);
    crPoint(CR_RX, crPhi0 + _ndR * CR_SWING, -1, CR_RS, rx, ry);
    sp.drawWideLine(crX(CR_LX), crY(CR_PY), crX(fx), crY(fy), 4, C_NDL_F);
    sp.drawWideLine(crX(CR_RX), crY(CR_PY), crX(rx), crY(ry), 4, C_NDL_R);
    sp.fillCircle(crX(CR_LX), crY(CR_PY), 6, C_NDL_F);
    sp.fillCircle(crX(CR_RX), crY(CR_PY), 6, C_NDL_R);
    float cx, cy;
    if (s.swr > 0 && crCross(crPhi0 + _ndF * CR_SWING, crPhi0 + _ndR * CR_SWING, cx, cy)) {
        sp.drawSmoothCircle(crX(cx), crY(cy), 7, TFT_YELLOW, TFT_BLACK);
        sp.drawSmoothCircle(crX(cx), crY(cy), 6, TFT_YELLOW, TFT_BLACK);
    }

    // readouts in the top corners (FreeSans fonts)
    char sw[12];
    fmtSwr(sw, sizeof(sw), s.swr);
    snprintf(b, sizeof(b), "SWR %s", sw);
    sp.setTextDatum(TL_DATUM);
    sp.setFreeFont(&FreeSansBold24pt7b);
    sp.setTextColor(swrColor(s.swr));
    sp.drawString(b, 8, 6);
    sp.setFreeFont(&FreeSansBold12pt7b);
    sp.setTextColor(C_REF);
    fmtPower(sw, sizeof(sw), s.ref);
    snprintf(b, sizeof(b), "REF %s", sw);
    sp.drawString(b, 8, 62);
    sp.setTextDatum(TR_DATUM);
    sp.setTextColor(C_FWD);
    fmtPower(sw, sizeof(sw), s.fwd);
    snprintf(b, sizeof(b), "FWD %s", sw);
    sp.drawString(b, CRN_W - 8, 8);
    sp.setTextFont(2);                              // also ends the free font
    sp.setTextColor(TFT_LIGHTGREY);
    snprintf(b, sizeof(b), "FS %g / %g W", fs, fsR);
    sp.drawString(b, CRN_W - 8, 40);

    crowPushNative(sp, CROW_X0, CROW_Y0 + CR_Y0 * CROW_SCALE, CRN_W, CRN_H);
}
#endif


void Ui::update(const Results& r, const UiStatus& st) {
    bool full = _dirty;
    if (full) drawStatic();
    drawHeader(st, full);
    switch (_screen) {
        case SCR_METER: drawMeter(r); break;
        case SCR_TABLE: drawTable(r); break;
        case SCR_MENU:  drawMenu(r, st); break;
        case SCR_TUNE:  drawTune(r, st); break;
        case SCR_CROSS: drawCross(r); break;
    }
    _dirty = false;
}

UiAction Ui::hitTest(int16_t x, int16_t y) {
    if (_screen != SCR_MENU &&
        x >= BADGE.x && x < BADGE.x + BADGE.w && y < HDR_H + 4) return ACT_DET;
    for (int i = 0; i < _nBtn; i++) {
        const Button& b = _btn[i];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
            drawButton(b, true);
            if (present) present();             // canvas display: make the pressed state visible
            delay(120);
            drawButton(b, false);
            return b.act;
        }
    }
    return ACT_NONE;
}
