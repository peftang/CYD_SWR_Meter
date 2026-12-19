// ui_task.cpp  -  UI task
#include "ui_task.h"
#if CROW_PANEL
#include "crow_panel.h"
#endif
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

extern const char* const COMPILED;

static const char* const CMD_NAME[CMD_COUNT] = { "TUNE", "BYPASS", "ON", "OFF" };

#if !CROW_PANEL
// Pins that are held at their "off" level during deep sleep
static const gpio_num_t HOLD_PINS[] = {
    (gpio_num_t)DISPLAY_BACKLIGHT, (gpio_num_t)RED_LED_PIN,
    (gpio_num_t)GREEN_LED_PIN,     (gpio_num_t)BLUE_LED_PIN };

#endif

#if CROW_PANEL
UiTask::UiTask() : _ui(_tft) {}
#else
UiTask::UiTask() : _touch(_tft, ETOUCH_CS, ETOUCH_IRQ, _hspi), _ui(_tft) {}
#endif

// ---------------- hardware / settings ----------------
void UiTask::initHardware() {
#if CROW_PANEL
    // CrowPanel 5": RGB panel + canvas, GT911 touch. The CYD pins (LEDs 4/16/17,
    // backlight 21, touch SPI, GPIO36) are panel or PSRAM pins on this board: not touched.
    gpio_hold_dis((gpio_num_t)CROW_BL_PIN);     // held LOW during deep sleep (crow_battery)
    gpio_deep_sleep_hold_dis();
    crowBegin(_tft);
    crowTouchBegin();
    _ui.present = crowFlush;                    // show button feedback at once
    return;
#endif
    // release the pin hold set before deep sleep (no effect after a normal reset)
#if !CROW_PANEL
    gpio_deep_sleep_hold_dis();
    for (gpio_num_t p : HOLD_PINS) gpio_hold_dis(p);
    pinMode(SLEEP_WAKE_GPIO , INPUT);
    pinMode(DISPLAY_BACKLIGHT, OUTPUT);
    digitalWrite(DISPLAY_BACKLIGHT, HIGH);
    pinMode(RED_LED_PIN, OUTPUT);
    pinMode(GREEN_LED_PIN, OUTPUT);
    pinMode(BLUE_LED_PIN, OUTPUT);
    digitalWrite(RED_LED_PIN, LED_OFF);
    digitalWrite(GREEN_LED_PIN, LED_OFF);
    digitalWrite(BLUE_LED_PIN, LED_OFF);

    _tft.init();
    _tft.setRotation(SCREEN_ROTATION);

    _hspi.begin(ETOUCH_SCK, ETOUCH_MISO, ETOUCH_MOSI, ETOUCH_CS);
    _touch.init();
    TFT_eTouchBase::Calibation cal = TOUCH_CAL;
    _touch.setCalibration(cal);
#endif
}

void UiTask::bootScreen() {
    _tft.fillScreen(TFT_BLACK);
    _tft.setTextFont(2);
    _tft.setTextColor(TFT_WHITE, TFT_BLACK);
    _tft.setCursor(0, 0);
    _tft.println(PROGVERSION);
    _tft.print("Compiled: "); _tft.println(COMPILED);
#if FEATURE_MQTT
    _tft.printf("WiFi %s  MQTT %s:%d\n", _SSID, _BROKERIP, _BROKERPORT);
#else
    _tft.println("WiFi/MQTT disabled (FEATURE_MQTT 0)");
#endif
#if FEATURE_DEEP_SLEEP
    _tft.printf("Deep sleep after %d min idle, CPU %lu MHz\n", SLEEP_TIMEOUT_MIN, (unsigned long)getCpuFrequencyMhz());
#endif
    _tft.printf("SWR core %d  UI core %d  COMMS core %d\n", SWR_CORE, UI_CORE, COMMS_CORE);
#if FEATURE_MONITOR
    _tft.setTextColor(TFT_CYAN, TFT_BLACK);
    _tft.printf("MONITOR: readings from MQTT %s\n", MQTT_TOPIC_SWR);
    bool adc = true;
#else
    // wait (max 1 s) for the first measurement to learn if the ADC is present
    Results r;
    bool adc = xQueuePeek(qResults, &r, pdMS_TO_TICKS(1000)) == pdTRUE && r.adcOk;
    _tft.setTextColor(adc ? TFT_GREEN : TFT_MAGENTA, TFT_BLACK);
    _tft.println(adc ? "ADS1115 found at 0x48" : "ADS1115 NOT found - simulation mode");
#endif
#if FEATURE_TUNER
    TuneStatus ts;
    bool mcp = xQueuePeek(qTune, &ts, 0) == pdTRUE && ts.hwOk;
    _tft.setTextColor(mcp ? TFT_GREEN : TFT_MAGENTA, TFT_BLACK);
    _tft.printf(mcp ? "MCP23017 found at 0x%02X, %u memories\n" : "MCP23017 NOT found at 0x%02X - relays simulated\n",
                TUNE_MCP_ADDR, mcp ? ts.memUsed : 0);
    adc = adc && mcp;
#endif
#if CROW_PANEL
    crowFlush();                                    // show the boot screen before the pause
#endif
    vTaskDelay(pdMS_TO_TICKS(adc ? 800 : 2500));
}

