# SmartMonitor Ecosystem: Architecture and Roadmap

Status: draft (2026-12-21). Builds on the working `PowerMonitor` firmware (ESP8266, v3.0).

**Hardware decision (2026-12-21):** the master stays on the **NodeMCU ESP8266** for now, and there is
**no RTC module**: time comes from NTP only. The design keeps an upgrade path to ESP32 (section 3b).

## 1. Goal

A family of independent devices (power monitor, weather station, and future devices) that sync to one
**master node** over **ESP-NOW**. The master serves one responsive dashboard (desktop and mobile)
with live data and daily, weekly, monthly and yearly history. Every device can be updated over Wi-Fi (OTA).
Time comes from NTP servers on the internet; the master shares it with every node.

## 2. System overview

```
                 Internet (NTP, weather API)
                          |
                     Home Wi-Fi router
                          |  Wi-Fi (STA)
   Phone / PC  <--HTTP/WebSocket-->  MASTER NODE (NodeMCU ESP8266)
                                      - Wi-Fi manager, web dashboard, API
                                      - storage + aggregation (LittleFS)
                                      - NTP clock -> time broadcast
                                      - ESP-NOW coordinator, OTA server
                                      - power metering (PZEM) on board
                          |  ESP-NOW (same Wi-Fi channel)
          +---------------+-----------------+------------------+
     Weather station   Power monitor #2    Relay / plug     Future nodes
     (ESP32-C3, battery, deep sleep)  (ESP32-C3)   (ESP32-C3)
```

### Roles

| Role | Chip (recommended) | Jobs |
|---|---|---|
| Master | NodeMCU ESP8266 (now), ESP32 later | Router link, dashboard, storage, time, ESP-NOW hub, OTA for all nodes. Also meters its own circuit with the PZEM. |
| Slave node | NodeMCU ESP8266 or ESP32-C3 | Measure, send telemetry, accept commands, take OTA when told. No dashboard. |

**ESP8266 limits to design around:** about 80 KB RAM (about 40 KB free at run time), instruction RAM
already 95% used, one usable hardware UART (PZEM stays on SoftwareSerial), no hardware rollback for OTA.
So: small fixed buffers, no heap-heavy libraries, history in compact binary files, dashboard assets in flash.

## 3. Master firmware: task design

The Arduino ESP8266 core is single threaded (no FreeRTOS tasks). The firmware uses a small
**cooperative scheduler** (`scheduler.h`): each job is a task with a name, a period and a time budget.
Tasks must return quickly (never wait inside a task); the scheduler measures each task's run time,
counts budget overruns and reports them in `/api/status`, so a slow task is visible at once.
The task split below is the same one a FreeRTOS port would use (section 3b).

Rule learned from the v3.0 crash: **callbacks never block**. ESP-NOW and web callbacks only copy data
into a queue or read a cached snapshot. All slow work (sensor reads, flash writes, HTTP) runs in tasks.

| Task | Core* | Prio* | Period | Job |
|---|---|---|---|---|
| `net` (Wi-Fi manager) | 0 | 3 | event driven | First-run captive portal, connect/reconnect, mDNS, sets `WIFI_UP` bit |
| `espnow` | 0 | 4 | queue driven | Decode frames, pairing, acks/retries, update node table, forward telemetry |
| `time` | 0 | 2 | 1 s | NTP clock state (SNTP runs in the background, resync every 5 min), time broadcast |
| `meter` | 1 | 4 | 1 s | Read PZEM over UART2, publish snapshot |
| `storage` | 1 | 2 | 1 min / 1 h | Aggregate energy, write history files (atomic), serve history reads |
| `weather` | 0 | 1 | 10 min | Fetch weather API, fuse with local station data |
| `ui` | 1 | 1 | 250 ms | LCD pages, buttons (button ISR only sets a flag) |
| web server | 0 | (AsyncTCP) | event driven | Dashboard, REST API, WebSocket push, OTA page |

\* Core and priority apply to the ESP32 port only.

Shared state: one `SystemState` snapshot guarded by a mutex; status bits in an event group
(`WIFI_UP`, `TIME_VALID`, `METER_OK`, `STORAGE_OK`). Each task registers with the task watchdog.

### 3b. Upgrade path to ESP32

Moving the master to an ESP32 later means turning each scheduler task into a FreeRTOS task with the
core and priority above, plus queues and a mutex-guarded snapshot. Module APIs stay the same.

## 4. ESP-NOW network

- **Shared protocol library** `lib/EcoProtocol`: one header used by every firmware, so all devices
  speak the same versioned format. Frame = 8-byte header + payload + CRC-16, at most 250 bytes.
- **Generic telemetry** as (metric id, value) pairs: the master can store and chart a new device type
  without a master firmware update.
- **Channel**: ESP-NOW must use the router's Wi-Fi channel. A new node scans channels 1-13 sending
  `PairRequest` until the master answers; it saves the channel and rescans if the master goes silent.
- **Pairing**: press the pair button on the master (or click "Add device" on the dashboard) to open a
  60 s window. Paired nodes are stored in NVS. Encrypted peers (PMK/LMK) for commands.
