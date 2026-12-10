# ESP32-S3 Offline Voice-Controlled Smart Home Automation System

A standalone, offline voice-controlled smart home automation system built on the **ESP32-S3 N16R8** microcontroller. The system performs on-device speech recognition without requiring internet access or cloud APIs, controlling addressable RGB lighting, a 5V DC fan via an N-Channel MOSFET driver, and a 16x2 I2C LCD display.

---

## Features

- **100% Offline Voice Recognition:** Powered by Espressif `ESP_SR` (WakeNet `"Hi ESP"` + MultiNet command model) running locally in 8 MB OPI PSRAM, with an alternative Edge Impulse TinyML pipeline also included.
- **6 Smart Home Operating Modes:** `STUDY`, `MOVIE`, `NIGHT`, `NORMAL`, `SLEEP`, and `OFF`.
- **I2S Digital Audio:** Uses an INMP441 MEMS microphone at 16 kHz (`32-bit` to `16-bit` PCM conversion).
- **Load & Appliance Control:** Drives an 8-LED `T1S2812B-8` RGB module (expandable to 2 strips) and a 5V DC fan via an `HW-532` N-Channel MOSFET PWM module with flyback diode protection.
- **Live LCD Feedback:** Displays wake-word listening prompts (`HI ESP HEARD! / SPEAK COMMAND...`) and active appliance states on a 16x2 I2C LCD (`0x27`).
- **Standalone Operation:** Boots automatically from an external regulated 5V (2A) power supply without a host PC.

---

## Hardware & GPIO Pinout

| Component | Module Pin | ESP32-S3 / Power | Notes |
|---|---|---|---|
| **INMP441 Mic** | `SCK` / `BCLK` | `GPIO 12` | I2S Bit Clock |
| **INMP441 Mic** | `WS` / `LRCL` | `GPIO 13` | I2S Word Select |
| **INMP441 Mic** | `SD` | `GPIO 14` | I2S Data Out |
| **INMP441 Mic** | `L/R` | `Common GND` | Left channel |
| **INMP441 Mic** | `VDD` / `GND` | `3.3V` / `GND` | Strictly 3.3V |
| **16x2 I2C LCD** | `SDA` / `SCL` | `GPIO 8` / `GPIO 9` | I2C address `0x27` |
| **16x2 I2C LCD** | `VCC` / `GND` | `External 5V` / `GND` | |
| **T1S2812B-8 RGB** | `DIN` | `GPIO 16` (via 330 Ω) | 800 kHz WS2812B data |
| **T1S2812B-8 RGB** | `VCC` / `GND` | `External 5V` / `GND` | |
| **HW-532 MOSFET** | `TRIG / PWM` | `GPIO 17` | Active-HIGH PWM |
| **HW-532 MOSFET** | `VIN+` / `VIN-` | `External 5V` / `GND` | |
| **HW-532 MOSFET** | `OUT+` / `OUT-` | `5V Fan (+)` / `(-)` | With `1N4007` flyback diode |

---

## Voice Commands & Modes

Say **"Hi ESP"** first, wait for `SPEAK COMMAND...` on the LCD, then speak any of the following:

| Mode | Voice Commands | RGB Lighting | 5V Fan (`GPIO 17`) |
|---|---|---|---|
| **STUDY** | `"study time"`, `"study light"`, `"reading mode"`, `"study mode"` | Cool White `(220, 240, 255)` @ `255` | ON (`100%`) |
| **MOVIE** | `"watch movie"`, `"movie mode"` | Dim Purple `(70, 0, 180)` @ `90` | ON (`100%`) |
| **NIGHT** | `"night light"`, `"night mode"` | Warm Amber `(255, 90, 10)` @ `45` | OFF |
| **NORMAL** | `"normal light"`, `"normal mode"` | Warm White `(255, 220, 170)` @ `180` | ON (`100%`) |
| **SLEEP** | `"go to sleep"`, `"sleep mode"` | Very Dim Red-Orange `(180, 20, 5)` @ `20` | OFF |
| **OFF** | `"turn off"`, `"turn everything off"` | OFF `(0, 0, 0)` | OFF |

---

## Repository Structure

```text
SmartHomeAutomationESP32/
├── SmartHome_ESP_SR_Final/
│   └── SmartHome_ESP_SR_Final.ino   # Standalone ESP32-S3 offline voice control firmware
└── README.md
```

---

## Flashing Instructions (Arduino IDE)

1. Install the **`esp32`** board package by Espressif Systems (v3.x) via **Boards Manager**.
2. Install **`LiquidCrystal I2C`** and **`Adafruit NeoPixel`** via **Library Manager**.
3. Open `SmartHome_ESP_SR_Final/SmartHome_ESP_SR_Final.ino`.
4. Select **Tools → Board → ESP32S3 Dev Module** with:
   - **Flash Size:** `16MB (128Mb)`
   - **PSRAM:** `OPI PSRAM`
   - **USB CDC On Boot:** `Enabled`
5. Click **Upload**.
