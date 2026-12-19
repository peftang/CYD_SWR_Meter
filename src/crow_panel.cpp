// crow_panel.cpp  -  CrowPanel 5" display and touch for the SWR monitor (see crow_panel.h)
#include "crow_panel.h"
#if CROW_PANEL
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "i2c_lock.h"

// ---------------- RGB panel (same pins and timing as ESP32_PwrMon_CrowPanel5) ----------------
// Bounce buffer (last argument, 20 lines): an interrupt copies the next lines from the
// framebuffer into internal RAM and the LCD DMA only reads internal RAM. Without it the
// picture faded and jumped sideways whenever the CPU used PSRAM. 9 MHz pixel clock as in
// Elecrow's ESP-IDF example; big endian, so TFT_eSPI's byte-swapped pixels are used as they are.
static Arduino_ESP32RGBPanel* rgbBus = new Arduino_ESP32RGBPanel(
    40 /* DE */, 41 /* VSYNC */, 39 /* HSYNC */, 0 /* PCLK */,
    45 /* R0 */, 48 /* R1 */, 47 /* R2 */, 21 /* R3 */, 14 /* R4 */,
    5  /* G0 */, 6  /* G1 */, 7  /* G2 */, 15 /* G3 */, 16 /* G4 */, 4 /* G5 */,
    8  /* B0 */, 3  /* B1 */, 46 /* B2 */, 9  /* B3 */, 1  /* B4 */,
    0 /* hsync_polarity */, 8 /* hsync_front_porch */, 4 /* hsync_pulse_width */, 43 /* hsync_back_porch */,
    0 /* vsync_polarity */, 8 /* vsync_front_porch */, 4 /* vsync_pulse_width */, 12 /* vsync_back_porch */,
    1 /* pclk_active_neg */, 9000000 /* pclk Hz */,
    true /* big endian */, 0 /* de_idle_high */, 0 /* pclk_idle_high */,
    CROW_PANEL_W * 20 /* bounce buffer, pixels */);
static Arduino_RGB_Display* panel = new Arduino_RGB_Display(CROW_PANEL_W, CROW_PANEL_H, rgbBus, 0, false);

static TFT_eSprite* cv = nullptr;           // 320x240 UI canvas
static uint16_t*    fb = nullptr;           // panel framebuffer, 800x480
static uint16_t*    shadow = nullptr;       // canvas as last copied, to find changed rows
static const int    CW = 320, CH = 240;
static int          bandY0 = 0, bandY1 = 0; // canvas rows drawn natively (not copied by crowFlush)

bool crowBegin(TFT_eSprite& canvas) {
    log_i("CrowPanel: RGB panel %dx%d, PSRAM free %u", CROW_PANEL_W, CROW_PANEL_H, ESP.getFreePsram());
    if (!panel->begin()) { log_e("CrowPanel: panel->begin() failed (OPI PSRAM enabled?)"); return false; }
    panel->fillScreen(0);
    panel->flush(true);
    fb = panel->getFramebuffer();
    pinMode(CROW_BL_PIN, OUTPUT);
    digitalWrite(CROW_BL_PIN, HIGH);

    cv = &canvas;
    canvas.setColorDepth(16);
    canvas.setAttribute(PSRAM_ENABLE, true);
    if (!canvas.createSprite(CW, CH)) { log_e("CrowPanel: canvas sprite failed"); return false; }
    canvas.fillSprite(TFT_BLACK);
    shadow = (uint16_t*)ps_malloc(CW * CH * 2);
    if (shadow) memset(shadow, 0xA5, CW * CH * 2);   // differs from any canvas: first flush copies all
    log_i("CrowPanel: canvas %dx%d at %dx, framebuffer %s, PSRAM free %u", CW, CH, CROW_SCALE,
          fb ? "ok" : "MISSING", ESP.getFreePsram());
    return fb && shadow;
}

