// config.h  -  SWR meter CYD

#pragma once
#include "secret.h"

#define PROGVERSION "V:1.2 SWR meter + tuner CYD 08/12 2026"

// ============================ Feature switches =================================
// Each switch can be set here or overridden with -D in platformio.ini
// (see the [env:cyd_battery] environment).
//
// FEATURE_MQTT  1 = WiFi + MQTT (COMMS task, TUNE/BYP buttons, publishing)
//               0 = stand-alone meter: no WiFi, no MQTT, no COMMS task.
//                   WiFi is only used for MQTT, so it is switched off too;
//                   this is the largest single battery saving (~80-120 mA).
#ifndef FEATURE_MQTT
#define FEATURE_MQTT        1
#endif

// FEATURE_DEEP_SLEEP  1 = go to deep sleep after SLEEP_TIMEOUT_MIN minutes
//                         without touch and without RF; a touch wakes the meter
//                     0 = never sleep (mains operation, as before)
#ifndef FEATURE_DEEP_SLEEP
#define FEATURE_DEEP_SLEEP  0
#endif
#ifndef SLEEP_TIMEOUT_MIN
#define SLEEP_TIMEOUT_MIN   10                  // X: minutes of inactivity before deep sleep (0 = off)
#endif
#define SLEEP_TIMEOUT_MS    ((uint32_t)SLEEP_TIMEOUT_MIN * 60UL * 1000UL)
// Wake source (ext0, active low). GPIO36 = XPT2046 PENIRQ on the CYD (touch anywhere).
// Alternative: GPIO_NUM_0 = BOOT button, if your board variant has no touch IRQ on 36.
#ifndef SLEEP_WAKE_GPIO
#define SLEEP_WAKE_GPIO     GPIO_NUM_36 //GPIO_NUM_36
// Second wake source: BOOT button (GPIO0, pull-up on the CYD). Always armed, and the
// only wake source if the touch line reads LOW at sleep time without a touch. -1 = none.
#ifndef SLEEP_WAKE_BUTTON
#define SLEEP_WAKE_BUTTON   0
#endif
// NOTE: GPIO34-39 have NO internal pull-up. GPIO35 on the CYD (P3 connector) needs an
// external pull-up (e.g. 10k to 3.3 V) and a button to GND, otherwise it floats, deep
// sleep is postponed for ever (see the "Deep sleep postponed" log) or wakes at once.
#endif

// FEATURE_TUNER  1 = local L-network tuner: 7 L + 7 C relays + C-bank side relay
//                    on an MCP23017 (same I2C bus as the ADS1115), TUNE screen,
//                    100 memories, automatic tune. TUNE/BYP act on the local tuner.
//                0 = meter only; TUNE/BYP send MQTT commands to ANT_tuner (as before)
#ifndef FEATURE_TUNER
#define FEATURE_TUNER       1
#endif

// FEATURE_MONITOR  1 = pure monitor: no ADS1115 and no tuner. The readings come over
//                      MQTT (AT1000/swr) from another SWR meter that has the bridge.
//                      Needs FEATURE_MQTT 1. Nothing is published, so it cannot loop;
//                      TUNE/BYP/TUNER ON/OFF still send MQTT commands to ANT_tuner.
//                  0 = normal meter with its own bridge and ADS1115
#ifndef FEATURE_MONITOR
#define FEATURE_MONITOR     0
#endif
#if FEATURE_MONITOR
#if !FEATURE_MQTT
#error "FEATURE_MONITOR needs FEATURE_MQTT 1"
#endif
#undef  FEATURE_TUNER
#define FEATURE_TUNER       0                   // relays belong to the meter with the bridge
#endif
#define MONITOR_TIMEOUT_MS  35000

// CROW_PANEL  1 = Elecrow CrowPanel ESP32 5.0" HMI (ESP32-S3, 800x480 RGB panel, GT911
//                 touch). The 320x240 screens are drawn into a PSRAM canvas and shown at 2x
//                 (640x480) in the middle of the panel; CROSS is drawn at full resolution.
//                 As monitor (FEATURE_MONITOR 1) or as meter with the ADS1115 on the panel's
//                 I2C connector (GPIO19/20, shared with the touch). No tuner, no RGB LED.
//                 Deep sleep is possible; only the BOOT button can wake it (no touch wake).
//             0 = CYD (ESP32-2432S028)
#ifndef CROW_PANEL
#define CROW_PANEL          0
#endif
#if CROW_PANEL
#undef  FEATURE_TUNER
#define FEATURE_TUNER       0                   // no relay board on the CrowPanel
#define CROW_PANEL_W        800
#define CROW_PANEL_H        480
#define CROW_SCALE          2                   // 320x240 UI -> 640x480
#define CROW_X0             ((CROW_PANEL_W - 320 * CROW_SCALE) / 2)   // 80 px black margin left/right
#define CROW_Y0             ((CROW_PANEL_H - 240 * CROW_SCALE) / 2)   // 0
#define CROW_BL_PIN         2                   // backlight
#define CROW_GT911_SDA      19
#define CROW_GT911_SCL      20
#ifndef CROW_TOUCH_SWAP_XY                      // set to 1 if touch does not match the picture
#define CROW_TOUCH_SWAP_XY  0
#endif
#ifndef CROW_TOUCH_FLIP_X
#define CROW_TOUCH_FLIP_X   0
#endif
#ifndef CROW_TOUCH_FLIP_Y
#define CROW_TOUCH_FLIP_Y   0
#endif
#endif               // no message this long -> "no data" (source heartbeat is 30 s)

