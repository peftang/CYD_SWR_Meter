# SWR meter – ESP32 CYD

A touch-screen SWR / power meter :
the ESP32-2432S028 "CYD" board with an ADS1115 ADC at address 0x48 on I2C (SDA 22, SCL 27),
reading reflected on A0 and forward on A1 (HF bridge), and optionally reflected on A2 and forward on A3 (VHF/UHF bridge).

## What it shows
| Value | Meaning |
|---|---|
| **FPWR / RPWR** | Forward and reflected power, using the tuner formula `P = V² · 10.5` |
| **SWR** | `(1+Γ)/(1−Γ)`, where `Γ = √(Pref/Pfwd)`. Shown as `---` when there is no carrier (below 0.5 W) |
| **RMS** | Power calculated from the RMS detector voltage over a 128-sample window (about 0.35 s) |
| **PEAK** | Power calculated from the highest sample in the window (PEP), held for 1 s |
| **AVG** | Power calculated from the mean detector voltage over the window |

## HF and VHF/UHF bridges (FEATURE_VHF)
The ADS1115 reads two bridges: **HF** on A0 (reflected) / A1 (forward) and **VHF/UHF** on A2 (reflected) / A3 (forward). The upper-left corner of the screen shows which one is in use: **HF** (white) or **VHF/UHF** (cyan).
* The active bridge is sampled at full rate. About every 40 ms the forward input of the other bridge is read once (about 3 % of the sample rate).
* **HF has priority.** On VHF/UHF, any HF signal (≥ 0.5 W) switches to HF at once. The meter switches to VHF/UHF only when the HF window (about 0.3 s) has no signal and VHF/UHF shows a signal on 3 checks in a row (`BAND_VHF_CONFIRM`), so noise cannot flip the band.
* With no signal anywhere, the last band stays shown.
* Each bridge has its own calibration. MENU calibrates the band shown when MENU is opened. NVS keys: `calF`/`calR` (HF, as before) and `calF2`/`calR2` (VHF/UHF). `PWR_K_VHF` is the power constant of the VHF/UHF bridge.
* The tuner is for HF only. TUNE is refused while VHF/UHF is active, and the band does not change during a tune.
* MQTT messages carry `"band":"HF"` or `"band":"VHF"`. The monitors and the web page show it; messages without a band count as HF.
* No VHF/UHF bridge fitted? Tie A2/A3 to GND, or build with `-D FEATURE_VHF=0`. Open ADS1115 inputs can drift.

## Screens and touch controls
* **METER**: shows FWD, REF and SWR as large numbers with bars. The bars range automatically and have a white peak-hold marker.
* **TABLE**: a 3×3 grid of FPWR, RPWR and SWR against RMS, PEAK and AVG. It also shows the latest sample and the raw ADC counts.
* **CROSS**: a cross-needle meter. The FWD needle (bottom left) and the REF needle (bottom right) cross on dotted SWR curves (1.2, 1.5, 2, 3, 5). The REF scale is 1/5 of the FWD scale. Drawn in a 57 kB buffer that only exists while the screen is shown.
* Bottom bar: `DET` (or tap the orange badge) switches between RMS, PEAK and AVG. `VIEW` cycles METER → TABLE → CROSS (→ TUNE with the tuner). `TUNE` and `BYP` send MQTT commands. `MENU` opens setup.
* **MENU**: FWD and REF calibration (±0.01 per step) of the band shown in the upper-left corner, `TUNER ON`, `TUNER OFF`, `PEAK RST`, and status for WiFi, MQTT and the ADC. `SAVE` stores the settings in NVS. `BACK` discards unsaved calibration changes.
* The backlight turns off after 5 minutes with no RF and no touch. With `FEATURE_DEEP_SLEEP`, the meter goes into deep sleep after `SLEEP_TIMEOUT_MIN` minutes (see *Battery operation*). RF or a touch turns it back on. The first touch only wakes the screen. Simulated RF (no ADS1115) does not count as activity.
* LEDs: green means transmitting with SWR below 2.5. Red means SWR is 2.5 or higher. Blue means the meter has no connection to the MQTT broker.
* If the ADS1115 is not found, the meter runs on simulated SSB-like data so you can test the UI.

## MQTT
Broker `192.168.12.19:1883` (see `install/secret.h`).