void UiTask::loadSettings() {
    _prefs.begin("swrm", true);
    _cal[BAND_HF][0]  = _prefs.getFloat("calF", 1.0f);     // HF: same keys as before
    _cal[BAND_HF][1]  = _prefs.getFloat("calR", 1.0f);
    _cal[BAND_VHF][0] = _prefs.getFloat("calF2", 1.0f);    // VHF/UHF bridge
    _cal[BAND_VHF][1] = _prefs.getFloat("calR2", 1.0f);
    uint8_t d = _prefs.getUChar("det", DET_RMS);
    uint8_t v = _prefs.getUChar("view", SCR_METER);
    _prefs.end();
    for (auto& b : _cal) for (float& c : b) c = constrain(c, CAL_MIN, CAL_MAX);
    _det = d < DET_COUNT ? (Detector)d : DET_RMS;
    _mainView = v == SCR_TABLE ? SCR_TABLE : SCR_METER;
    if (v == SCR_CROSS) _mainView = SCR_CROSS;
#if FEATURE_TUNER
    if (v == SCR_TUNE) _mainView = SCR_TUNE;
#endif
    log_i("Settings: HF cal %.2f/%.2f  VHF cal %.2f/%.2f  det %s view %d", _cal[0][0], _cal[0][1],
          _cal[1][0], _cal[1][1], DET_NAME[_det], _mainView);
}

void UiTask::saveSettings() {
    _prefs.begin("swrm", false);
    _prefs.putFloat("calF",  _cal[BAND_HF][0]);
    _prefs.putFloat("calR",  _cal[BAND_HF][1]);
    _prefs.putFloat("calF2", _cal[BAND_VHF][0]);
    _prefs.putFloat("calR2", _cal[BAND_VHF][1]);
    _prefs.putUChar("det", _det);
    _prefs.putUChar("view", _mainView);
    _prefs.end();
    log_i("Settings saved");
}

void UiTask::sendCal() {
#if FEATURE_MONITOR
    return;                                     // no SWR task: calibration is done at the source
#endif
    for (uint8_t b = 0; b < BAND_COUNT; b++) {     // both bridges
        SwrCtrl c = { SWR_SET_CAL, _cal[b][0], _cal[b][1], (int8_t)b, 0, 0 };
        xQueueSend(qSwrCtrl, &c, pdMS_TO_TICKS(10));
    }
}

void UiTask::sendTune(SwrCtrlType t, int8_t a, int8_t b, int8_t c) {
    SwrCtrl m = { t, 0, 0, a, b, c };
    if (xQueueSend(qSwrCtrl, &m, pdMS_TO_TICKS(10)) != pdTRUE) _ui.flash("SWR busy", TFT_RED);
}

void UiTask::sendComms(CommsMsgType t, uint8_t v) {
#if !FEATURE_MQTT
    (void)t; (void)v;                           // no COMMS task without MQTT
    return;
#endif
    CommsMsg m = { t, v };
    if (xQueueSend(qComms, &m, pdMS_TO_TICKS(10)) != pdTRUE) _ui.flash("COMMS busy", TFT_RED);
}

void UiTask::backlight(bool on) {
    if (on) _lastActivity = millis();
    if (on == _backlightOn) return;
    _backlightOn = on;
    digitalWrite(DISPLAY_BACKLIGHT, on ? HIGH : LOW);
}

void UiTask::setLeds() {
#if CROW_PANEL
    return;                                     // no RGB LED on the CrowPanel (its pins drive the panel)
#endif
    const Reading& s = _res.det[_det];
    digitalWrite(GREEN_LED_PIN, _res.carrier && s.swr <  2.5f ? LED_ON : LED_OFF);
    digitalWrite(RED_LED_PIN,   _res.carrier && s.swr >= 2.5f ? LED_ON : LED_OFF);
#if FEATURE_MQTT
    digitalWrite(BLUE_LED_PIN,  _net.mqtt ? LED_OFF : LED_ON);       // blue = no broker
#else
    digitalWrite(BLUE_LED_PIN,  LED_OFF);                            // no broker in use, save power
#endif
}

