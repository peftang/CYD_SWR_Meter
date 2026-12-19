// net.cpp  -  COMMS task
#include "net.h"
#if FEATURE_MQTT
#if FEATURE_MONITOR
#include "monitor_parse.h"
Net* Net::_self = nullptr;
#endif

static const char* const CMD_TOPIC[CMD_COUNT] = { MQTT_TOPIC_TUNE, MQTT_TOPIC_BYPASS, MQTT_TOPIC_ON, MQTT_TOPIC_OFF };

void Net::begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(_HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.begin(_SSID, _PASS);
    _lastWifiTry = millis();
    snprintf(_clientId, sizeof(_clientId), "%s%ld", MQTT_CLIENT_PREFIX, random(200, 20000));
    _mqtt.setServer(_BROKERIP, _BROKERPORT);
    _mqtt.setBufferSize(MQTT_BUFFER_SIZE);
    _mqtt.setSocketTimeout(2);                  // keep a failed connect short
#if FEATURE_MONITOR
    _self = this;
    _mqtt.setCallback(onMessage);               // readings arrive on MQTT_TOPIC_SWR
#endif
    log_i("WiFi %s, MQTT %s:%d id %s (core %d)", _SSID, _BROKERIP, _BROKERPORT, _clientId, xPortGetCoreID());
}

// Non-blocking: one connect attempt per interval, never a delay() loop.
void Net::maintainConnection() {
    uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - _lastWifiTry > 15000) {
            _lastWifiTry = now;
            WiFi.disconnect();
            WiFi.begin(_SSID, _PASS);
            log_d("WiFi reconnect");
        }
        return;
    }
    if (!_mqtt.connected()) {
        if (now - _lastMqttTry > MQTT_RETRY_MS) {
            _lastMqttTry = now;
            const char* user = strlen(_BROKERUSER) ? _BROKERUSER : nullptr;
            const char* pass = strlen(_BROKERPASS) ? _BROKERPASS : nullptr;
            if (_mqtt.connect(_clientId,user,pass)) {
                log_i("MQTT connected as %s", _clientId);
#if FEATURE_MONITOR
                _mqtt.subscribe(MQTT_TOPIC_SWR);
                log_i("Monitor: subscribed to %s", MQTT_TOPIC_SWR);
#endif
            }
            else                          log_d("MQTT connect failed rc=%d", _mqtt.state());
        }
        return;
    }
    _mqtt.loop();
}

void Net::sendCommand(TunerCmd cmd) {
    UiEvent ev = { cmd, false };
    if (cmd < CMD_COUNT && _mqtt.connected())
        ev.ok = _mqtt.publish(CMD_TOPIC[cmd], "1");
    log_i("MQTT %s -> %s", cmd < CMD_COUNT ? CMD_TOPIC[cmd] : "?", ev.ok ? "OK" : "FAIL");
    xQueueSend(qUiEvent, &ev, 0);
}

// Waits up to COMMS_TICK_MS for a message: this is also the task's sleep.
void Net::handleMessages() {
    CommsMsg m;
    if (xQueueReceive(qComms, &m, pdMS_TO_TICKS(COMMS_TICK_MS)) != pdTRUE) return;
    do {
        switch (m.type) {
            case COMMS_TUNER_CMD: sendCommand((TunerCmd)m.value); break;
            case COMMS_SET_DET:   if (m.value < DET_COUNT) _det = (Detector)m.value; break;
            case COMMS_SLEEP:     shutdown(); break;  // does not return
        }
    } while (xQueueReceive(qComms, &m, 0) == pdTRUE);
}

