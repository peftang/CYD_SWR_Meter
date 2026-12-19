// net.h  -  COMMS task: WiFi + MQTT
//   Owner of WiFi. Runs on COMMS_CORE next to the ESP32 network stack.
//   Reads Results from qResults, commands from qComms,
//   reports status on qNetStatus and command results on qUiEvent.

#pragma once
#include "config.h"
#if FEATURE_MQTT                                // whole COMMS task is left out without MQTT

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"
#include "swr_calc.h"
#include "ipc.h"

class Net {
  public:
    void run();                                 // task body, never returns

  private:
    WiFiClient   _wifi;
    PubSubClient _mqtt{_wifi};
    char         _clientId[32];
    Detector     _det = DET_RMS;                // detector used for the base "pwr"/"swr" keys
    uint32_t     _lastMqttTry = 0;
    uint32_t     _lastWifiTry = 0;
    uint32_t     _lastPub = 0;
    uint32_t     _lastSeq = 0;
    uint32_t     _pubCount = 0;
    bool         _wasCarrier = false;
    NetStatus    _status = {false, false, 0, 0};
#if FEATURE_MONITOR
    // monitor build: receive Results from another meter instead of publishing
    static Net*  _self;                         // for the static PubSubClient callback
    uint32_t     _rxSeq = 0;
    uint32_t     _rxCount = 0;
    uint32_t     _lastRx = 0;
    uint32_t     _rateT0 = 0, _rateN0 = 0;
    float        _rxRate = 0;
    bool         _fresh = false;
    static void  onMessage(char* topic, uint8_t* payload, unsigned int len);
    void         handleData(const uint8_t* payload, unsigned int len);
    void         checkStale();
#endif

    void begin();
    void maintainConnection();
    void handleMessages();
    void sendCommand(TunerCmd cmd);
    void publishResults();
    void updateStatus();
    void shutdown();                            // before deep sleep: MQTT + WiFi off, task suspends
};

void commsTask(void* net);                      // FreeRTOS entry, param = Net*

#endif // FEATURE_MQTT

