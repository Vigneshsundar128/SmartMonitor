# Smart Monitor

**Smart Monitor** is an indigenous IoT product that monitors home energy use, together with weather, date and time. It runs custom firmware with Over-The-Air (OTA) updates, and it is growing into an **ecosystem**: a master device plus independent devices (weather station, more meters, relays) that sync over ESP-NOW.

- [Features](#features)
- [Hardware](#hardware)
- [First-time setup](#first-time-setup)
- [Building the firmware](#building-the-firmware)
- [Web dashboard and API](#web-dashboard-and-api)
- [Repository layout](#repository-layout)
- [Ecosystem architecture](#ecosystem-architecture)
- [Roadmap](#roadmap)

## Features

- Real-time energy monitoring: voltage, current, power, energy, frequency, power factor (PZEM-004T)
- Indoor temperature and humidity (DHT11)
- Weather from OpenWeatherMap
- Date and time from NTP servers (no RTC module needed)
- Setup from a phone: Wi-Fi hotspot with a captive portal, no passwords in the source code
- OTA firmware updates from the browser
- Web dashboard for desktop and mobile: live power, weather, weekly and monthly usage, bill estimate
- JSON API for Home Assistant, Node-RED or your own apps
- mDNS: open `http://smartmonitor.local` instead of looking up the IP address
- Task scheduler with per-task timing, so a slow job is visible in the API

## Hardware

| Part | Use | Connection |
|---|---|---|
| NodeMCU ESP8266 (ESP-12E) | Master controller | |
| PZEM-004T v3 | Voltage, current, power, energy | SoftwareSerial, D6 (RX) / D7 (TX) |
| LCD 20x4 with I2C backpack | Local display | I2C, address 0x27 |
| DHT11 | Indoor temperature and humidity | D3 |
| Push button "screen" | Next LCD page; hold 10 s = factory reset | D5 (GPIO14) to GND |
| Push button "backlight" | LCD backlight on/off | D4 (GPIO2) to GND |

3D-printable case files are in `3d Case stl/`.

## First-time setup

1. Power the device. With no Wi-Fi saved, the LCD shows **WiFi Setup** and the device opens a hotspot named **`SmartMonitor-XXXX`** (password **`smartsetup`**).
2. Join that hotspot from your phone. The setup page opens by itself; if it does not, browse to **http://192.168.4.1**.
3. Pick your Wi-Fi network from the scan list and type its password. Optionally fill in:
   - **Weather**: city with country code (`Chennai,IN`) and a free [OpenWeatherMap](https://openweathermap.org/api) API key
   - **UTC offset** in hours (India: 5.5) and **price per kWh**
   - **Admin password**: protects the setup page and firmware updates (user name `admin`)
4. Tap **Save and restart**. The device joins your Wi-Fi. Reconnect your phone to your Wi-Fi and open **http://smartmonitor.local**.

Later changes: dashboard → Device → **Settings**, or `http://smartmonitor.local/setup`.

**If the Wi-Fi changes or stops working**: when the device cannot reach the saved network for 3 minutes, it opens the setup hotspot again (while still trying the saved network), so you can fix the settings without a cable.

**Factory reset**: hold the screen button for 10 seconds, or use the button at the bottom of the setup page. This erases Wi-Fi, weather and admin settings; the energy history is kept.

Settings are stored on the device's flash (LittleFS, `/settings.json`), never in the source code or in git.

## Building the firmware

1. Install the **ESP8266 board package 3.1.x** in the Arduino IDE (or arduino-cli) and these libraries (the `Library/` folder has zips of the less common ones):
   - ESPAsyncTCP and ESPAsyncWebServer (ESP32Async 3.x)
   - ElegantOTA (set `ELEGANTOTA_USE_ASYNC_WEBSERVER 1` in `ElegantOTA.h`)
   - ArduinoJson **7.x** (version 5 does not work)
   - PZEM-004T-v30, DHT sensor library (+ Adafruit Unified Sensor), LiquidCrystal_I2C, Time
2. Open `PowerMonitor/PowerMonitor.ino`, board **NodeMCU 1.0 (ESP-12E Module)**, flash size **4MB (FS:2MB OTA:~1019KB)**.
3. First upload over USB. After that, upload new firmware at `http://smartmonitor.local/update`
   (Sketch → Export Compiled Binary, then upload the `.bin`). The device restarts into the new firmware by itself.

Command line build:

```
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 --export-binaries PowerMonitor
```

Device defaults that are not user settings (host name, hotspot password, intervals, currency) are in `PowerMonitor/config.h`.

## Web dashboard and API

The dashboard shows a hero card with an illustrated house scene that follows the time of day and the weather, live power with a load gauge and trend chart, today / this month / projected bill, the last 7 days, monthly usage, and device details. It works offline (no CDN) and is stored gzip-compressed in flash (~14 KB).

To edit it: change `web/index.html` (open it in a browser to preview with demo data, or add `?demo` to the device URL), run `python3 tools/embed_web.py` to regenerate `PowerMonitor/webpage.h`, then rebuild.

| Endpoint | Description |
|---|---|
| `GET /api/status` | Device, time, live meter values, indoor sensor, weather, today's usage, tariff, task timings |
| `GET /api/history` | Daily kWh for the current and previous month (`key` = `yyyymm`, `days[0]` = day 1) |
| `GET /data` | Legacy endpoint (string values), kept for older integrations |
| `GET /setup` | Setup page |
| `GET /api/settings` | Current settings (passwords and keys are never returned, only whether they are set) |
| `POST /api/settings` | Save settings (form fields `ssid`, `pass`, `city`, `wkey`, `utcMin`, `tariff`, `admin`); the device restarts |
| `GET /api/wifi/scan` | Nearby Wi-Fi networks (`?start=1` starts a new scan) |
| `POST /api/factory-reset` | Erase settings and restart into setup mode |
| `/update` | ElegantOTA firmware update |

With an admin password set, the setup page, the settings, scan and reset endpoints, and `/update` need HTTP login (user `admin`). CORS is enabled by default (`Config::Web::kAllowCors`) so other apps can read the API.

## Repository layout

```
PowerMonitor/        master firmware (NodeMCU ESP8266)
  PowerMonitor.ino     setup() and the scheduled tasks
  scheduler.*          cooperative task scheduler
  settings.*           user settings on flash
  wifi_manager.*       station mode, setup hotspot, captive portal
  setup_page.h         setup page HTML
  timekeeper.*         NTP clock
  pzem_driver.*        energy meter
  daily_tracker.*      daily kWh history (EEPROM)
  weather.*            OpenWeatherMap client
  webserver.*          dashboard, API, OTA
  webpage.h            generated from web/index.html
lib/EcoProtocol/     ESP-NOW message format shared by all ecosystem devices (+ self test)
web/index.html       dashboard source
tools/embed_web.py   compresses the dashboard into webpage.h
Library/             zips of the less common Arduino libraries
3d Case stl/         enclosure
```

---

## Ecosystem architecture

Status: in progress. Hardware decision (2026-12-21): the master is a **NodeMCU ESP8266** and there is **no RTC module**: time comes from NTP only. An upgrade path to ESP32 is kept (see [Upgrade path to ESP32](#upgrade-path-to-esp32)).

### Goal

A family of independent devices (power monitor, weather station, future devices) that sync to one **master node** over **ESP-NOW**. The master serves one responsive dashboard (desktop and mobile) with live data and daily, weekly, monthly and yearly history. Every device can be updated over Wi-Fi (OTA). Time comes from NTP; the master shares it with every node.

### System overview

```
                 Internet (NTP, weather API)
                          |
                     Home Wi-Fi router
                          |  Wi-Fi (station)
   Phone / PC  <--HTTP/WebSocket-->  MASTER NODE (NodeMCU ESP8266)
                                      - Wi-Fi manager, web dashboard, API
                                      - storage + aggregation (LittleFS)
                                      - NTP clock -> time broadcast
                                      - ESP-NOW coordinator, OTA server
                                      - power metering (PZEM) on board
                          |  ESP-NOW (same Wi-Fi channel)
          +---------------+-----------------+------------------+
     Weather station   Power monitor #2    Relay / plug     Future nodes
```

| Role | Chip | Jobs |
|---|---|---|
| Master | NodeMCU ESP8266 (now), ESP32 later | Router link, dashboard, storage, time, ESP-NOW hub, OTA for all nodes. Also meters its own circuit with the PZEM. |
| Slave node | NodeMCU ESP8266 or ESP32-C3 | Measure, send telemetry, accept commands, take OTA when told. No dashboard. |

**ESP8266 limits to design around:** about 80 KB RAM (about 40 KB free at run time), instruction RAM almost full (97%), one usable hardware UART (PZEM stays on SoftwareSerial), no hardware rollback for OTA. So: small fixed buffers, no heap-heavy libraries, history in compact binary files, dashboard assets in flash.

### Master firmware: tasks

The Arduino ESP8266 core is single threaded (no FreeRTOS tasks). The firmware uses a small **cooperative scheduler** (`scheduler.h`): each job is a task with a name, a period and a time budget. Tasks must return quickly; the scheduler measures each task's run time, counts budget overruns and reports them in `/api/status`.

**Rule: callbacks never block.** Web and ESP-NOW callbacks only queue work or read cached values. Slow work (sensor reads, flash writes, HTTP) runs in tasks. (Breaking this rule crashed v3.0: the API read the DHT11, whose `delay()` resets the ESP8266 inside a web callback.)

| Task | Period | Job | Status |
|---|---|---|---|
| `network` | 100 ms | Wi-Fi manager, captive DNS, settings save / restart, OTA reboot | done |
| `buttons` | 20 ms | Screen and backlight buttons, factory-reset hold | done |
| `display` | 500 ms | LCD pages, setup screen | done |
| `meter` | 1 s | Read PZEM, daily energy tracking | done |
| `dht` | 2.5 s | Indoor temperature and humidity cache | done |
| `time` | 1 s | NTP clock state (SNTP runs in the background) | done |
| `weather` | 10 min | Fetch weather API (later: fuse with the local station) | done (blocking HTTPS, see below) |
| `espnow` | queue driven | Decode frames, pairing, acks/retries, node table | planned |
| `storage` | 1 min / 1 h | Aggregate energy, write history files | planned |

Known limit: the HTTPS weather request blocks for 2 to 5 seconds every 10 minutes (BearSSL on the ESP8266). The scheduler budget allows it and the watchdog is fed around it.

#### Upgrade path to ESP32

Each scheduler task becomes a FreeRTOS task (network and ESP-NOW on core 0, meter/storage/UI on core 1), shared values go into a mutex-guarded snapshot, status flags into an event group. Module APIs stay the same.

### ESP-NOW network

- **Shared protocol library** `lib/EcoProtocol`: one header used by every firmware. Frame = 8-byte header (magic, version, type, device type, flags, length, sequence) + payload + CRC-16, at most 250 bytes. Fields are packed byte by byte, so frames are identical on ESP8266, ESP32 and ESP32-C3.
- Messages: `PairRequest/Accept/Reject`, `Heartbeat`, `Telemetry`, `Command`, `Ack`, `TimeSync`, `TimeRequest`, `OtaNotify`, `OtaStatus`.
- **Generic telemetry** as (metric id, value) pairs: the master can store and chart a new device type without a master firmware update.
- **Compatibility**: decoders ignore extra trailing bytes, so newer devices can add fields; the version byte only changes for breaking changes.
- **Channel**: ESP-NOW must use the router's Wi-Fi channel. A new node scans channels 1-13 sending `PairRequest` until the master answers, saves the channel and rescans if the master goes silent.
- **Pairing**: press the pair button on the master (or "Add device" on the dashboard) to open a 60 s window. Paired nodes are stored on flash. Encrypted peers for commands.
- **Reliability**: sequence numbers, `Ack` for commands and important events, retry with backoff, duplicate filtering, `Heartbeat` every 30 s, node marked offline after 3 missed heartbeats.
- **Limits**: 250-byte payload, about 20 encrypted peers, no guaranteed delivery.

### Time

NTP only, no RTC module. The ESP8266 core's SNTP client runs in the background (never blocks), starts as soon as Wi-Fi connects, uses three servers (pool.ntp.org, time.google.com, time.cloudflare.com) and resyncs every 5 minutes. Between syncs the chip's clock keeps time. After a power cut the time is unknown until the first sync: the LCD shows "Not Synced" and energy is not assigned to a day.

The master will broadcast `TimeSync` (UTC) to nodes every 10 minutes and on request. The dashboard and history use local time (UTC offset from the settings).

Later option: keep the time in the ESP8266's RTC memory so it survives software restarts and OTA updates (not power loss).

### First-time setup (Wi-Fi manager)

Implemented, see [First-time setup](#first-time-setup). Design points:

- Settings in a JSON file on LittleFS, written as a temp file and renamed, so a power cut never leaves a half-written file.
- The setup page only queues the save; the network task writes the flash and restarts the device.
- The hotspot runs in AP+STA mode, so the scan works and the saved network keeps being tried. Reconnect attempts pause while a phone is on the hotspot, because each attempt makes the radio hop channels and drops the phone.
- Passwords and API keys are never sent back by the API.

### Data and history (planned)

- The source of truth for energy is the PZEM cumulative kWh counter. Intervals are counter differences, so missed samples or restarts do not lose energy.
- Tiers: live (1 s, RAM, 10 min), minute averages (24 h), hourly kWh (2 years), daily kWh (10 years), monthly and yearly totals. Weekly views come from daily data.
- LittleFS, one file per tier per year, CRC per record, at most one write per minute (flash wear). About 70 KB per year per metered channel.
- Remote nodes use the same tiers, keyed by node and metric. CSV export from the dashboard.

### Dashboard (planned)

- One responsive page for desktop and mobile, served gzip, installable on phones, no CDN.
- Live values pushed over WebSocket instead of polling.
- Views: Live, Day (hourly), Week, Month, Year, with comparison to the previous period and cost.
- Devices page: each node's online state, signal, battery, firmware, last seen; pair / remove; OTA.
- Weather page: local station vs online data side by side.
- Versioned API `/api/v1/...`, token protected for writes.

### Weather: local station plus online data (planned)

- Local station node: BME280 (temperature, humidity, pressure), optional rain gauge, wind, light, battery voltage. Deep sleep between readings: wake, send over ESP-NOW (about 50 ms of radio), sleep. Months on a battery.
- Online data: OpenWeatherMap or Open-Meteo (free, no key, plain HTTP, which also removes the blocking HTTPS request). These are model data built from satellite and ground observations, not raw satellite readings.
- Fusion: local readings are "now", online data gives the forecast and a reference. Show the difference, allow calibration offsets, flag a sensor that drifts.

### OTA for all devices

- Master: ElegantOTA page at `/update`, admin login when set; the device restarts into the new firmware automatically. Planned: a health check after an update.
- Nodes (planned): the master hosts node images and sends `OtaNotify` (size, SHA-256, path). The node joins Wi-Fi briefly, downloads from the master, checks the hash, restarts and reports `OtaStatus`.

### Reliability and security

- Watchdog, reset reason logged, per-task timing. Planned: safe mode after 3 crash restarts in a row.
- Admin login for setup and OTA (done). Planned: API token, ESP-NOW encryption, signed OTA images.
- Optional MQTT bridge with Home Assistant auto-discovery.

### Hardware suggestions

- Replace the DHT11 with an SHT31 or BME280: the DHT11 is ±2 °C / ±5 %RH and its blocking read is slow.
- Nodes: ESP32-C3 modules; weather station on an 18650 cell with a small solar panel.

## Roadmap

| Phase | Deliverable | Status |
|---|---|---|
| 0 | Architecture, shared ESP-NOW protocol library | Done (protocol self test compiles for ESP8266, ESP32, ESP32-C3) |
| 1 | Task scheduler, non-blocking NTP clock, OTA reboot fix | Done, to be tested on hardware |
| 2 | Wi-Fi manager: setup hotspot, captive portal, settings on flash, admin login | Done, to be tested on hardware |
| 3 | History storage and aggregation (day, week, month, year), `/api/v1` | Next |
| 4 | New responsive dashboard with WebSocket and history views | |
| 5 | ESP-NOW pairing, node table, weather station node | |
| 6 | Weather fusion (local + online) | |
| 7 | OTA for master and nodes, health check | |
| 8 | Security, MQTT / Home Assistant, PCB and enclosure | |

## License

MIT License. See the LICENSE file.

## Author

Vignesh Sundar · [LinkedIn](https://www.linkedin.com/in/vignesh-sundar-m/)

## References

- [ElegantOTA](https://docs.elegantota.pro/)
- [OpenWeatherMap API](https://openweathermap.org/api)
- Original power monitoring web page adapted from [HowToElectronics](https://howtoelectronics.com)
