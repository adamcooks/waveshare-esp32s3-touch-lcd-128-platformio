# Waveshare ESP32-S3-Touch-LCD-1.28
## PlatformIO + Arduino Framework — Validated Configuration Reference

This document captures working, validated settings for the Waveshare ESP32-S3-Touch-LCD-1.28
derived from hands-on debugging. The official Waveshare wiki covers MicroPython and Arduino IDE
but lacks PlatformIO-specific configuration. These settings were confirmed working as of March 2026.

---

## Board Overview

| Item | Detail |
|---|---|
| MCU | ESP32-S3R2, dual-core LX7, 240MHz |
| Display | 1.28" round IPS, 240×240, GC9A01A driver, SPI |
| Touch | CST816S capacitive, I2C |
| IMU | QMI8658, 6-axis, I2C |
| Flash | 16MB external |
| PSRAM | 2MB |
| USB | CH343P USB-to-UART, Type-C |
| Battery | MX1.25 2-pin, 3.7V LiPo, onboard charging |

---

## Working platformio.ini

```ini
[env:esp32s3]
platform = espressif32 @ 6.4.0
framework = arduino
board = esp32-s3-devkitc-1
monitor_speed = 115200
upload_speed = 921600

lib_deps =
    lovyan03/LovyanGFX @ ^1.1.16
```

### Critical notes

- `platform = espressif32 @ 6.4.0` — pin this version. Later versions cause crash-loop on boot
  before `setup()` runs. Symptom: serial shows repeated ROM bootloader output, never reaches user code.
- `board = esp32-s3-devkitc-1` — use devkitc-1, not devkitm-1
- `board_build.flash_mode = dio` — board boots in DIO mode, not QIO
- Do NOT set `board_build.psram_type` or `board_build.arduino.memory_type` — causes boot crash
- Do NOT set `board_build.partitions = default_16MB.csv` — causes boot crash on this framework version
- Use **LovyanGFX**, not TFT_eSPI — TFT_eSPI User_Setup.h is not reliably picked up by PlatformIO
  despite `-DUSER_SETUP_LOADED=1` build flag. LovyanGFX with inline class config is more reliable.

---

## Display — LovyanGFX Configuration

```cpp
#include <LovyanGFX.hpp>

class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_GC9A01 _panel;
    lgfx::Bus_SPI      _bus;
    lgfx::Light_PWM    _light;

public:
    LGFX() {
        {
            auto cfg = _bus.config();
            #if defined(SPI2_HOST)
                cfg.spi_host = SPI2_HOST;
            #else
                cfg.spi_host = SPI3_HOST;
            #endif
            cfg.spi_mode    = 0;
            cfg.freq_write  = 20000000;
            cfg.freq_read   = 0;
            cfg.spi_3wire   = false;
            cfg.use_lock    = true;
            cfg.dma_channel = 1;
            cfg.pin_sclk    = 10;
            cfg.pin_mosi    = 11;
            cfg.pin_miso    = 12;
            cfg.pin_dc      = 8;
            _bus.config(cfg);
            _panel.setBus(&_bus);
        }
        {
            auto cfg = _panel.config();
            cfg.panel_width  = 240;
            cfg.panel_height = 240;
            cfg.offset_x     = 0;
            cfg.offset_y     = 0;
            cfg.pin_cs       = 9;
            cfg.pin_rst      = 14;
            cfg.readable     = false;
            cfg.rgb_order    = false;
            cfg.invert       = true;
            cfg.dlen_16bit   = false;
            cfg.bus_shared   = true;
            _panel.config(cfg);
        }
        {
            auto cfg = _light.config();
            cfg.pin_bl      = 2;
            cfg.invert      = false;
            cfg.freq        = 44100;
            cfg.pwm_channel = 7;
            _light.config(cfg);
            _panel.setLight(&_light);
        }
        setPanel(&_panel);
    }
};

LGFX lcd;

void setup() {
    lcd.init();
    lcd.setColorDepth(16);
    lcd.setSwapBytes(true);
    lcd.setBrightness(255);
    lcd.setRotation(0);
}
```

### Display pin map

| Function | GPIO |
|---|---|
| SPI MOSI | 11 |
| SPI SCLK | 10 |
| SPI MISO | 12 |
| CS | 9 |
| DC | 8 |
| RST | 14 |
| Backlight | 2 |

---

## Touch — CST816S Raw I2C

The CST816S library available via PlatformIO has API inconsistencies across versions.
Raw I2C implementation is more reliable:

```cpp
#include <Wire.h>

#define CST816S_ADDR  0x15
#define TOUCH_SDA     6
#define TOUCH_SCL     7
#define TOUCH_INT     5
#define TOUCH_RST     13

// Gesture codes from register 0x01
#define GEST_NONE         0x00
#define GEST_SWIPE_UP     0x01
#define GEST_SWIPE_DOWN   0x02
#define GEST_SWIPE_LEFT   0x03
#define GEST_SWIPE_RIGHT  0x04
#define GEST_SINGLE_TAP   0x05
#define GEST_DOUBLE_TAP   0x0B
#define GEST_LONG_PRESS   0x0C

volatile bool touchFlag = false;

void IRAM_ATTR onTouchInt() {
    touchFlag = true;
}

void touch_reset() {
    pinMode(TOUCH_RST, OUTPUT);
    digitalWrite(TOUCH_RST, LOW);
    delay(5);
    digitalWrite(TOUCH_RST, HIGH);
    delay(50);
}

bool touch_init() {
    Wire.begin(TOUCH_SDA, TOUCH_SCL, 400000);
    pinMode(TOUCH_INT, INPUT_PULLUP);
    touch_reset();
    attachInterrupt(digitalPinToInterrupt(TOUCH_INT), onTouchInt, FALLING);
    Wire.beginTransmission(CST816S_ADDR);
    return (Wire.endTransmission() == 0);
}

uint8_t touch_get_gesture() {
    if (!touchFlag) return GEST_NONE;
    touchFlag = false;
    delay(10);
    Wire.beginTransmission(CST816S_ADDR);
    Wire.write(0x01);
    if (Wire.endTransmission(false) != 0) return GEST_NONE;
    if (Wire.requestFrom(CST816S_ADDR, (uint8_t)1) != 1) return GEST_NONE;
    return Wire.read();
}
```

### Touch notes

- CST816S only responds to I2C after a touch event wakes it — do not poll on init
- Use interrupt-driven detection (`attachInterrupt` on TOUCH_INT) — polling misses the short
  response window and results in unreliable gesture detection
- TOUCH_INT fires on FALLING edge
- I2C address 0x15
- Same I2C bus as QMI8658 IMU (GPIO6 SDA, GPIO7 SCL)

---

## SH1.0 Expansion Connector — Pin Map

12-pin connector on the back of the board. Confirmed via schematic (ESP32-S3-Touch-LCD-1.28-Sch.pdf).

| Pin | Function | Notes |
|---|---|---|
| 1 | GND | |
| 2 | GND | |
| 3 | VSYS | 5V input or output |
| 4 | RUN | Active low reset — do not use as GPIO |
| 5 | BOOT | Strapping pin — do not use as GPIO |
| 6 | ADC_AVDD | ADC reference supply — do not use |
| 7 | GND | |
| 8 | GPIO15 | Safe for ADC / digital IO |
| 9 | GPIO16 | Safe for ADC / digital IO |
| 10 | GPIO17 | Safe for ADC / digital IO |
| 11 | GPIO18 | Safe for ADC / digital IO |
| 12 | GPIO21 | Safe for digital IO |

### Wire colors (confirmed on tested unit, may vary by batch)

Counting from the GND end (pins 1-2 = two black wires):

| Pin | Color |
|---|---|
| 1 | Black |
| 2 | Black |
| 3 | Red |
| 4 | Green* |
| 5 | Yellow |
| 6 | Black (3rd) |
| 7 | Red (2nd) |
| 8 | Blue — **GPIO15** |
| 9 | ? |
| 10 | ? |
| 11 | Purple |
| 12 | Grey |

*Green wire at pin 4 confirmed to affect display/system when pulled low — consistent with RUN behavior.
Wire colors should be verified with a multimeter before use. Use continuity mode against known GND pins.

### ADC notes

- GPIO33 is NOT recognized as an ADC pin by the ESP32 Arduino core at espressif32 @ 6.4.0
- Use GPIO15 (pin 8) as the primary ADC input — confirmed working
- ESP32-S3 ADC is 12-bit (0–4095), 3.3V reference
- ADC has known non-linearity at the extremes — reliable in the 200–3800 range

---

## IMU — QMI8658

- I2C address: 0x6B (or 0x6A depending on SA0)
- Same bus as touch: SDA=GPIO6, SCL=GPIO7
- Library: `https://github.com/lyusupov/QMI8658` or direct I2C register access

---

## Common Pitfalls

| Symptom | Cause | Fix |
|---|---|---|
| Crash loop before setup() | Wrong platform version or flash/memory settings | Use espressif32 @ 6.4.0, remove psram/partition settings |
| Black screen, no backlight | LovyanGFX not initializing | Check SPI pins, confirm `cfg.invert = true` |
| Touch not responding | Polling instead of interrupt | Use attachInterrupt on TOUCH_INT (GPIO5) |
| GPIO33 ADC not working | Not mapped in this framework version | Use GPIO15 instead |
| Display colors inverted | Missing invert setting | Set `cfg.invert = true` in panel config |
| TFT_eSPI not found | User_Setup.h not picked up | Switch to LovyanGFX |

---

## Contributing to Waveshare Documentation

The official Waveshare wiki is at https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28

Waveshare accepts community contributions and corrections via:
- **GitHub**: https://github.com/waveshare — open an issue or PR on the relevant repo
- **Wiki contact**: wiki@waveshare.com (listed on some wiki pages)
- **Forum**: https://www.waveshare.com/forum — post in the ESP32 section

Key gaps in current documentation worth submitting:
1. PlatformIO configuration — completely absent from official docs
2. SH1.0 connector pin-by-pin function map
3. GPIO33 ADC limitation with espressif32 @ 6.4.0
4. LovyanGFX as preferred library over TFT_eSPI for PlatformIO
5. Interrupt-driven touch requirement for reliable gesture detection

---

*Validated March 2026 on hardware revision with CH343P USB-UART.*
*Platform: espressif32 @ 6.4.0, LovyanGFX @ 1.1.16, Arduino framework.*