**Commands** sent by the buttons, on the topics the tuner subscribes to (payload `1`):
`ANT1000/tune`, `ANT1000/bypass`, `ANT1000/on`, `ANT1000/off`.

**Measurements** are published on `AT1000/swr`, using the same base keys as the tuner's `mqtt_send()`. Extra fields follow:
```json
{"msgtype":1,"pwr":95,"swr":1.35,"L":0,"C":0,"src":"SWR","det":"RMS","fpwr":94.5,"rpwr":1.9,
 "rms":{"fpwr":..,"rpwr":..,"swr":..},"peak":{...},"avg":{...},"adc_fwd":16000,"adc_ref":1500}
```
The meter publishes every 0.5 s while transmitting, once when the carrier drops, and every 30 s as a heartbeat. The interval can be changed with `-D MQTT_PUB_INTERVAL_MS=…` in `platformio.ini`.

### Monitor mode (`[env:monitor]`)
A second CYD with no bridge and no ADS1115 can show the readings of the meter that has the bridge:
* It subscribes to `AT1000/swr` on the same broker and shows the readings on METER, TABLE, CROSS and MENU. All four detectors come from the source, so DET works locally. ANT_tuner's shorter messages (`pwr` and `swr` only) are accepted too.
* It publishes nothing, so it can't loop back on its own data. TUNE/BYP and TUNER ON/OFF still send MQTT commands to ANT_tuner.
* The upper-left corner shows the source's band (**HF** or **VHF/UHF**). MENU shows `SOURCE OK x msg/s` and the number of messages received. Calibration and peak reset are done on the source meter.
* After 35 s without a message (`MONITOR_TIMEOUT_MS`), the readings are cleared and marked as no data.
* The display updates as often as the source publishes (2 Hz while transmitting). For smoother needles, add `-D MQTT_PUB_INTERVAL_MS=200` to the source's build.
* The parser is in `src/monitor_parse.h` and uses ArduinoJson, which is only added in the `monitor` environment.

### CrowPanel 5" monitor (`[env:crow_monitor]`)
The monitor also runs on the **Elecrow CrowPanel ESP32 5.0" HMI** (DIS07050H: ESP32-S3-WROOM-1-N4R8, 800×480 RGB panel, GT911 touch). It uses the same source, with `CROW_PANEL 1`:
* The 320×240 screens are drawn into a canvas in PSRAM and shown at **2× (640×480)**, centred with 80 px black margins. Only rows that changed are copied (`crowFlush()` in `src/crow_panel.cpp`).
* The **CROSS** meter is drawn at full panel resolution (640×356) with anti-aliased lines and FreeSans readouts. While CROSS is shown, the 2× copy skips that band.
* Panel pins, the 9 MHz clock and the 20-line bounce buffer come from ESP32_PwrMon_CrowPanel5, where they fixed picture jitter.
* GT911 touch (I2C SDA 19, SCL 20) is mapped back to the 320×240 layout. If touches land in the wrong place, enable `CROW_TOUCH_FLIP_X`, `FLIP_Y` or `SWAP_XY` in `platformio.ini`.
* Not on this board: ADC, tuner, deep sleep and the RGB LED. The CYD's LED, backlight and touch pins are panel or PSRAM pins on the ESP32-S3, so they are never used. The backlight is GPIO 2.
* The environment uses the pioarduino platform and leaves out `meter.cpp`, `tuner.cpp` and the CYD touch library.

### CrowPanel 5" meter (`[env:crow_standard]`, `[env:crow_battery]`)
The CrowPanel can also be the meter: connect the ADS1115 to the panel's **I2C connector (GPIO19 = SDA, GPIO20 = SCL, 3.3 V, GND)**. HF goes on A0/A1 and VHF/UHF on A2/A3, as on the CYD; the display, MQTT publishing and MENU calibration are the same.
* The ADS1115 (0x48) shares the bus with the GT911 touch (0x5D or 0x14). The SWR task and the UI task both use it, so every I2C transfer is done under a shared lock (`src/i2c_lock.h`). The bus is not held while the ADS1115 converts.
* No tuner on the CrowPanel (`FEATURE_TUNER` is forced to 0); TUNE/BYP send MQTT commands to ANT_tuner.
* `crow_battery`: deep sleep after `SLEEP_TIMEOUT_MIN` (10) minutes without touch and RF. Before sleeping, the screen shows "Sleeping… press BOOT to wake" for 1.5 s, WiFi is turned off and the backlight (GPIO 2) is held off. **Only the BOOT button wakes it** (GPIO0, an RTC pin on the ESP32-S3): the GT911 interrupt is not used, and GPIO36 (the CYD wake pin) is a PSRAM pin on the S3. The RGB panel and other parts of the board stay powered, so measure the sleep current before relying on a battery.