// CPU clock. 240 = as before. 80 or 160 saves current (mostly useful with
// FEATURE_MQTT 0). SPI / I2C speeds are not affected (APB stays at 80 MHz).
#ifndef CPU_FREQ_MHZ
#define CPU_FREQ_MHZ        240
#endif

// ============================ MQTT topics (same as ANT_tuner) ==================
// Measurement is published on the same topic/JSON layout the tuner uses:
//   {"msgtype":1,"pwr":..,"swr":..,"L":0,"C":0, ...extra fields...}
#define MQTT_TOPIC_SWR      "AT1000/swr"
// Commands the tuner subscribes to (mqtt_reconnect() in main_tuner.cpp)
#define MQTT_TOPIC_TUNE     "ANT1000/tune"
#define MQTT_TOPIC_BYPASS   "ANT1000/bypass"
#define MQTT_TOPIC_ON       "ANT1000/on"
#define MQTT_TOPIC_OFF      "ANT1000/off"
#define MQTT_CLIENT_PREFIX  "SWR1000_"          // + random number, must be unique on the broker
#define MQTT_BUFFER_SIZE    768                 // PubSubClient default (256) is too small for the full JSON
#ifndef MQTT_PUB_INTERVAL_MS
#define MQTT_PUB_INTERVAL_MS     500            // publish rate while transmitting (lower = smoother monitor)
#endif
#define MQTT_HEARTBEAT_MS      30000            // publish rate when idle
#define MQTT_RETRY_MS           5000            // non-blocking reconnect interval

// ============================ ADC / bridge (same as ANT_tuner) =================
#if CROW_PANEL
#define SDA_PIN         CROW_GT911_SDA          // CrowPanel I2C connector, shared with the GT911 touch
#define SCL_PIN         CROW_GT911_SCL
#else
#define SDA_PIN         22                      // I2C on CYD CN1 connector
#define SCL_PIN         27
#endif
#define ADS_ADDR        0x48                    // ADS1115
#define ADC_CH_REF      0                       // A0 = reflected   (as swr.cpp in tuner)
#define ADC_CH_FWD      1                       // A1 = forward
// Second bridge for VHF/UHF on A2/A3 (FEATURE_VHF). HF (A0/A1) has priority: the meter
// shows VHF/UHF only while HF has no signal. Each bridge has its own calibration.
#ifndef FEATURE_VHF
#define FEATURE_VHF     1
#endif
#define ADC_CH_REF2     2                       // A2 = VHF/UHF reflected
#define ADC_CH_FWD2     3                       // A3 = VHF/UHF forward
#define PWR_K_VHF       PWR_K                   // P = V^2 * k for the VHF/UHF bridge (change if it differs)
#define BAND_MIN_W      MIN_FWD_W               // forward power that counts as a signal on a bridge
#define BAND_VHF_CONFIRM 3                      // VHF/UHF seen on this many checks in a row (~40 ms apart) before switching
#define ADC_LSB_V       0.0001875f              // GAIN_TWOTHIRDS: 0.1875 mV / bit (tuner g1)
#define PWR_K           10.5f                   // P = V^2 * 10.5  (tuner formula)
#define MIN_FWD_W       0.5f                    // below this: no carrier, SWR not shown
#define SWR_MAX         99.9f

#define WINDOW_SAMPLES  128                     // samples per RMS/AVG/PEAK window (~0.35 s at 860 SPS)
#define PEAK_HOLD_MS    1000                    // display peak hold time
#define CAL_MIN         0.50f
#define CAL_MAX         3.00f
#define CAL_STEP        0.01f

// ============================ CROSS screen (cross-needle meter) ================
#define CROSS_REF_RATIO     5                   // REF full scale = FWD full scale / 5
#define CROSS_DAMP          0.5f                // needle smoothing per 100 ms frame (1 = none)