- **Reliability**: sequence numbers, `Ack` for commands and important events, retry with backoff,
  duplicate filtering, `Heartbeat` every 30 s, node marked offline after 3 missed heartbeats.
- **Limits to design for**: 250-byte payload, about 20 encrypted peers per master, no guaranteed delivery.

## 5. Time

NTP only, no RTC module. The master uses the ESP8266 core's built-in SNTP client, which runs in the
background (it never blocks the firmware), starts immediately after Wi-Fi connects and resyncs every
5 minutes. Between syncs the chip's own clock keeps time. Until the first sync after power-up the time
is unknown: the LCD shows "Not Synced" and energy is not assigned to a day.

The master broadcasts `TimeSync` (UTC) to nodes every 10 min and on request. Stored data uses epoch
seconds; the dashboard and history use local time (UTC offset is a setting).

Later option: keep the time in the ESP8266's RTC memory so it survives software reboots and OTA updates
(not power loss).

## 6. First-time setup (Wi-Fi manager)

No credentials in source code or git. First boot (or 10 s button hold = factory reset) starts an access
point `SmartMonitor-XXXX` with a captive portal: scan networks, Wi-Fi password, location for weather,
timezone, tariff, admin password. Saved in NVS. The setup page is also reachable later from the dashboard.

## 7. Data and history

- Source of truth for energy is the PZEM cumulative kWh counter. Intervals are counter differences,
  so missed samples or reboots do not lose energy.
- Tiers: live (1 s, RAM ring of 10 min), minute averages (24 h), hourly kWh (2 years),
  daily kWh (10 years), monthly and yearly totals. Weekly views are computed from daily data.
- Storage on LittleFS, one file per tier per year, CRC per record, written via temp file + rename.
  Writes once per minute at most (flash wear). About 70 KB per year per metered channel.
- Remote nodes use the same tiers, keyed by node id and metric id.
- Export as CSV from the dashboard.

## 8. Dashboard (desktop and mobile)

- One responsive page, served gzip from LittleFS (updatable without a firmware build), installable as a
  PWA on phones, no CDN (works offline on the LAN).
- Live values pushed over WebSocket (no polling).
- Views: Live, Day (hourly bars), Week, Month, Year, with comparison to the previous period and cost.
- Devices page: every node with online state, signal, battery, firmware, last seen; pair/remove; OTA.
- Weather page: local station vs online data side by side.
- API: versioned `/api/v1/...` (status, nodes, history, settings), token protected for writes.

## 9. Weather: local station plus online data

- Local station node: BME280 (temperature, humidity, pressure), optional rain gauge, wind, light,
  battery voltage. Deep sleep between readings: wake, send over ESP-NOW (about 50 ms of radio), sleep.
  Months on a battery, which Wi-Fi nodes cannot do.
- Online data: Open-Meteo (free, no API key) or OpenWeatherMap. These are model data assimilated from
  satellite and ground observations, not raw satellite readings.
- Fusion: local readings are "now", online data gives forecast and a reference. Show the difference,
  allow calibration offsets, flag a sensor that drifts away from the reference.

## 10. OTA for all devices

- Master: ElegantOTA style page plus dual partitions and automatic rollback if the new image does not
  confirm itself healthy within 60 s.
- Nodes: the master hosts node images. It sends `OtaNotify` (encrypted) with image size and hash; the node
  joins Wi-Fi briefly, downloads from the master, checks the SHA-256, reboots, and reports `OtaStatus`.
  Same rollback rule.
- Firmware version and hardware type checked before an image is offered.

## 11. Reliability and security

- Task watchdogs, brownout detection, reset reason logged, safe mode after 3 crash boots in a row.
- Dashboard login and API token; OTA password; ESP-NOW encryption; secrets only in NVS.
- Later for a product: secure boot and flash encryption (ESP32), signed OTA images.
- Optional MQTT bridge with Home Assistant auto-discovery.

## 12. Hardware suggestions

- Master: NodeMCU ESP8266 now (PZEM on SoftwareSerial D6/D7, LCD on I2C). ESP32 later for more RAM and real tasks.
- Replace DHT11 with SHT31 or BME280: the DHT11 is +-2 C / +-5 %RH and its blocking read caused the v3.0 crash.
- Nodes: ESP32-C3 modules; weather station on 18650 cell + small solar panel.

## 13. Roadmap

| Phase | Deliverable | Test |
|---|---|---|
| 0 | Architecture, shared ESP-NOW protocol library, repo layout | Library compiles for ESP32, ESP32-C3, ESP8266 |
| 1 | Master on NodeMCU with a task scheduler, non-blocking NTP time, OTA reboot fix | Parity with v3.0 on hardware |
| 2 | Wi-Fi manager with captive portal, settings in NVS | Fresh device set up from a phone |
| 3 | History storage and aggregation, `/api/v1` | Survives power cuts, correct day/week/month/year totals |
| 4 | New responsive dashboard with WebSocket and history views | Desktop and mobile |
| 5 | ESP-NOW pairing, node table, weather station node | Station on battery reports to master |
| 6 | Weather fusion (local + online) | Side-by-side view, drift flag |
| 7 | OTA for master and nodes with rollback | Bad image rolls back |
| 8 | Security, MQTT/Home Assistant, PCB and enclosure | |