// Copy every canvas row that changed to the framebuffer, each pixel as 2x2.
// Pauses 1 ms every 32 rows so a full-screen copy does not starve the LCD DMA.
void crowFlush() {
    if (!cv || !fb || !shadow) return;
    const uint16_t* src = (const uint16_t*)cv->getPointer();
    if (!src) return;
    int copied = 0;
    for (int y = 0; y < CH; y++) {
        if (y >= bandY0 && y < bandY1) continue;   // drawn natively, see crowPushNative()
        const uint16_t* s = src + y * CW;
        uint16_t* sh = shadow + y * CW;
        if (memcmp(s, sh, CW * 2) == 0) continue;
        memcpy(sh, s, CW * 2);
        uint16_t* d0 = fb + (CROW_Y0 + y * CROW_SCALE) * CROW_PANEL_W + CROW_X0;
        uint32_t* d32 = (uint32_t*)d0;          // CROW_X0 is even: 4-byte aligned
        for (int x = 0; x < CW; x++) { uint32_t v = s[x]; d32[x] = v | (v << 16); }
        memcpy(d0 + CROW_PANEL_W, d0, CW * CROW_SCALE * 2);   // second row of the 2x2 pixel
        if ((++copied & 31) == 0) vTaskDelay(1);
    }
}

// ---------------- native drawing for a band of the screen ----------------
void crowNativeBand(int y0, int y1) {
    if (y1 <= y0 && shadow && bandY1 > bandY0)                  // band ends: copy those rows again
        memset(shadow + bandY0 * CW, 0xA5, (bandY1 - bandY0) * CW * 2);
    bandY0 = y0; bandY1 = y1 > y0 ? y1 : y0;
}

// Copy a full-resolution sprite straight to the framebuffer, only rows that differ.
void crowPushNative(TFT_eSprite& spr, int px, int py, int w, int h) {
    if (!fb) return;
    const uint16_t* src = (const uint16_t*)spr.getPointer();
    if (!src || px < 0 || py < 0 || px + w > CROW_PANEL_W || py + h > CROW_PANEL_H) return;
    int copied = 0;
    for (int y = 0; y < h; y++) {
        const uint16_t* s = src + y * w;
        uint16_t* d = fb + (py + y) * CROW_PANEL_W + px;
        if (memcmp(s, d, w * 2) == 0) continue;
        memcpy(d, s, w * 2);
        if ((++copied & 63) == 0) vTaskDelay(1);    // do not starve the LCD DMA on a full redraw
    }
}

// ---------------- GT911 touch (I2C, polled) ----------------
static uint8_t  gtAddr = 0;                 // 0x5D or 0x14, found at start-up
static bool     gtDown = false;
static uint16_t gtX = 0, gtY = 0;

static bool gtRead(uint16_t reg, uint8_t* buf, uint8_t len) {
    Wire.beginTransmission(gtAddr);
    Wire.write(reg >> 8); Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(gtAddr, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}
static void gtWrite(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(gtAddr);
    Wire.write(reg >> 8); Wire.write(reg & 0xFF); Wire.write(val);
    Wire.endTransmission();
}

void crowTouchBegin() {
    I2cLock lock;                               // the bus may already be in use by the ADS1115
    Wire.begin(CROW_GT911_SDA, CROW_GT911_SCL, 400000);   // no-op if the SWR task started it
    const uint8_t addrs[] = { 0x5D, 0x14 };
    for (uint8_t a : addrs) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) { gtAddr = a; break; }
    }
    if (gtAddr) log_i("CrowPanel: GT911 touch at 0x%02X", gtAddr);
    else        log_w("CrowPanel: GT911 touch NOT found");
}

bool crowTouch(int16_t& x, int16_t& y) {
    if (!gtAddr) return false;
    uint8_t st;
    I2cLock lock;                               // status, point and acknowledge in one go
    if (gtRead(0x814E, &st, 1) && (st & 0x80)) {           // new data
        uint8_t n = st & 0x0F;                                // number of touch points
        if (n >= 1 && n <= 5) {
            uint8_t p[7];                                     // point 1: id, xL, xH, yL, yH, sizeL, sizeH
            if (gtRead(0x814F, p, 7)) { gtX = p[1] | (p[2] << 8); gtY = p[3] | (p[4] << 8); }
            gtDown = true;
        } else {
            gtDown = false;
        }
        gtWrite(0x814E, 0);                                   // acknowledge
    }
    if (!gtDown) return false;
    int px = gtX, py = gtY;
#if CROW_TOUCH_SWAP_XY
    int t = px; px = py; py = t;
#endif
#if CROW_TOUCH_FLIP_X
    px = CROW_PANEL_W - 1 - px;
#endif
#if CROW_TOUCH_FLIP_Y
    py = CROW_PANEL_H - 1 - py;
#endif
    // outside the 640x480 area -> -1, which is outside every button
    x = px < CROW_X0 ? -1 : (px - CROW_X0) / CROW_SCALE;
    y = py < CROW_Y0 ? -1 : (py - CROW_Y0) / CROW_SCALE;
    return true;
}

#endif // CROW_PANEL