// ---------------- input ----------------
void UiTask::handleAction(UiAction a) {
#if FEATURE_MONITOR
    if (a >= ACT_CALF_DN && a <= ACT_PEAK_RST) { _ui.flash("Set on source meter", TFT_YELLOW); return; }
#endif
    switch (a) {
        case ACT_DET:
            _det = (Detector)((_det + 1) % DET_COUNT);
            _ui.setDetector(_det);
            sendComms(COMMS_SET_DET, _det);
            break;
        case ACT_VIEW:                              // METER -> TABLE -> CROSS (-> TUNE) -> METER
            if (_mainView == SCR_METER)      _mainView = SCR_TABLE;
            else if (_mainView == SCR_TABLE) _mainView = SCR_CROSS;
#if FEATURE_TUNER
            else if (_mainView == SCR_CROSS) _mainView = SCR_TUNE;
#endif
            else                             _mainView = SCR_METER;
            _ui.setScreen(_mainView);
            break;
#if FEATURE_TUNER
        // local tuner (SWR task); TUNE while tuning = abort
        case ACT_TUNE:
            if (tuneBusy(_tune.state)) sendTune(SWR_TUNE_ABORT);
            else { sendTune(SWR_TUNE_START); _ui.flash("Tuning...", TFT_YELLOW); }
            break;
        case ACT_BYPASS:   sendTune(SWR_TUNE_BYPASS); break;
        case ACT_L_DN8:    sendTune(SWR_TUNE_MANUAL, -8, 0); break;
        case ACT_L_DN1:    sendTune(SWR_TUNE_MANUAL, -1, 0); break;
        case ACT_L_UP1:    sendTune(SWR_TUNE_MANUAL,  1, 0); break;
        case ACT_L_UP8:    sendTune(SWR_TUNE_MANUAL,  8, 0); break;
        case ACT_C_DN8:    sendTune(SWR_TUNE_MANUAL, 0, -8); break;
        case ACT_C_DN1:    sendTune(SWR_TUNE_MANUAL, 0, -1); break;
        case ACT_C_UP1:    sendTune(SWR_TUNE_MANUAL, 0,  1); break;
        case ACT_C_UP8:    sendTune(SWR_TUNE_MANUAL, 0,  8); break;
        case ACT_SIDE:     sendTune(SWR_TUNE_MANUAL, 0, 0, 1); break;
        case ACT_MEM_PREV: sendTune(SWR_MEM_SEL, -1); break;
        case ACT_MEM_NEXT: sendTune(SWR_MEM_SEL,  1); break;
        case ACT_MEM_RCL:  sendTune(SWR_MEM_RECALL); break;
        case ACT_MEM_STO:  sendTune(SWR_MEM_STORE); break;
        case ACT_MEM_CLR:  sendTune(SWR_MEM_CLEAR); break;
        case ACT_MEM_CLRALL:
            if (_clrAllArmed && millis() - _clrAllArmed < 3000) { _clrAllArmed = 0; sendTune(SWR_MEM_CLEAR_ALL); }
            else { _clrAllArmed = millis(); _ui.flash("Tap again to clear", TFT_RED); }
            break;
#else
        case ACT_TUNE:   sendComms(COMMS_TUNER_CMD, CMD_TUNE);   break;
        case ACT_BYPASS: sendComms(COMMS_TUNER_CMD, CMD_BYPASS); break;
#endif
        case ACT_ON:     sendComms(COMMS_TUNER_CMD, CMD_ON);     break;
        case ACT_OFF:    sendComms(COMMS_TUNER_CMD, CMD_OFF);    break;
        case ACT_MENU:
            _calBand = _res.band < BAND_COUNT ? _res.band : BAND_HF;   // calibrate the band shown now
            memcpy(_menuCal, _cal, sizeof(_cal));
            _ui.setScreen(SCR_MENU);
            break;
        case ACT_CALF_DN: _cal[_calBand][0] = constrain(_cal[_calBand][0] - CAL_STEP, CAL_MIN, CAL_MAX); sendCal(); break;
        case ACT_CALF_UP: _cal[_calBand][0] = constrain(_cal[_calBand][0] + CAL_STEP, CAL_MIN, CAL_MAX); sendCal(); break;
        case ACT_CALR_DN: _cal[_calBand][1] = constrain(_cal[_calBand][1] - CAL_STEP, CAL_MIN, CAL_MAX); sendCal(); break;
        case ACT_CALR_UP: _cal[_calBand][1] = constrain(_cal[_calBand][1] + CAL_STEP, CAL_MIN, CAL_MAX); sendCal(); break;
        case ACT_PEAK_RST: {
            SwrCtrl c = { SWR_RESET_PEAK, 0, 0, 0, 0, 0 };
            xQueueSend(qSwrCtrl, &c, pdMS_TO_TICKS(10));
            _ui.flash("Peak reset", TFT_CYAN);
            break;
        }
        case ACT_SAVE:
            saveSettings();
            _ui.setScreen(_mainView);
            _ui.flash("Saved", TFT_GREEN);
            break;
        case ACT_BACK:                              // discard unsaved calibration
            memcpy(_cal, _menuCal, sizeof(_cal));
            sendCal();
            _ui.setScreen(_mainView);
            break;
        case ACT_SLEEP:
#if FEATURE_DEEP_SLEEP
            deepSleep();
#endif
            break;
        default: break;
    }
}