## Build
Open the folder in PlatformIO and upload. The TFT_eSPI pin setup is in `platformio.ini`, so you don't need to edit `User_Setup.h`.
If the colours look inverted, remove `-D TFT_INVERSION_ON=1`.
`TFT_eTouch` is a local library in `lib/`, copied from ANT_tuner, and uses the same touch calibration.

## Tuner (FEATURE_TUNER)
The CYD drives an L-network directly through an **MCP23017** at 0x20 on the same I2C bus as the ADS1115 (SDA 22, SCL 27).
The relay mapping and component values come from ANT_tuner:

| MCP23017 pins | Function | Energized relay |
|---|---|---|
| 0–6 (GPA0–6) | L bit 0–6: 0.1, 0.2, 0.4, 0.8, 1.6, 3.2, 6.4 µH | shorts the coil |
| 7–13 (GPA7, GPB0–5) | C bit 0–6: 10, 22, 40, 82, 160, 320, 640 pF | switches the capacitor in |
| 14 (GPB6) | C bank side, TX or antenna | antenna side |

ANT_tuner uses `LOHI_PIN 16` for the C bank side, but an MCP23017 only has pins 0–15. Set `TUNE_CSIDE_PIN` to the pin your board actually uses.
All mappings, polarities, values and limits are in `config.h` (`TUNE_*`).

**TUNE screen** (`VIEW` cycles METER → TABLE → TUNE):
* Top: live SWR and the tune state (`MEM SCAN 12/37`, `GRID 40/98`, `SEARCH 57/302`, `DONE 1.12 3.4 s`, `FAILED`, `NO RF`, `HIGH PWR`, `ABORTED`). Below: forward power, the SWR at start, and how many memories are used.
* L and C rows: the value in µH/pF, the number (0–127), the relay bits, and the C bank side. `<<` `<` `>` `>>` change the value by ±8 or ±1.
* Memory row: `<` `>` select M00–M99 and show the stored L/C/side/SWR. `RECALL` sets the relays, `STORE` saves the current setting, and `CLEAR` empties the slot. `CLEAR ALL` needs a second tap within 3 s.
* Bottom: `TUNE` starts a tune (pressed again, it aborts). `BYP` sets L = 0 and C = 0. `SIDE` moves the C bank.
* `TUNE`/`BYP` on the meter screens also act on the local tuner. MQTT now publishes the real `L`, `C` and `cside`.

**Tune process** (send a steady carrier between `TUNE_MIN_W` 1 W and `TUNE_MAX_W` 30 W):
1. Measure the current setting. If the SWR is already ≤ `TUNE_GOOD_SWR` (1.3), the tune stops here.
2. **Memory scan:** try every stored memory, and stop at ≤ 1.3.
3. **GRID:** a logarithmic grid of L, C ∈ {0, 2, 5, 12, 28, 64, 127} on both C bank sides (7 × 7 × 2 = 98 steps, snake order).
4. **SEARCH:** a pattern search from the `TUNE_STARTS` (4) best grid points. Each search tries 8 neighbours (diagonals included) at ±50 %, ±25 %, … of the current value, down to ±1. A start next to one already used is skipped. The search stops when SWR ≤ `TUNE_STOP_SWR` (1.2), or after `TUNE_MAX_STEPS` (400) grid + search steps.
5. The best setting is applied and re-measured with 16 ADC pairs. SWR ≤ `TUNE_ACCEPT_SWR` (2.0) gives DONE, and the result is stored automatically in a free memory, or a memory with nearly the same values is updated. Otherwise the result is FAILED and the best setting is kept.

**Why not a linear 4 + 3 bit split?** The L and C needed span about 100:1 between 160 m and 10 m. A linear coarse grid (0.8 µH / ~80 pF steps; 0.8 µH ≈ 140 Ω at 28 MHz) jumps over the narrow match area on the high bands. Adding the 3 low bits can only move *up* from the coarse point, and the SWR valley runs diagonally (L and C depend on each other).
Simulation over 600 matchable loads on 160–10 m (`tools/tune_sim`), where OK means SWR ≤ 1.5 or within 0.1 of the best possible:

