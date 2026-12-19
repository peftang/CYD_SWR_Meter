// ipc.h  -  messages and queues between the three tasks
//
//   queue        from    -> to          content                       type
//   qResults     SWR     -> UI, COMMS   latest Results                mailbox (overwrite / peek)
//   qTune        SWR     -> UI, COMMS   tuner status (TuneStatus)     mailbox (overwrite / peek)
//   qSwrCtrl     UI      -> SWR         calibration, peak reset,      FIFO 8
//                                       tuner + memory commands
//   qComms       UI      -> COMMS       tuner command, detector       FIFO 8
//   qNetStatus   COMMS   -> UI          WiFi / MQTT status            mailbox (overwrite / peek)
//   qUiEvent     COMMS   -> UI          command sent OK / failed      FIFO 4
//
//   SWR (core 1, prio 5)   UI (core 1, prio 2)   COMMS (core 0, prio 3)
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "swr_calc.h"
#include "tune_types.h"

// ---- SWR -> UI, COMMS : latest measurement (length-1 mailbox, readers use xQueuePeek)
//      Results is defined in swr_calc.h (seq, rate and adcOk included)

// ---- UI -> SWR
enum SwrCtrlType : uint8_t {
    SWR_SET_CAL, SWR_RESET_PEAK,
    SWR_TUNE_START, SWR_TUNE_ABORT,
    SWR_TUNE_MANUAL,                // a = dL, b = dC, c = 1: toggle C-bank side
    SWR_TUNE_BYPASS,
    SWR_MEM_SEL,                    // a = +-1
    SWR_MEM_STORE, SWR_MEM_RECALL, SWR_MEM_CLEAR, SWR_MEM_CLEAR_ALL,
    SWR_SLEEP                       // before deep sleep: save tuner state, release relays
};
struct SwrCtrl {
    SwrCtrlType type;
    float calF, calR;                   // SWR_SET_CAL: a = band (BAND_HF / BAND_VHF)
    int8_t a, b, c;
};

// ---- UI -> COMMS
enum TunerCmd : uint8_t { CMD_TUNE = 0, CMD_BYPASS, CMD_ON, CMD_OFF, CMD_COUNT };
enum CommsMsgType : uint8_t { COMMS_TUNER_CMD, COMMS_SET_DET, COMMS_SLEEP };   // COMMS_SLEEP: shut WiFi down before deep sleep
struct CommsMsg {
    CommsMsgType type;
    uint8_t      value;             // TunerCmd or Detector
};

// ---- COMMS -> UI : connection status (mailbox)
struct NetStatus {
    bool     wifi;
    bool     mqtt;
    uint32_t ip;                    // IPv4 as uint32 (IPAddress(uint32_t))
    uint32_t published;
};

// ---- COMMS -> UI : result of a tuner command (shown as a header flash)
struct UiEvent {
    TunerCmd cmd;
    bool     ok;
};

extern QueueHandle_t qResults;      // Results,   length 1
extern QueueHandle_t qSwrCtrl;      // SwrCtrl,   length 8
extern QueueHandle_t qTune;         // TuneStatus, length 1
extern QueueHandle_t qComms;        // CommsMsg,  length 8
extern QueueHandle_t qNetStatus;    // NetStatus, length 1
extern QueueHandle_t qUiEvent;      // UiEvent,   length 4

bool ipcCreate();                   // called once from setup() before tasks start