void UiTask::pollTouch() {
    int16_t x, y;
#if CROW_PANEL
    bool touched = crowTouch(x, y);
#else
    bool touched = _touch.getXY(x, y);
#endif
    if (touched) {
        if (_penDown) return;                       // act on pen-down only
        _penDown = true;
        if (!_backlightOn) { backlight(true); return; }   // first touch only wakes
        backlight(true);
        log_d("Touch (%d,%d)", x, y);
        handleAction(_ui.hitTest(x, y));
    } else if (_penDown) {
        _penDown = false;
#if !CROW_PANEL
        _touch.reset();
#endif
    }
}

void UiTask::pollEvents() {
    UiEvent ev;
    while (xQueueReceive(qUiEvent, &ev, 0) == pdTRUE) {
        char b[24];
        if (ev.ok) snprintf(b, sizeof(b), "%s sent", ev.cmd < CMD_COUNT ? CMD_NAME[ev.cmd] : "?");
        else       snprintf(b, sizeof(b), "MQTT offline");
        _ui.flash(b, ev.ok ? TFT_YELLOW : TFT_RED);
    }
    xQueuePeek(qNetStatus, &_net, 0);               // keeps the old value if nothing new
#if FEATURE_TUNER
    if (xQueuePeek(qTune, &_tune, 0) == pdTRUE && _tune.msgSeq != _tuneMsgSeq) {
        _tuneMsgSeq = _tune.msgSeq;
        bool bad = _tune.state == TS_FAILED || _tune.state == TS_NO_RF || _tune.state == TS_HI_PWR || _tune.state == TS_ABORTED;
        _ui.flash(_tune.msg, bad ? TFT_RED : TFT_GREEN);
    }
#endif
}

// ---------------- display ----------------
void UiTask::frame() {
    xQueuePeek(qResults, &_res, 0);
    // Real RF wakes the display and counts as activity. Simulated RF (no ADS1115)
    // does not, otherwise the meter never becomes idle on the bench.
    if (_res.carrier && _res.adcOk) backlight(true);
    if (_backlightOn && millis() - _lastActivity > BACKLIGHT_TIMEOUT_MS) backlight(false);
#if FEATURE_DEEP_SLEEP
    if (SLEEP_TIMEOUT_MS > 0 && millis() - _lastActivity > SLEEP_TIMEOUT_MS) deepSleep();
    static uint32_t lastIdleLog = 0;                // diagnostics: why is it (not) sleeping?
    if (millis() - lastIdleLog >= 30000) {
        lastIdleLog = millis();
#if CROW_PANEL                                      // GPIO36 is a PSRAM pin on the S3: never read it
        log_i("Sleep: idle %lu of %lu s, carrier %d (%s), backlight %d, wake: BOOT button",
              (unsigned long)((millis() - _lastActivity) / 1000), (unsigned long)(SLEEP_TIMEOUT_MS / 1000),
              _res.carrier, _res.adcOk ? "ADC" : "simulated, ignored", _backlightOn);
#else
        log_i("Sleep: idle %lu of %lu s, carrier %d (%s), backlight %d, wake GPIO %d = %d",
              (unsigned long)((millis() - _lastActivity) / 1000), (unsigned long)(SLEEP_TIMEOUT_MS / 1000),
              _res.carrier, _res.adcOk ? "ADC" : "simulated, ignored", _backlightOn,
              (int)SLEEP_WAKE_GPIO, digitalRead(SLEEP_WAKE_GPIO));
#endif
    }
#endif

    UiStatus st;
    st.wifi = _net.wifi;
    st.mqtt = _net.mqtt;
    st.adc  = _res.adcOk;
    st.ip   = IPAddress(_net.ip);
    if (_ui.screen() != SCR_MENU)                   // in MENU the band being calibrated stays shown
        _calBand = _res.band < BAND_COUNT ? _res.band : BAND_HF;
    st.band = _calBand;
    st.calF = _cal[_calBand][0];
    st.calR = _cal[_calBand][1];
    st.published = _net.published;
    st.samples   = _res.samples;
    st.rate      = _res.rate;
    st.tune      = _tune;
    if (_backlightOn) _ui.update(_res, st);
    setLeds();
}

