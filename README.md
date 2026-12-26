# SmallTV Ultra Desk Pet Firmware

Custom open-source ESP8266 firmware for the **GeekMagic SmallTV Ultra** (240×240 ST7789 IPS display), featuring an animated desk pet, analog/digital clocks, Pomodoro timer, live weather, PC monitor, notification banners, a live-preview web UI, and a REST API for scripts & AI agents.

## Photos

| Happy | Sleepy | Analog Clock |
| :---: | :---: | :---: |
| ![Happy](docs/pet-happy.jpg) | ![Sleepy](docs/pet-sleepy.jpg) | ![Analog Clock](docs/analog-clock.jpg) |

## Web UI Preview

![Web UI Live Preview](docs/web-ui-preview.png)

| Happy | Love | Weather | Analog Clock |
| :---: | :---: | :---: | :---: |
| ![Happy Preview](docs/preview-happy.png) | ![Love Preview](docs/preview-love.png) | ![Weather Preview](docs/preview-weather.png) | ![Clock Preview](docs/preview-clock.png) |

## Features

- **Animated Desk Pet (9 moods):** `happy`, `love`, `normal` (auto-blink & idle look), `wink`, `thinking`, `surprised`, `sleepy`, `sad`, `angry`
- **Clock Modes:** `clock` (Analog) and `digital` (bold minimalist digits)
- **Pomodoro Timer:** circular progress ring with **custom duration (1–180 min)** and **custom label**
- **Live Weather:** fetches temperature, weather code, and wind speed (`km/h`) from Open-Meteo (free, no API key)
- **PC Monitor:** displays live CPU, RAM, and temperature bar gauges
- **Notification Banner:** temporary full-screen alert that automatically returns to the previous mood
- **Display Settings:** 5 eye color themes (`cyan`, `green`, `amber`, `pink`, `white`), PWM backlight brightness, night auto-dim (22:00–07:00), and auto-idle toggle
- **Persistent Settings:** saved in EEPROM across reboots
- **Web UI with Live Preview:** 240×240 HTML5 `<canvas>` preview auto-syncing every 2.5 seconds
- **Wi-Fi Setup & AP Fallback:** if saved Wi-Fi fails, starts `SmallTV-Clock-Setup` at `http://192.168.4.1/`
- **mDNS:** reachable at `http://smalltv.local/`
- **OTA Updates:** built-in `/update` endpoint so you never need to open the casing

## Hardware Pinout (SmallTV Ultra — ESP8266)

| Signal | GPIO | Notes |
| --- | --- | --- |
| `SCLK` | 14 | Hardware SPI |
| `MOSI` | 13 | Hardware SPI |
| `CS` | 15 | Boot-strap pin |
| `DC` | 0 | Boot-strap pin |
| `RST` | 2 | Boot-strap pin |
| `BL` | 5 | Backlight (Active LOW, PWM) |

Display init uses `tft.init(240, 240, SPI_MODE3)` and `tft.setRotation(2)`.

## Build & Flash

### Build only
```bash
chmod +x build.sh
./build.sh
```

Output binary: `.pio/build/smalltv_ultra/firmware.bin`

### Build & OTA flash
```bash
./build.sh --flash 192.168.0.126
```

### Stream Live PC Stats (Linux)
```bash
./pc_stats.sh 192.168.0.126 3
```
Reads CPU, RAM, and CPU temperature from `/proc/stat`, `/proc/meminfo`, and `/sys/class/thermal`, and pushes them to `/api/stats` every 3 seconds.

You can also upload `firmware.bin` manually in a browser at `http://<device-ip>/update`.

> **Tip:** To revert to the stock firmware, download the matching `.bin` from [GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra) and upload it via `/update`.

## REST API

All endpoints accept `GET` or `POST`:

```bash
# List all available moods, themes, and endpoints
curl "http://smalltv.local/api/moods"

# Get current state (JSON)
curl "http://smalltv.local/api/mood"

# Change mood/mode + optional caption
curl "http://smalltv.local/api/mood?set=happy&text=All+done!"

# Display settings (theme, brightness 10-255, autoDim 0/1, autoIdle 0/1)
curl "http://smalltv.local/api/settings?theme=green&brightness=180&autoDim=1&autoIdle=1"

# Pomodoro timer (action: start | pause | reset)
curl "http://smalltv.local/api/timer?action=start&mins=45&label=Deep+Work"

# Push live PC stats
curl "http://smalltv.local/api/stats?cpu=42&ram=61&temp=58"

# Flash a temporary notification banner (returns to previous mood after secs)
curl "http://smalltv.local/api/notify?text=Coffee+break!&secs=10"
```

## License

MIT
