/*
 * ============================================================
 *  Waveshare ESP32-S3-Touch-LCD-1.28
 *  Validated starter project — PlatformIO + Arduino
 *
 *  Display:  GC9A01A 240x240 round IPS — LovyanGFX
 *  Touch:    CST816S capacitive — raw I2C interrupt-driven
 *  IMU:      QMI8658 — I2C (not used in this example)
 *
 *  platformio.ini:
 *    platform = espressif32 @ 6.4.0
 *    board    = esp32-s3-devkitc-1
 *    framework = arduino
 *    lib_deps = lovyan03/LovyanGFX @ ^1.1.16
 *
 *  See README.md for full configuration reference.
 * ============================================================
 */

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Wire.h>

// ============================================================
//  DISPLAY — GC9A01A via LovyanGFX
// ============================================================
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
lgfx::LGFX_Sprite spr(&lcd);

// ============================================================
//  TOUCH — CST816S raw I2C, interrupt-driven
// ============================================================
#define CST816S_ADDR  0x15
#define TOUCH_SDA     6
#define TOUCH_SCL     7
#define TOUCH_INT     5
#define TOUCH_RST     13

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

// ============================================================
//  COLOURS (16-bit 565)
// ============================================================
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_RED     0xF800
#define C_GREEN   0x07E0
#define C_BLUE    0x001F
#define C_AMBER   0xFD20
#define C_DIM     0x4A69

// ============================================================
//  DEMO STATE
// ============================================================
int   tapCount   = 0;
int   bgColor    = C_BLACK;

// Cycle through colours on tap
uint16_t colors[] = { C_BLACK, 0x0861, 0x2104, 0x3000, 0x0030 };
int colorIndex = 0;

void drawScreen() {
    spr.fillSprite(bgColor);

    // Outer ring
    spr.drawCircle(120, 120, 118, C_DIM);

    // Board name
    spr.setTextSize(1);
    spr.setTextColor(C_DIM);
    const char* board = "ESP32-S3-Touch-LCD-1.28";
    spr.setCursor(120 - spr.textWidth(board) / 2, 60);
    spr.print(board);

    // Hello World
    spr.setTextSize(3);
    spr.setTextColor(C_WHITE);
    const char* h = "Hello";
    spr.setCursor(120 - spr.textWidth(h) / 2, 90);
    spr.print(h);

    spr.setTextSize(3);
    spr.setTextColor(C_AMBER);
    const char* w = "World";
    spr.setCursor(120 - spr.textWidth(w) / 2, 118);
    spr.print(w);

    // Tap count
    char buf[24];
    snprintf(buf, sizeof(buf), "taps: %d", tapCount);
    spr.setTextSize(2);
    spr.setTextColor(C_GREEN);
    spr.setCursor(120 - spr.textWidth(buf) / 2, 158);
    spr.print(buf);

    // Gesture hint
    spr.setTextSize(1);
    spr.setTextColor(C_DIM);
    const char* hint = "tap  double-tap  swipe";
    spr.setCursor(120 - spr.textWidth(hint) / 2, 192);
    spr.print(hint);

    spr.pushSprite(0, 0);
}

void drawGestureFlash(const char* label, uint16_t color) {
    spr.fillSprite(C_BLACK);
    spr.drawCircle(120, 120, 118, color);
    spr.drawCircle(120, 120, 117, color);
    spr.setTextSize(3);
    spr.setTextColor(color);
    spr.setCursor(120 - spr.textWidth(label) / 2, 108);
    spr.print(label);
    spr.pushSprite(0, 0);
    delay(600);
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    Serial.println("Waveshare ESP32-S3-Touch-LCD-1.28 — starter");

    lcd.init();
    lcd.setColorDepth(16);
    lcd.setSwapBytes(true);
    lcd.setBrightness(255);
    lcd.setRotation(0);

    spr.createSprite(240, 240);
    spr.setColorDepth(16);

    if (touch_init()) {
        Serial.println("Touch init OK");
    } else {
        Serial.println("Touch init FAILED — check wiring");
    }

    drawScreen();
}

// ============================================================
//  LOOP
// ============================================================
void loop() {
    uint8_t g = touch_get_gesture();

    if (g != GEST_NONE) {
        switch (g) {
            case GEST_SINGLE_TAP:
                tapCount++;
                Serial.printf("Single tap — count: %d\n", tapCount);
                drawScreen();
                break;

            case GEST_DOUBLE_TAP:
                tapCount = 0;
                colorIndex = (colorIndex + 1) % (sizeof(colors) / sizeof(colors[0]));
                bgColor = colors[colorIndex];
                Serial.println("Double tap — reset + colour change");
                drawScreen();
                break;

            case GEST_SWIPE_LEFT:
                Serial.println("Swipe left");
                drawGestureFlash("SWIPE L", C_BLUE);
                drawScreen();
                break;

            case GEST_SWIPE_RIGHT:
                Serial.println("Swipe right");
                drawGestureFlash("SWIPE R", C_BLUE);
                drawScreen();
                break;

            case GEST_SWIPE_UP:
                Serial.println("Swipe up");
                drawGestureFlash("SWIPE U", C_GREEN);
                drawScreen();
                break;

            case GEST_SWIPE_DOWN:
                Serial.println("Swipe down");
                drawGestureFlash("SWIPE D", C_RED);
                drawScreen();
                break;

            case GEST_LONG_PRESS:
                Serial.println("Long press");
                drawGestureFlash("HOLD", C_AMBER);
                drawScreen();
                break;

            default:
                break;
        }
    }

    delay(10);
}