// ---------------- deep sleep ----------------
// Called after SLEEP_TIMEOUT_MIN without touch and without RF, or from the SLEEP button.
// Display, touch controller, LEDs and WiFi are put in their lowest state, then the
// ESP32 enters deep sleep. A touch (XPT2046 PENIRQ low on SLEEP_WAKE_GPIO) wakes it;
// wake-up is a reset, so setup() runs again (boot screen and 2 s delay are skipped).
void UiTask::deepSleep() {
#if FEATURE_DEEP_SLEEP && CROW_PANEL
    // CrowPanel: no touch wake (the GT911 interrupt is not used); the BOOT button
    // (GPIO0, an RTC pin on the ESP32-S3) wakes it. Backlight off and held off.
    log_i("Deep sleep (no activity for %d min). Press BOOT to wake.", SLEEP_TIMEOUT_MIN);
    _tft.fillRect(40, 90, 240, 60, TFT_BLACK);
    _tft.drawRect(40, 90, 240, 60, TFT_YELLOW);
    _tft.setTextFont(4);
    _tft.setTextDatum(MC_DATUM);
    _tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    _tft.drawString("Sleeping...", 160, 110);
    _tft.setTextFont(2);
    _tft.drawString("press BOOT to wake", 160, 135);
    crowFlush();
    if (!_backlightOn) backlight(true);             // let it be seen for a moment
    vTaskDelay(pdMS_TO_TICKS(1500));
#if FEATURE_MQTT
    {
        CommsMsg m = { COMMS_SLEEP, 0 };            // COMMS disconnects MQTT and turns WiFi off
        xQueueSend(qComms, &m, pdMS_TO_TICKS(50));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
#endif
    digitalWrite(CROW_BL_PIN, LOW);
    gpio_hold_en((gpio_num_t)CROW_BL_PIN);
    gpio_deep_sleep_hold_en();
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    rtc_gpio_pullup_en((gpio_num_t)SLEEP_WAKE_BUTTON);
    rtc_gpio_pulldown_dis((gpio_num_t)SLEEP_WAKE_BUTTON);
    esp_sleep_enable_ext1_wakeup(1ULL << SLEEP_WAKE_BUTTON, ESP_EXT1_WAKEUP_ANY_LOW);
    log_i("Deep sleep now. Wake: BOOT button");
    Serial.flush();
    esp_deep_sleep_start();                         // never returns
#elif FEATURE_DEEP_SLEEP
    // Do not sleep while the wake pin is already active (finger on the screen):
    // ext0 would wake immediately. Try again on the next frame.
    // The wake pin (touch PENIRQ) must be HIGH, else ext0 wakes at once.
    // LOW + touch controller sees a finger  -> really touched: try again in 2 s.
    // LOW + no finger                       -> line stuck low (no pull-up): sleep anyway,
    //                                          wake only with the BOOT button (SLEEP_WAKE_BUTTON).
    bool touchWake = digitalRead(SLEEP_WAKE_GPIO) == HIGH;
    if (!touchWake) {
        int16_t x, y;
        if (_touch.getXY(x, y)) { _lastActivity = millis() - SLEEP_TIMEOUT_MS + 2000; return; }
        log_w("Wake GPIO %d is LOW without touch (no pull-up?): sleeping with BOOT button wake only",
              (int)SLEEP_WAKE_GPIO);
    }

    log_i("Deep sleep (no activity for %d min). Touch to wake.", SLEEP_TIMEOUT_MIN);
    if (_backlightOn) {                             // short notice if the screen is on
        _tft.fillRect(60, 95, 200, 50, TFT_BLACK);
        _tft.drawRect(60, 95, 200, 50, TFT_YELLOW);
        _tft.setTextFont(4);
        _tft.setTextDatum(MC_DATUM);
        _tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        _tft.drawString("Sleeping...", 160, 120);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

#if FEATURE_TUNER
    {   // SWR task saves the tuner setting in RTC RAM and releases the relays
        SwrCtrl c = { SWR_SLEEP, 0, 0, 0, 0, 0 };
        xQueueSend(qSwrCtrl, &c, pdMS_TO_TICKS(50));
        vTaskDelay(pdMS_TO_TICKS(150));
    }
#endif
#if FEATURE_MQTT
    CommsMsg m = { COMMS_SLEEP, 0 };                // COMMS disconnects MQTT and turns WiFi off
    xQueueSend(qComms, &m, pdMS_TO_TICKS(50));
    vTaskDelay(pdMS_TO_TICKS(500));
#endif

    // LEDs and backlight off, held through deep sleep (pins would float otherwise)
    digitalWrite(RED_LED_PIN, LED_OFF);
    digitalWrite(GREEN_LED_PIN, LED_OFF);
    digitalWrite(BLUE_LED_PIN, LED_OFF);
    digitalWrite(DISPLAY_BACKLIGHT, LOW);
    for (gpio_num_t p : HOLD_PINS) gpio_hold_en(p);
    gpio_deep_sleep_hold_en();

    // ILI9341: display off + sleep in (a few uA instead of several mA)
    _tft.writecommand(0x28);                        // DISPOFF
    _tft.writecommand(0x10);                        // SLPIN
    vTaskDelay(pdMS_TO_TICKS(10));

    // XPT2046: power-down mode with PENIRQ enabled (control byte PD1=PD0=0)
    _hspi.beginTransaction(SPISettings(SPI_TOUCH_FREQUENCY, MSBFIRST, SPI_MODE0));
    digitalWrite(ETOUCH_CS, LOW);
    _hspi.transfer(0x90);
    _hspi.transfer16(0);
    digitalWrite(ETOUCH_CS, HIGH);
    _hspi.endTransaction();

    // wake sources: touch PENIRQ low (ext0, only if the line is HIGH now) and/or
    // the BOOT button low (ext1). RTC peripherals stay powered for ext0 and pull-ups.
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    if (touchWake) {
        if (SLEEP_WAKE_GPIO < GPIO_NUM_34) {        // GPIO34-39 have no internal pull resistors
            rtc_gpio_pullup_en(SLEEP_WAKE_GPIO);
            rtc_gpio_pulldown_dis(SLEEP_WAKE_GPIO);
        }
        esp_sleep_enable_ext0_wakeup(SLEEP_WAKE_GPIO, 0);
    }
#if SLEEP_WAKE_BUTTON >= 0
    if (SLEEP_WAKE_BUTTON != (int)SLEEP_WAKE_GPIO || !touchWake) {
        rtc_gpio_pullup_en((gpio_num_t)SLEEP_WAKE_BUTTON);
        rtc_gpio_pulldown_dis((gpio_num_t)SLEEP_WAKE_BUTTON);
        esp_sleep_enable_ext1_wakeup(1ULL << SLEEP_WAKE_BUTTON, ESP_EXT1_WAKEUP_ALL_LOW);
    }
#endif
    log_i("Deep sleep now. Wake: %s%s", touchWake ? "touch " : "",
          SLEEP_WAKE_BUTTON >= 0 ? "BOOT button" : "");
    Serial.flush();
    esp_deep_sleep_start();                         // never returns
#endif
}

void UiTask::run() {
    bool fromSleep = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
    initHardware();
    loadSettings();
    sendCal();                                      // give SWR task the stored calibration
    sendComms(COMMS_SET_DET, _det);                 // and COMMS the selected detector
    if (fromSleep) _penDown = true;                 // the waking touch must not press a button
    else           bootScreen();

    _ui.setDetector(_det);
    _ui.begin();
    _ui.setScreen(_mainView);
    _lastActivity = millis();
    log_i("UI task running on core %d", xPortGetCoreID());

    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        pollTouch();
        pollEvents();
        if (millis() - _lastFrame >= UI_FRAME_MS) {
            _lastFrame = millis();
            frame();
#if CROW_PANEL
            crowFlush();                            // changed canvas rows -> panel
#endif
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(UI_TICK_MS));
    }
}

void uiTask(void* p) {
    static_cast<UiTask*>(p)->run();
}
