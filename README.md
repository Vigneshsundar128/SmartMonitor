# Smart Monitor

**Smart Monitor** is an indigenous IoT product designed to monitor energy consumption along with additional features such as weather monitoring, date, and time display. This device leverages open-source libraries and custom firmware with Over-The-Air (OTA) updates to eliminate wired communication, enabling seamless firmware upgrades for continuous feature development and integration within a complete smart ecosystem.

## Features

- Real-time monitoring of energy consumption (voltage, current, power)
- Local temperature and humidity measurement
- Weather updates using OpenWeatherMap API
- Date and time synchronization via NTP server
- OTA firmware updates for hassle-free enhancements
- Modern web dashboard hosted on the device (live power, weather scene, weekly/monthly usage, bill estimate)
- JSON API (`/api/status`, `/api/history`) for Home Assistant, Node-RED or your own apps
- mDNS: open `http://smartmonitor.local` instead of hunting for the IP address
- Non-blocking, efficient firmware using timers, counters, and interrupts


## Hardware Components

- **ESP8266EX** — 32-bit Tensilica® processor-based microcontroller  
- **LCD 20x4** — for local data display (I2C communication)  
- **DHT11** — temperature and humidity sensor  
- **PZEM-004T** — voltage and current sensor (UART communication)  


## Software and Libraries Used

- **Firmware:** Developed using advanced embedded concepts (non-blocking methods, timers, counters, interrupts)  
- **OTA Updates:** [Elegant OTA](https://docs.elegantota.pro/) — open-source library for wireless firmware updates  
- **Weather Data:** OpenWeatherMap API  
- **Time Sync:** NTP server  
- **Web Interface:** Power monitoring webpage adapted from [HowToElectronics](https://howtoelectronics.com)  


## Web Dashboard

The dashboard (inspired by modern weather apps) shows:

- **Hero card**: greeting, city, an illustrated house scene that changes with the time of day and the weather (clear, clouds, rain, storm, snow, mist). The windows light up when your home is drawing power.
- **Live Power**: a load gauge, a trend chart, and capsule selectors for voltage, current, power, frequency and power factor.
- **Today / This month / Projected bill** using the tariff in `config.h`.
- **This Week**: daily kWh for the last 7 days, marked Low / Normal / High.
- **Monthly usage**: a bar chart for the current and previous month, with total, daily average and peak day.
- **Device**: Wi-Fi signal, IP, hostname, MAC, uptime, free memory, plus links to OTA update and the API.

It works offline (no CDN fonts or icons) and is stored gzip-compressed in flash (~14 KB).

### Editing the dashboard

1. Edit `web/index.html`. Open it directly in a browser to preview it with demo data (or add `?demo` to the device URL).
2. Run `python3 tools/embed_web.py` to regenerate `PowerMonitor/webpage.h`.
3. Re-flash (OTA works).

### API

| Endpoint | Description |
|---|---|
| `GET /api/status` | Device, time, live meter values, indoor sensor, weather, today's usage, tariff |
| `GET /api/history` | Daily kWh for the current and previous month (`key` = `yyyymm`, `days[0]` = day 1) |
| `GET /data` | Legacy endpoint (string values), kept for older integrations |
| `/update` | ElegantOTA firmware update |

CORS is enabled by default (`Config::Web::kAllowCors`) so other apps can read the API.

## Installation and Setup

1. Install the ESP8266 board package (3.1.x) and these libraries (the `Library/` folder has zips of the less common ones):
   - ESPAsyncTCP and ESPAsyncWebServer (ESP32Async 3.x)
   - ElegantOTA (set `ELEGANTOTA_USE_ASYNC_WEBSERVER 1` in `ElegantOTA.h`)
   - ArduinoJson **7.x** (version 5 does not work)
   - PZEM-004T-v30, DHT sensor library (+ Adafruit Unified Sensor), LiquidCrystal_I2C, NTPClient, Time

2. Edit `PowerMonitor/config.h`: Wi-Fi credentials, OpenWeatherMap URL (`units=metric`), UTC offset, tariff and currency.

3. Flash the firmware to ESP8266EX using OTA or wired connection for first upload.

4. Access the web interface via the ESP8266 IP address to monitor data.

## Usage

- View energy consumption, temperature, humidity, weather data, date, and time on the LCD display.

- Access the hosted web page on ESP8266 for detailed power monitoring.

- OTA updates allow you to upload new firmware versions without physical connection.

## Project Status

This project is currently active and under continuous development for additional features and optimizations. This have both IoT and IoT firmware. 

## Contribution

Contributions are welcome! Feel free to open issues or submit pull requests with improvements.

## License

This project is licensed under the MIT License. See the LICENSE file for details.

## Author

Vignesh Sundar

LinkedIn: https://www.linkedin.com/in/vignesh-sundar-m/

## References

Elegant OTA Library

OpenWeatherMap API

HowToElectronics for Webpage


