// main.cpp  -  SWR meter for ESP32 CYD
//   Shows SWR, forward power (FPWR) and reflected power (RPWR) with RMS, PEAK and AVERAGE detectors.
//   Same ADS1115 bridge interface as ANT_tuner, same MQTT broker/topics.
//
//   Architecture (both ESP32 cores):
//     core 1  SWR   task  prio 5  ADS1115 sampling + detectors      (owns I2C)
//     core 1  UI    task  prio 2  display, touch, LEDs, settings    (owns SPI, GPIO, NVS)
//     core 0  COMMS task  prio 3  WiFi + MQTT                       (owns WiFi)
//     core 1  loop()      prio 1  supervisor: stack / rate report
//   The tasks only communicate through the queues in ipc.h.
extern const char* const COMPILED;                  // used by ui_task.cpp (extern = visible to other files)
const char* const COMPILED = __DATE__ " @ " __TIME__;

#include <Arduino.h>
#include <esp_sleep.h>
#include "config.h"
#include "ipc.h"
#include "i2c_lock.h"
#if !FEATURE_MONITOR
#include "meter.h"
#endif
#include "net.h"
#include "ui_task.h"

// ---------------- queues ----------------
QueueHandle_t qResults   = nullptr;
QueueHandle_t qSwrCtrl   = nullptr;
QueueHandle_t qComms     = nullptr;
QueueHandle_t qNetStatus = nullptr;
QueueHandle_t qUiEvent   = nullptr;
QueueHandle_t qTune      = nullptr;

SemaphoreHandle_t i2cMutex = nullptr;          // shared I2C bus (see i2c_lock.h)

bool ipcCreate() {
    i2cMutex   = xSemaphoreCreateRecursiveMutex();
    qResults   = xQueueCreate(1, sizeof(Results));
    qSwrCtrl   = xQueueCreate(8, sizeof(SwrCtrl));
    qComms     = xQueueCreate(8, sizeof(CommsMsg));
    qNetStatus = xQueueCreate(1, sizeof(NetStatus));
    qUiEvent   = xQueueCreate(4, sizeof(UiEvent));
    qTune      = xQueueCreate(1, sizeof(TuneStatus));
    if (!i2cMutex) return false;
    return qResults && qSwrCtrl && qComms && qNetStatus && qUiEvent && qTune;
}

// ---------------- tasks ----------------
#if !FEATURE_MONITOR
Meter        meter;
#endif
#if FEATURE_MQTT
Net          net;
#endif
UiTask       ui;
TaskHandle_t hSwr = nullptr, hUi = nullptr, hComms = nullptr;

void setup() {
    Serial.begin(115200);
#if CPU_FREQ_MHZ != 240
    setCpuFrequencyMhz(CPU_FREQ_MHZ);
#endif
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    bool fromSleep = cause != ESP_SLEEP_WAKEUP_UNDEFINED;
    if (fromSleep) log_i("Woke from deep sleep: %s", cause == ESP_SLEEP_WAKEUP_EXT0 ? "touch" :
                         cause == ESP_SLEEP_WAKEUP_EXT1 ? "BOOT button" : "other");
    log_i("%s  compiled %s  CPU %lu MHz  MQTT %d  sleep %d (%d min)%s", PROGVERSION, COMPILED,
          (unsigned long)getCpuFrequencyMhz(), FEATURE_MQTT, FEATURE_DEEP_SLEEP, SLEEP_TIMEOUT_MIN,
          fromSleep ? "  - woke from deep sleep" : "");
    if (!fromSleep) delay(2000);                // fast start after wake-up
    if (!ipcCreate()) {
        log_e("Queue allocation failed - restarting");
        delay(1000);
        ESP.restart();
    }
#if FEATURE_MONITOR
    log_i("FEATURE_MONITOR: no ADS1115, readings from MQTT %s", MQTT_TOPIC_SWR);
#else
    meter.begin();                              // I2C/ADS1115 (+ MCP23017 tuner) init, before the SWR task

    xTaskCreatePinnedToCore(swrTask,   "SWR",   SWR_STACK,   &meter, SWR_PRIO,   &hSwr,   SWR_CORE);
#endif
#if FEATURE_MQTT
    xTaskCreatePinnedToCore(commsTask, "COMMS", COMMS_STACK, &net,   COMMS_PRIO, &hComms, COMMS_CORE);
#else
    log_i("FEATURE_MQTT=0: WiFi and MQTT disabled, no COMMS task");
#endif
    xTaskCreatePinnedToCore(uiTask,    "UI",    UI_STACK,    &ui,    UI_PRIO,    &hUi,    UI_CORE);
    log_i("Tasks started: SWR core %d, UI core %d, COMMS core %d", SWR_CORE, UI_CORE, COMMS_CORE);
}

// Supervisor: low priority, reports stack head-room and ADC rate.
void loop() {
    Results r;
    if (xQueuePeek(qResults, &r, 0) == pdTRUE)
        log_i("ADC %.0f pairs/s, %lu samples, carrier %d", r.rate, (unsigned long)r.samples, r.carrier);
    log_i("Stack free (bytes): SWR %u  UI %u  COMMS %u  heap %u",
          hSwr ? uxTaskGetStackHighWaterMark(hSwr) : 0, uxTaskGetStackHighWaterMark(hUi),
          hComms ? uxTaskGetStackHighWaterMark(hComms) : 0, ESP.getFreeHeap());
    vTaskDelay(pdMS_TO_TICKS(SUPERVISOR_MS));
}