| Algorithm | OK all bands | OK 18–28 MHz | Steps | Time |
|---|---|---|---|---|
| Linear 4 + 3 bits | ≈ 56–60 % | ≈ 30 % | 576 | ≈ 10 s |
| 4 + 3 bits + ±1 climb (v1.2 first version) | ≈ 76–80 % | ≈ 64 % | ≈ 590 | ≈ 10 s |
| **Log grid + pattern search (now)** | **≈ 96 %** (94 % with noise) | **≈ 95 %** | **≈ 215, max 400** | **≈ 3.7 s, max 7 s** |

`tools/tune_sim/fw_check/fw_check.sh` builds the real `src/tuner.cpp` on the PC and runs it against the same model. Its results match the Python version.

Each step switches the relays, waits `RELAY_SETTLE_MS` (8 ms) and averages 4 ADC pairs.
**Protection:** relays never switch above `TUNE_MAX_W`, whether manual or automatic. A tune stops at once on HIGH PWR. If the carrier is gone for 300 ms, the tune stops and the old setting is restored.
Memories are kept in NVS (namespace `tunmem`) and survive power off. There is no frequency input, so the memories are scanned by SWR, not chosen by band.
**Deep sleep:** the setting is saved in RTC RAM and all relays are released, so no relay current flows. On wake-up the setting is restored before you transmit.
Because energized L relays *short* the coils, bypass (L = 0) energizes all 7 L relays. With ordinary relays, this costs battery current.
Without an ADS1115, the simulator has a match at L 45, C 83, antenna side, so you can test the whole tune screen without hardware.

## Battery operation and feature switches
The switches are in `src/config.h`. You can also set each one with `-D` in `platformio.ini`.

| Switch | Default | Meaning |
|---|---|---|
| `FEATURE_MQTT` | 1 | 0 builds a stand-alone meter with no WiFi, no MQTT and no COMMS task. The `TUNE`/`BYP` buttons become `PK RST`/`SLEEP`, and `TUNER ON/OFF` in the menu becomes `SLEEP NOW`. The blue LED stays off. |
| `FEATURE_DEEP_SLEEP` | 0 | 1 puts the ESP32 into deep sleep after `SLEEP_TIMEOUT_MIN` minutes with no touch and no RF. |
| `SLEEP_TIMEOUT_MIN` | 10 | X: the number of idle minutes before deep sleep. 0 turns sleep off. |
| `SLEEP_WAKE_GPIO` | `GPIO_NUM_36` | Touch wake pin, active low. GPIO36 is the XPT2046 touch IRQ, so a touch anywhere wakes the meter. GPIO34–39 have no internal pull-up. |
| `SLEEP_WAKE_BUTTON` | `0` | Second wake source: the BOOT button (GPIO0, pull-up on the board), always armed. −1 = none. |
| `CPU_FREQ_MHZ` | 240 | 80 or 160 saves current. |
| `FEATURE_VHF` | 1 | Second bridge for VHF/UHF on A2/A3, HF has priority (see *HF and VHF/UHF bridges*). |
| `FEATURE_MONITOR` | 0 | 1 = monitor only: no ADS1115 and no tuner; readings come from MQTT `AT1000/swr`. Needs `FEATURE_MQTT 1`. |
| `FEATURE_TUNER` | 1 | Local tuner with the MCP23017, the TUNE screen and 100 memories. 0 makes TUNE/BYP send MQTT to ANT_tuner, as before. |