// Same topic and base keys as ANT_tuner mqtt_send():
//   {"msgtype":1,"pwr":<W>,"swr":<swr>,"L":0,"C":0, ...meter fields...}
void Net::publishResults() {
    Results r;
    if (xQueuePeek(qResults, &r, 0) != pdTRUE) return;
    if (r.seq == _lastSeq) return;              // nothing new
    uint32_t now = millis();
    uint32_t interval = r.carrier ? MQTT_PUB_INTERVAL_MS : MQTT_HEARTBEAT_MS;
    bool carrierDropped = _wasCarrier && !r.carrier;
    if (!carrierDropped && now - _lastPub < interval) return;
    _wasCarrier = r.carrier;
    if (!_mqtt.connected()) return;
    _lastPub = now;
    _lastSeq = r.seq;

    const Reading& s = r.det[_det];
    int tL = 0, tC = 0, tAnt = 0;
#if FEATURE_TUNER
    TuneStatus ts;
    if (xQueuePeek(qTune, &ts, 0) == pdTRUE) { tL = ts.cur.L; tC = ts.cur.C; tAnt = ts.cur.ant; }
#endif
    char buf[MQTT_BUFFER_SIZE - 64];
    snprintf(buf, sizeof(buf),
        "{\"msgtype\":1,\"pwr\":%d,\"swr\":%.2f,\"L\":%d,\"C\":%d,\"cside\":\"%s\","
        "\"src\":\"SWR\",\"band\":\"%s\",\"det\":\"%s\",\"fpwr\":%.1f,\"rpwr\":%.1f,"
        "\"rms\":{\"fpwr\":%.1f,\"rpwr\":%.1f,\"swr\":%.2f},"
        "\"peak\":{\"fpwr\":%.1f,\"rpwr\":%.1f,\"swr\":%.2f},"
        "\"avg\":{\"fpwr\":%.1f,\"rpwr\":%.1f,\"swr\":%.2f},"
        "\"inst\":{\"fpwr\":%.1f,\"rpwr\":%.1f,\"swr\":%.2f},"
        "\"adc_fwd\":%u,\"adc_ref\":%u}",
        (int)lroundf(s.fwd), s.swr, tL, tC, tAnt ? "ANT" : "TX", BAND_KEY[r.band < BAND_COUNT ? r.band : 0], DET_NAME[_det], s.fwd, s.ref,
        r.det[DET_RMS].fwd,  r.det[DET_RMS].ref,  r.det[DET_RMS].swr,
        r.det[DET_PEAK].fwd, r.det[DET_PEAK].ref, r.det[DET_PEAK].swr,
        r.det[DET_AVG].fwd,  r.det[DET_AVG].ref,  r.det[DET_AVG].swr,
        r.det[DET_INST].fwd, r.det[DET_INST].ref, r.det[DET_INST].swr,
        r.adcFwd, r.adcRef);
    if (_mqtt.publish(MQTT_TOPIC_SWR, buf)) _pubCount++;
}

void Net::updateStatus() {
    NetStatus s;
    s.wifi = WiFi.status() == WL_CONNECTED;
    s.mqtt = _mqtt.connected();
    s.ip   = s.wifi ? (uint32_t)WiFi.localIP() : 0;
#if FEATURE_MONITOR
    s.published = _rxCount;                     // monitor: messages received
#else
    s.published = _pubCount;
#endif
    if (memcmp(&s, &_status, sizeof(s)) != 0) {
        _status = s;
        xQueueOverwrite(qNetStatus, &s);
    }
}

// Clean disconnect before the UI task puts the chip into deep sleep.
void Net::shutdown() {
    log_i("COMMS: shutting down WiFi for deep sleep");
    if (_mqtt.connected()) _mqtt.disconnect();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    vTaskSuspend(nullptr);                      // UI task starts deep sleep shortly after
}

#if FEATURE_MONITOR
// ---------------- monitor: readings from another meter ----------------
void Net::onMessage(char* topic, uint8_t* payload, unsigned int len) {
    if (_self && strcmp(topic, MQTT_TOPIC_SWR) == 0) _self->handleData(payload, len);
}

void Net::handleData(const uint8_t* payload, unsigned int len) {
    Results r = {};
    if (!monitorParse(payload, len, r)) { log_d("Monitor: message ignored (%u bytes)", len); return; }
    uint32_t now = millis();
    _rxCount++;
    if (now - _rateT0 >= 5000) {                // messages per second, over 5 s
        _rxRate = (_rxCount - _rateN0) * 1000.0f / (now - _rateT0);
        _rateT0 = now; _rateN0 = _rxCount;
    }
    r.seq     = ++_rxSeq;
    r.samples = _rxCount;
    r.rate    = _rxRate;
    r.adcOk   = true;                           // = valid data from the source
    _lastRx   = now;
    if (!_fresh) log_i("Monitor: receiving data");
    _fresh    = true;
    xQueueOverwrite(qResults, &r);
}

// No message for MONITOR_TIMEOUT_MS: show "no data" instead of the last values
void Net::checkStale() {
    if (!_fresh || millis() - _lastRx < MONITOR_TIMEOUT_MS) return;
    _fresh = false;
    Results r = {};
    r.seq = ++_rxSeq;
    r.samples = _rxCount;
    r.adcOk = false;
    xQueueOverwrite(qResults, &r);
    log_w("Monitor: no data for %d s", MONITOR_TIMEOUT_MS / 1000);
}
#endif

void Net::run() {
    begin();
    for (;;) {
        handleMessages();                       // blocks max COMMS_TICK_MS
        maintainConnection();
#if FEATURE_MONITOR
        checkStale();                           // monitor: receive only, never publish
#else
        publishResults();
#endif
        updateStatus();
    }
}

void commsTask(void* p) {
    static_cast<Net*>(p)->run();
}

#endif // FEATURE_MQTT
