# JBD/Xiaoxiang BMS Display

A firmware for monitoring and managing a **JBD/Xiaoxiang BLE BMS** (battery management system), running on the **Waveshare ESP32-C6 Touch LCD 1.47** development board.
I personally use it in combination with a **MOSEWORTH LiFePO4 12V** battery i got from Aliexpress.

## Features

- **BLE connection** to JBD/Xiaoxiang BMS — polls pack voltage, current, SOC, cell voltages, temperatures and FET status
- **Touch display UI** (LVGL) — SOC, voltage, cell voltages, settings
- **SOC charge limiter** — automatically stops charging at a configurable SOC threshold and starts again after discharging, eg. to limit SOC to 80%
- **Web interface** — live dashboard, rough history graph (Chart.js), charge/discharge control, and configuration (served from SD card)
- **MQTT publishing** — periodic push of BMS data to a configurable broker
- **Multi-profile WiFi** — up to 10 SSID/password pairs with automatic fallback AP mode
- **Current estimator** — time-remaining estimates until full/empty
- **BMS simulation mode** — test limiter and UI without a real BMS connected

## Hardware

| | |
|---|---|
| **Board** | [Waveshare ESP32-C6-Touch-LCD-1.47](https://www.waveshare.com/esp32-c6-touch-lcd-1.47.htm) |
| **Storage** | MicroSD card (serves web UI files) |

## Building & Flashing

### Prerequisites

- [PlatformIO](https://platformio.org/) (VS Code extension or CLI)

### Build & flash

```bash
# Clone the repo
git clone https://github.com/mbfoo/xiaoxiang_bms_display
cd xiaoxiang_bms_display

# Copy and edit defaults in config.h.sample
cp src/config.h.sample src/config.h
vim src/config.h

# Build and flash (PlatformIO)
pio run --target upload

# Open serial monitor
pio device monitor --baud 115200
```


### SD card setup

The web interface is served from the SD card. Copy the contents of the `data/` folder to the root of a FAT32-formatted MicroSD card:

```
data/
├── index.html       # dashboard
├── config.html      # configuration page
└── history.html     # history graph
```

Insert the card before powering on the board.

### First-time configuration

1. On first boot with no WiFi configured, the board starts a soft AP: **`bms-ap`**
2. Connect to it and open **http://192.168.4.1/config.html**
3. Enter your WiFi credentials, BMS bluetooth device name (BLE advertised name fragment), and, if required, MQTT settings
4. Save — the board will reboot and connect automatically


## License

MIT