`platformio.ini` has four environments:
* `cyd_battery` (the default): MQTT on, no tuner, and deep sleep after 3 idle minutes. Set `FEATURE_MQTT=0` for the lowest current.
* `standard`: mains operation with WiFi and MQTT. It never sleeps.
* `tuner`: meter and tuner on mains, with MQTT.
* `monitor`: a second CYD without bridge, showing the readings of another meter over MQTT (see *Monitor mode*).
* `crow_monitor`: the same monitor on an **Elecrow CrowPanel ESP32 5.0"** (see *CrowPanel 5" monitor*).
* `crow_standard`: the CrowPanel as the meter itself, with the ADS1115 on its I2C connector (see *CrowPanel 5" meter*).
* `crow_battery`: as `crow_standard`, plus deep sleep woken by the BOOT button.

The sleep sequence: the backlight turns off after 5 minutes, as before. After X minutes, the meter shows "Sleeping..." for 1 s if the screen is on. With MQTT on, it disconnects and turns WiFi off. It then puts the ILI9341 into sleep-in mode, puts the XPT2046 into power-down with PENIRQ enabled, and holds the LEDs and backlight off. Then it calls `esp_deep_sleep_start()`.
Before sleeping, the meter checks the touch wake line. If it reads HIGH, a touch or the BOOT button wakes the meter. If it reads LOW and the touch controller sees a finger, sleep waits 2 s. If it reads LOW without a touch, the line is stuck low (no working pull-up). The meter then sleeps anyway, wakes only with the BOOT button, and logs a warning. To make touch wake work in that case, fit a 10–100 kΩ resistor from GPIO36 to 3.3 V.
Wake-up is a reset, so `setup()` runs again, but the 2 s delay and the boot screen are skipped, and the waking touch does not press a button. The first log line says which source woke the meter. Calibration and settings are kept in NVS.

Measured on `cyd_battery`, through USB: about 212 mA awake, 148 mA with the backlight off, and **15 mA in deep sleep**. The rest is the board itself (USB-serial chip, regulator, display controller, ADS1115).

**Note:** RF cannot wake the meter from deep sleep, because the ADS1115 is not running. Touch the screen or press BOOT before you transmit.

**Serial log (115200 baud)** – why it is or is not sleeping:
| Log line | Meaning |
|---|---|
| `Sleep: idle 240 of 300 s, carrier 0 (ADC), backlight 0, wake GPIO 36 = 1` | Every 30 s: idle time, carrier (real or simulated), backlight, touch wake line level |
| `Wake GPIO 36 is LOW without touch (no pull-up?): …` | Touch line stuck low: only BOOT will wake the meter |
| `Deep sleep now. Wake: touch BOOT button` | Going to sleep, with the armed wake sources |
| `Woke from deep sleep: touch` / `BOOT button` | First line after waking |

If the idle time keeps returning to 0, something counts as activity: a touch, or a carrier. Open ADS1115 inputs can read noise that looks like a carrier.

## Architecture – three tasks on two cores
| Task | Core | Prio | Owns | Does |
|---|---|---|---|---|
| **SWR** (`meter.*`) | 1 | 5 | I2C / ADS1115 | Non-blocking conversions (sleeps 1 tick while the ADC converts), 128-pair window, RMS/PEAK/AVG + peak hold, publishes `Results` |
| **UI** (`ui_task.*`, `ui.*`) | 1 | 2 | SPI (TFT + touch), LEDs, backlight, NVS | 10 ms touch poll, 10 Hz redraw, settings, menu |
| **COMMS** (`net.*`) | 0 | 3 | WiFi, MQTT | Non-blocking reconnect, publishes `AT1000/swr`, sends tuner commands |
| `loop()` | 1 | 1 | – | Supervisor: logs ADC rate, stack head-room and heap every 30 s |

COMMS runs on core 0, beside the ESP32 WiFi/lwIP stack, so a slow broker connect can't freeze the display or the sampling.
SWR has the highest priority on core 1, so the sampling is never delayed by drawing. The UI uses the CPU while SWR waits for the ADS1115.

Tasks never share variables. They talk only through FreeRTOS queues (`ipc.h`):

| Queue | From → To | Content | Kind |
|---|---|---|---|
| `qResults` | SWR → UI, COMMS | latest `Results` | mailbox (overwrite / peek) |
| `qSwrCtrl` | UI → SWR | calibration, peak reset | FIFO 4 |
| `qComms` | UI → COMMS | tuner command, selected detector | FIFO 8 |
| `qNetStatus` | COMMS → UI | WiFi / MQTT status, IP, publish count | mailbox |
| `qUiEvent` | COMMS → UI | command sent OK / failed | FIFO 4 |

You can change the cores, priorities and stack sizes in `config.h`.

## Files
`config.h` holds all settings. `crow_panel.*` is the CrowPanel display and touch (only with `CROW_PANEL 1`). `ipc.h` defines the messages and queues. `swr_calc.h` holds the maths and has no Arduino dependencies.
`meter.*` is the SWR task, and `tuner.*` / `tune_types.h` hold the tuner (run by the SWR task). `net.*` is the COMMS task. `ui_task.*` is the UI task, and `ui.*` draws the screens.
