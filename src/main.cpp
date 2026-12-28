#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <SPI.h>
#include <time.h>

#include "config.h"
#include "settings.h"
#include "display.h"
#include "modes.h"
#include "web_ui.h"

// Shared global instances & state
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
Settings cfg;

String currentMood = "happy";
String currentText = "";
String prevMood = "happy";
uint16_t eyeColor = 0x07FF;
uint16_t eyeDimColor = 0x04BF;

bool needsRedraw = true;
unsigned long lastAnimMs = 0;
unsigned long nextBlinkMs = 0;
bool isBlinking = false;
int animPhase = 0;
int lookOffsetX = 0;

String notifyText = "";
unsigned long notifyUntilMs = 0;
bool notifyActive = false;

bool pomoRunning = false;
int pomoTotalSecs = 25 * 60;
int pomoRemainSecs = 25 * 60;
String pomoLabel = "FOCUS";
unsigned long pomoLastTickMs = 0;

int statCpu = 0;
int statRam = 0;
int statTemp = 0;
int statBatPct = -1;
int statBatHealth = -1;
int statBatLimit = -1;

float weatherTemp = NAN;
float weatherWind = NAN;
int weatherCode = -1;
unsigned long lastWeatherMs = 0;

bool dialDrawn = false;
int lastSec = -1;

void setup() {
  Serial.begin(115200);
  loadSettings();

  pinMode(TFT_BL, OUTPUT);
  applyBrightness();

  tft.init(240, 240, SPI_MODE3);
  tft.setRotation(2);

  currentText = "Starting...";
  drawPetFace();

  WiFi.mode(WIFI_STA);
  WiFi.begin();
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 12000) {
    delay(250);
  }

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("SmallTV-Clock-Setup");
    currentText = "WiFi Setup AP";
  } else {
    currentText = "";
    configTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
    MDNS.begin("smalltv");
    fetchWeather();
  }

  setupWebServer();
  needsRedraw = true;
  nextBlinkMs = millis() + 3000;
}

void loop() {
  handleWebServer();
  MDNS.update();

  unsigned long nowMs = millis();

  // Notification banner timeout
  if (notifyActive) {
    if (nowMs >= notifyUntilMs) {
      notifyActive = false;
      currentMood = prevMood;
      dialDrawn = false;
      needsRedraw = true;
    } else {
      return;
    }
  }

  // Pomodoro tick
  if (pomoRunning && nowMs - pomoLastTickMs >= 1000) {
    pomoLastTickMs = nowMs;
    if (pomoRemainSecs > 0) {
      pomoRemainSecs--;
      if (currentMood == "pomodoro") needsRedraw = true;
    } else {
      pomoRunning = false;
      currentMood = "happy";
      currentText = "Done!";
      needsRedraw = true;
    }
  }

  // Refresh weather every 15 min when in weather mode
  if (currentMood == "weather" && nowMs - lastWeatherMs > 900000UL) {
    fetchWeather();
    needsRedraw = true;
  }

  if (currentMood == "clock") {
    time_t now = time(nullptr);
    struct tm* ti = localtime(&now);
    if (ti && ti->tm_sec != lastSec) {
      lastSec = ti->tm_sec;
      applyBrightness();
      if (!dialDrawn) drawDial();
      drawHands(ti);
    }
    return;
  }

  if (currentMood == "digital") {
    time_t now = time(nullptr);
    struct tm* ti = localtime(&now);
    if (ti && ti->tm_sec != lastSec) {
      lastSec = ti->tm_sec;
      applyBrightness();
      drawDigitalClock();
    }
    return;
  }

  if (currentMood == "pomodoro") {
    if (needsRedraw) drawPomodoro();
    return;
  }

  if (currentMood == "stats") {
    if (needsRedraw) drawStats();
    else {
      time_t now = time(nullptr);
      struct tm* ti = localtime(&now);
      if (ti && ti->tm_sec != lastSec) { lastSec = ti->tm_sec; drawDateTimeBar(); }
    }
    return;
  }

  if (currentMood == "weather") {
    if (needsRedraw) drawWeather();
    else {
      time_t now = time(nullptr);
      struct tm* ti = localtime(&now);
      if (ti && ti->tm_sec != lastSec) { lastSec = ti->tm_sec; drawDateTimeBar(); }
    }
    return;
  }

  // Periodic animations
  if ((currentMood == "love" || currentMood == "sad" || currentMood == "sleepy" || currentMood == "thinking") &&
      nowMs - lastAnimMs >= 600) {
    lastAnimMs = nowMs;
    animPhase++;
    needsRedraw = true;
  }

  // Auto-idle blink & subtle look left/right
  if (cfg.autoIdle && currentMood == "normal" && nowMs >= nextBlinkMs) {
    isBlinking = !isBlinking;
    if (!isBlinking) {
      int r = random(5);
      lookOffsetX = (r == 0) ? -6 : ((r == 1) ? 6 : 0);
    }
    nextBlinkMs = nowMs + (isBlinking ? 150 : (2600 + random(2400)));
    needsRedraw = true;
  }

  if (needsRedraw) {
    applyBrightness();
    drawPetFace();
  } else {
    time_t now = time(nullptr);
    struct tm* ti = localtime(&now);
    if (ti && ti->tm_sec != lastSec) {
      lastSec = ti->tm_sec;
      drawDateTimeBar();
    }
  }
}
