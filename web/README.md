# SWR monitor web page

`swr_monitor.html` shows the SWR meter in a web browser on a Mac, an iPhone or any other device. It has the same three views as the CYD: **METER**, **TABLE** and **CROSS** (cross-needle meter), plus **ALL**, which shows all three side by side on a wide screen. It subscribes to `AT1000/swr` over MQTT-over-WebSockets and understands the same messages as the monitor build: this SWR meter's messages (all four detectors) and ANT_tuner's (power and SWR).

The page is one self-contained file. The MQTT.js library (MIT license) is included, so it works on a home network without internet access.

## 1. Turn on WebSockets in the broker
A browser cannot use plain MQTT on port 1883; it needs MQTT over WebSockets. For Mosquitto, add this to `mosquitto.conf` and restart the broker:

```
listener 1883
listener 9001
protocol websockets
```

Keep whatever `allow_anonymous` / `password_file` settings you already use. On the Home Assistant Mosquitto add-on, WebSockets is already on port 1884.

## 2. Open the page
Choose one of these:

**a) Let Mosquitto serve the page (best for the iPhone).** Copy `swr_monitor.html` to a folder on the broker machine and add this line under `protocol websockets`:
```
http_dir /path/to/that/folder
```
Then open `http://<broker-ip>:9001/swr_monitor.html` (use your WebSocket port) on the Mac and on the iPhone. The page connects to the broker on the same address and port automatically.

**b) Serve it from the Mac.** In this folder, run `python3 -m http.server 8000`. Then open `http://<mac-ip>:8000/swr_monitor.html` on the iPhone, and enter `ws://<broker-ip>:9001` under Settings.

**c) On the Mac only:** double-click the file and enter the broker URL under Settings.

The page must be opened over **http**, not https. A browser blocks `ws://` from an https page, so it can't run from a hosted https site unless the broker offers `wss://`.

On the iPhone, *Share → Add to Home Screen* gives it its own full-screen icon.

## Band
The header shows which bridge the readings come from: **HF** (A0/A1) or **VHF/UHF** (A2/A3, cyan), taken from `"band"` in the meter's messages. Messages without a band (ANT_tuner, older meters) count as HF. When no data arrives, the last band stays shown.

After updating the page, copy it to the Pi again (`scp … swr_monitor.html pi@<rpi-ip>:/tmp/`, then move it to `/var/www/swr`).

## Settings
Settings: the broker WebSocket URL (e.g. `ws://192.168.1.10:9001`), the topic (default `AT1000/swr`), and an optional username and password. They are stored in that browser only.

URL shortcuts, useful as a bookmark:
* `swr_monitor.html?broker=ws://192.168.1.10:9001`
* `swr_monitor.html?demo=1` shows simulated data without a broker.

## Notes
* The display updates as often as the meter publishes: every 0.5 s while transmitting. The needles are animated smoothly between messages. For faster updates, add `-D MQTT_PUB_INTERVAL_MS=200` to the meter's build.
* After 35 s without a message, the readings are cleared and the page shows "no data".
* The page only receives data; it never publishes anything.
