# Osmo GPS Remote (ESP32-C3 Super Mini + ATGM336H)

An ultra-compact, headless BLE GPS Remote for **DJI Osmo Action 3 / 4 / 5 Pro and Osmo Pocket 3** cameras powered by the **ESP32-C3 Super Mini** and an **ATGM336H GPS module**.

It automatically pairs and connects to your DJI camera, streaming 10Hz real-time NMEA position/altitude telemetry for embedded video GPS metadata.

---

## ⚡ Features

- 🔋 **Always-On Headless Operation**: Powered continuously, automatically connects to the camera whenever the camera is turned on.
- 📡 **10Hz GPS Telemetry**: Streams real-time latitude, longitude, altitude, speed, and satellites to DJI cameras.
- 💡 **Built-in LED Status Indicator**: Uses the built-in active-low LED on GPIO 8 for clear status feedback without external displays.
- 🔘 **BOOT Button Controls**: Dual-function GPIO 9 button for manual reconnect and pairing reset.
- 💾 **NVS Persistence**: Saves pairing credentials to onboard flash NVS so it never needs re-pairing.

---

## 🛒 Components Needed

| Component | Description |
| --- | --- |
| **ESP32-C3 Super Mini** | RISC-V Single Core ESP32-C3 development board |
| **ATGM336H GPS Module** | Multi-GNSS GPS module configured at 9600 baud |
| **Hookup Wires / Power** | 3.3V/5V power source or USB-C power |

---

## 🔌 Wiring Diagram

| ESP32-C3 Super Mini | ATGM336H GPS Module | Function / Notes |
| --- | --- | --- |
| **GPIO 4** | **TX** | ESP UART1 RX |
| **GPIO 3** | **RX** | ESP UART1 TX |
| **3V3 / 5V** | **VCC** | Power Supply |
| **GND** | **GND** | Ground |

> **Onboard Hardware**:
> - **Built-in LED**: GPIO 8 (Active-Low)
> - **BOOT Button**: GPIO 9 (Active-Low)

---

## 💡 Status LED Guide (GPIO 8)

| LED State | Meaning |
| --- | --- |
| **OFF** | No camera connected |
| **Heartbeat Blink** | Camera connected, searching for GPS satellite lock |
| **Solid ON** | Camera connected + GPS locked (10Hz telemetry active) |

---

## 🔘 BOOT Button Controls (GPIO 9)

- **Short Press (< 2 seconds)**: Forces an instant connection / scan for your paired camera.
- **Long Press (> 2 seconds)**: Erases NVS pairing memory and enters fresh **Pairing Mode** to pair with a new camera.

---

## 🚀 How to Build & Flash

### Prerequisites
- ESP-IDF v5.5.4 or PlatformIO ESP-IDF toolchain installed.

### Build and Flash Commands
```bash
# Clone the repository
git clone https://github.com/mniroy/osmo_gps_remote_v2.git
cd osmo_gps_remote_v2

# Build and flash to ESP32-C3 Super Mini
./build.sh -p /dev/cu.usbmodem101 flash monitor
```

---

## 📄 License
MIT License
