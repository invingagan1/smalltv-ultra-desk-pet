#pragma once

#include <Arduino.h>
#include <Adafruit_ST7789.h>

// GeekMagic SmallTV Ultra (ESP8266) ST7789 240x240 pinout
#define TFT_CS   15
#define TFT_DC    0
#define TFT_RST   2
#define TFT_BL    5   // Active LOW backlight (PWM capable)

// Default timezone (Europe/Brussels / Paris / Berlin: CET/CEST)
static const char* TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Open-Meteo API (free, no API key)
static const char* WEATHER_URL =
  "http://api.open-meteo.com/v1/forecast?latitude=50.85&longitude=4.35&current_weather=true";

// Clock geometry
static const int CX = 120;
static const int CY = 120;
static const int RADIUS = 112;

// Colors (RGB565)
static const uint16_t COL_BG      = ST77XX_BLACK;
static const uint16_t COL_RING    = 0x7BEF;
static const uint16_t COL_TICK    = 0xC618;
static const uint16_t COL_MAJOR   = ST77XX_WHITE;
static const uint16_t COL_HOUR    = ST77XX_WHITE;
static const uint16_t COL_MIN     = 0xDEFB;
static const uint16_t COL_SEC     = 0xF986;
static const uint16_t COL_CENTER  = 0xF986;
static const uint16_t COL_DATE    = 0x9CD3;
static const uint16_t COL_PINK    = 0xF81F;
static const uint16_t COL_BLUSH   = 0xFBAE;
static const uint16_t COL_ANGRY   = 0xF986;
static const uint16_t COL_TEAR    = 0x3DDF;
static const uint16_t COL_SLEEP   = 0xAD75;
static const uint16_t COL_GREEN   = 0x07E0;
static const uint16_t COL_AMBER   = 0xFD20;

// Persistent settings stored in EEPROM
struct Settings {
  uint8_t magic;
  char mood[16];
  char theme[12];
  uint8_t brightness;   // 10..255
  uint8_t autoDim;      // 0/1
  uint8_t autoIdle;     // 0/1
};
static const uint8_t CFG_MAGIC = 0x5A;

// Shared display & state externs
extern Adafruit_ST7789 tft;
extern Settings cfg;

extern String currentMood;
extern String currentText;
extern String prevMood;
extern uint16_t eyeColor;
extern uint16_t eyeDimColor;

extern bool needsRedraw;
extern unsigned long lastAnimMs;
extern unsigned long nextBlinkMs;
extern bool isBlinking;
extern int animPhase;
extern int lookOffsetX;

// Notification overlay
extern String notifyText;
extern unsigned long notifyUntilMs;
extern bool notifyActive;

// Pomodoro state
extern bool pomoRunning;
extern int pomoTotalSecs;
extern int pomoRemainSecs;
extern String pomoLabel;
extern unsigned long pomoLastTickMs;

// PC Stats state
extern int statCpu;
extern int statRam;
extern int statTemp;
extern int statBatPct;
extern int statBatHealth;
extern int statBatLimit;

// Weather state
extern float weatherTemp;
extern float weatherWind;
extern int weatherCode;
extern unsigned long lastWeatherMs;

// Clock state
extern bool dialDrawn;
extern int lastSec;