// ============================ Tuner (FEATURE_TUNER) ============================
// Relay mapping and component values taken from ANT_tuner (relay.cpp / config.h):
//   L bit i -> MCP23017 pin i (GPA0..6), energized relay SHORTS the coil
//   C bit i -> MCP23017 pin 7+i (GPA7, GPB0..5), energized relay switches the capacitor IN
//   C-bank side relay -> pin 14 (GPB6). ANT_tuner uses LOHI_PIN 16, which does not
//   exist on an MCP23017 (pins 0..15): check your board and change TUNE_CSIDE_PIN.
#define TUNE_MCP_ADDR       0x20
#define TUNE_L_PINS         { 0, 1, 2, 3, 4, 5, 6 }
#define TUNE_C_PINS         { 7, 8, 9, 10, 11, 12, 13 }
#define TUNE_CSIDE_PIN      14
#define TUNE_L_RELAY_SHORTS 1                   // 1: energized L relay = coil shorted (ANT_tuner)
#define TUNE_CSIDE_ANT_WHEN_ON 1                // 1: energized side relay = C bank on antenna side
#define TUNE_L_NH           { 100, 200, 400, 800, 1600, 3200, 6400 }   // 0.1 .. 6.4 uH
#define TUNE_C_PF           { 10, 22, 40, 82, 160, 320, 640 }          // pF

#define TUNE_MEM_COUNT      100                 // memories (NVS namespace "tunmem")
#define RELAY_SETTLE_MS     8                   // wait after switching before measuring
#define TUNE_AVG_PAIRS      4                   // ADC pairs averaged per tune measurement
#define TUNE_MIN_W          1.0f                // tune needs at least this forward power
#define TUNE_MAX_W          30.0f               // relays never switch above this (hot switching)
#define TUNE_NORF_MS        300                 // carrier missing this long -> tune stops (NO RF)
#define TUNE_GOOD_SWR       1.3f                // start SWR or memory result this good: no search
#define TUNE_ACCEPT_SWR     2.0f                // result <= this: DONE, else FAILED (best kept)
#define TUNE_GRID           { 0, 2, 5, 12, 28, 64, 127 }   // log grid for L and C: 7 x 7 x 2 sides = 98 steps
#define TUNE_MAX_CAND       (2 * 7 * 7)         // = 2 * (number of TUNE_GRID values)^2
#define TUNE_STARTS         4                   // pattern searches from the best grid points
#define TUNE_STOP_SWR       1.2f                // stop starting new searches when reached
#define TUNE_MAX_STEPS      400                 // step budget for grid + search (~7 s)
#define TUNE_FINAL_PAIRS    16                  // averaging when the result is re-measured
#define TUNE_AUTOSTORE      1                   // store a successful algorithm result in a free memory
#define TUNE_RELEASE_ON_SLEEP 1                 // release all relays in deep sleep, restore on wake-up

// ============================ Tasks / cores ====================================
//  Core 0 (PRO_CPU): COMMS  - WiFi + MQTT, runs next to the ESP32 WiFi/lwIP stack
//  Core 1 (APP_CPU): SWR    - ADS1115 sampling + detectors, highest app priority,
//                             sleeps during every ADC conversion so UI gets the CPU
//                    UI     - display, touch, LEDs, backlight, settings (NVS)
//  Each peripheral has exactly one owner: I2C=SWR, SPI/NVS/GPIO=UI, WiFi=COMMS.
//  Tasks talk only through FreeRTOS queues (see ipc.h), no shared variables.
#define SWR_CORE        1
#define SWR_PRIO        5
#define SWR_STACK       6144                    // tuner + NVS run in this task
#define UI_CORE         1
#define UI_PRIO         2
#define UI_STACK        6144
#define COMMS_CORE      0
#define COMMS_PRIO      3
#define COMMS_STACK     6144

#define I2C_CLOCK_HZ    400000                  // ADS1115 supports 400 kHz, shorter bus time
#define ADC_TIMEOUT_MS  5                       // max wait for one conversion
#define SWR_COMPUTE_EVERY (WINDOW_SAMPLES / 8)  // recompute detectors every 16 sample pairs (~40 ms)
#define UI_TICK_MS      10                      // touch poll period
#define UI_FRAME_MS     100                     // display refresh (10 Hz)
#define COMMS_TICK_MS   20                      // MQTT loop period
#define SUPERVISOR_MS   30000                   // stack / rate report in loop()

// ============================ Display / touch (CYD, same as ANT_tuner) =========
#ifndef SCREEN_ROTATION 
#define SCREEN_ROTATION 1
#endif
#if CROW_PANEL
#define DISPLAY_BACKLIGHT CROW_BL_PIN
#else
#define DISPLAY_BACKLIGHT 21
#endif
#define BACKLIGHT_TIMEOUT_MS (5UL*60UL*1000UL)  // backlight off after 5 min without RF or touch

#define RED_LED_PIN     4
#define GREEN_LED_PIN   16
#define BLUE_LED_PIN    17
#define LED_ON          LOW                     // CYD LEDs are active low
#define LED_OFF         HIGH

#define ETOUCH_MOSI     32
#define ETOUCH_MISO     39
#define ETOUCH_SCK      25
#define ETOUCH_CS       33
#define ETOUCH_IRQ      0xff                    // not used
// Calibration  (calibrate.ino in TFT_eTouch examples)
#define TOUCH_CAL       { 233, 3785, 3731, 120, 2 }


