#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266mDNS.h>
#include <WiFiClient.h>
#include <EEPROM.h>
#include <SPI.h>
#include <time.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

// GeekMagic SmallTV Ultra (ESP8266) ST7789 240x240 pinout
#define TFT_CS   15
#define TFT_DC    0
#define TFT_RST   2
#define TFT_BL    5   // Active LOW backlight (PWM capable)

// Default timezone (Europe/Brussels / Paris / Berlin: CET/CEST)
static const char* TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Clock geometry
static const int CX = 120;
static const int CY = 120;
static const int RADIUS = 112;

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
ESP8266WebServer server(80);
ESP8266HTTPUpdateServer httpUpdater;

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
Settings cfg;

// Runtime state
String currentMood = "happy";
String currentText = "";
String prevMood = "happy";
uint16_t eyeColor = 0x07FF; // cyan default
uint16_t eyeDimColor = 0x04BF;

bool needsRedraw = true;
unsigned long lastAnimMs = 0;
unsigned long nextBlinkMs = 0;
bool isBlinking = false;
int animPhase = 0;
int lookOffsetX = 0;

// Notification overlay
String notifyText = "";
unsigned long notifyUntilMs = 0;
bool notifyActive = false;

// Pomodoro state
bool pomoRunning = false;
int pomoTotalSecs = 25 * 60;
int pomoRemainSecs = 25 * 60;
String pomoLabel = "FOCUS";
unsigned long pomoLastTickMs = 0;

// PC Stats state
int statCpu = 0;
int statRam = 0;
int statTemp = 0;

// Weather state (Open-Meteo, no API key)
float weatherTemp = NAN;
float weatherWind = NAN;
int weatherCode = -1;
unsigned long lastWeatherMs = 0;
static const char* WEATHER_URL =
  "http://api.open-meteo.com/v1/forecast?latitude=50.85&longitude=4.35&current_weather=true";

// Clock state
static int prevHx = CX, prevHy = CY;
static int prevMx = CX, prevMy = CY;
static int prevSx = CX, prevSy = CY;
static int prevSbx = CX, prevSby = CY;
static bool handsDrawn = false;
static int lastSec = -1;
static int lastMday = -1;
static bool dialDrawn = false;

static void applyTheme(const String& t) {
  String th = t;
  th.toLowerCase();
  if (th == "green")      { eyeColor = COL_GREEN;    eyeDimColor = 0x04E0; }
  else if (th == "amber") { eyeColor = COL_AMBER;    eyeDimColor = 0xA320; }
  else if (th == "pink")  { eyeColor = COL_PINK;     eyeDimColor = 0x9012; }
  else if (th == "white") { eyeColor = ST77XX_WHITE; eyeDimColor = 0xB596; }
  else                    { th = "cyan"; eyeColor = 0x07FF; eyeDimColor = 0x04BF; }
  strncpy(cfg.theme, th.c_str(), sizeof(cfg.theme) - 1);
  cfg.theme[sizeof(cfg.theme) - 1] = '\0';
}

static void saveSettings() {
  cfg.magic = CFG_MAGIC;
  strncpy(cfg.mood, currentMood.c_str(), sizeof(cfg.mood) - 1);
  cfg.mood[sizeof(cfg.mood) - 1] = '\0';
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

static void loadSettings() {
  EEPROM.begin(128);
  EEPROM.get(0, cfg);
  if (cfg.magic != CFG_MAGIC) {
    cfg.magic = CFG_MAGIC;
    strcpy(cfg.mood, "happy");
    strcpy(cfg.theme, "cyan");
    cfg.brightness = 220;
    cfg.autoDim = 1;
    cfg.autoIdle = 1;
    EEPROM.put(0, cfg);
    EEPROM.commit();
  }
  currentMood = String(cfg.mood);
  if (currentMood.length() == 0) currentMood = "happy";
  applyTheme(String(cfg.theme));
  if (cfg.brightness < 10) cfg.brightness = 220;
}

static void applyBrightness() {
  int level = cfg.brightness;
  if (cfg.autoDim) {
    time_t now = time(nullptr);
    struct tm* ti = localtime(&now);
    if (ti && now > 1700000000 && (ti->tm_hour >= 22 || ti->tm_hour < 7)) {
      level = level / 4;
      if (level < 12) level = 12;
    }
  }
  // Active LOW PWM on ESP8266 (0 = full bright, 255 = off)
  analogWriteRange(255);
  analogWrite(TFT_BL, 255 - constrain(level, 10, 255));
}

static void drawThickLine(int x0, int y0, int x1, int y1, int thickness, uint16_t color) {
  tft.drawLine(x0, y0, x1, y1, color);
  if (thickness >= 2) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len > 0.001f) {
      float nx = -dy / len;
      float ny = dx / len;
      for (int i = 1; i <= thickness / 2; i++) {
        tft.drawLine(x0 + (int)(nx * i), y0 + (int)(ny * i),
                     x1 + (int)(nx * i), y1 + (int)(ny * i), color);
        tft.drawLine(x0 - (int)(nx * i), y0 - (int)(ny * i),
                     x1 - (int)(nx * i), y1 - (int)(ny * i), color);
      }
    }
  }
}

static void drawHeart(int cx, int cy, int r, uint16_t color) {
  tft.fillCircle(cx - r / 2, cy - r / 3, r / 2 + 1, color);
  tft.fillCircle(cx + r / 2, cy - r / 3, r / 2 + 1, color);
  tft.fillTriangle(cx - r - 1, cy - r / 6, cx + r + 1, cy - r / 6, cx, cy + r, color);
}

static void drawHappyArc(int cx, int cy, int w, int h, uint16_t color) {
  for (int t = 0; t < 7; t++) {
    for (int x = -w; x <= w; x++) {
      float nx = (float)x / w;
      int y = (int)(-h * (1.0f - nx * nx));
      tft.drawPixel(cx + x, cy + y + t, color);
    }
  }
}

static void drawSadArc(int cx, int cy, int w, int h, uint16_t color) {
  for (int t = 0; t < 5; t++) {
    for (int x = -w; x <= w; x++) {
      float nx = (float)x / w;
      int y = (int)(h * (1.0f - nx * nx));
      tft.drawPixel(cx + x, cy + y + t, color);
    }
  }
}

static void drawCaption() {
  if (currentText.length() == 0) return;
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(2);
  String shown = currentText.substring(0, 18);
  int tw = shown.length() * 12;
  int tx = (240 - tw) / 2;
  if (tx < 4) tx = 4;
  tft.setCursor(tx, 192);
  tft.print(shown);
}

static void drawDateTimeBar() {
  static const char* DAYS[]   = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  static const char* MONTHS[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  time_t now = time(nullptr);
  struct tm* ti = localtime(&now);
  if (!ti) return;

  char buf[32];
  snprintf(buf, sizeof(buf), "%s %02d %s  %02d:%02d:%02d",
           DAYS[ti->tm_wday], ti->tm_mday, MONTHS[ti->tm_mon],
           ti->tm_hour, ti->tm_min, ti->tm_sec);

  tft.fillRect(0, 218, 240, 22, COL_BG);
  tft.drawFastHLine(16, 216, 208, 0x2104);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextSize(1);
  int tw = strlen(buf) * 6;
  int tx = (240 - tw) / 2;
  if (tx < 2) tx = 2;
  tft.setCursor(tx, 225);
  tft.print(buf);
}

static void drawNotificationBanner() {
  tft.fillScreen(0x0210); // deep navy
  tft.drawRoundRect(10, 10, 220, 220, 16, eyeColor);
  tft.drawRoundRect(12, 12, 216, 216, 14, eyeColor);

  tft.setTextColor(eyeColor, 0x0210);
  tft.setTextSize(2);
  tft.setCursor(58, 38);
  tft.print("NOTICE");

  tft.setTextColor(ST77XX_WHITE, 0x0210);
  tft.setTextSize(2);
  // Word wrap simple 16-char lines
  int y = 96;
  int pos = 0;
  while (pos < (int)notifyText.length() && y < 190) {
    String line = notifyText.substring(pos, pos + 16);
    int tw = line.length() * 12;
    tft.setCursor((240 - tw) / 2, y);
    tft.print(line);
    pos += 16;
    y += 24;
  }
}

static void drawDigitalClock() {
  time_t now = time(nullptr);
  struct tm* ti = localtime(&now);
  if (!ti) return;

  static const char* DAYS[]   = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  static const char* MONTHS[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};

  tft.fillScreen(COL_BG);
  char hm[8];
  snprintf(hm, sizeof(hm), "%02d:%02d", ti->tm_hour, ti->tm_min);
  tft.setTextColor(eyeColor, COL_BG);
  tft.setTextSize(6);
  tft.setCursor(30, 74);
  tft.print(hm);

  char sc[4];
  snprintf(sc, sizeof(sc), ":%02d", ti->tm_sec);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextSize(3);
  tft.setCursor(150, 134);
  tft.print(sc);

  char dt[20];
  snprintf(dt, sizeof(dt), "%s %02d %s", DAYS[ti->tm_wday], ti->tm_mday, MONTHS[ti->tm_mon]);
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(2);
  int tw = strlen(dt) * 12;
  tft.setCursor((240 - tw) / 2, 182);
  tft.print(dt);
  needsRedraw = false;
}

static void drawPomodoro() {
  tft.fillScreen(COL_BG);
  float frac = (pomoTotalSecs > 0) ? (float)pomoRemainSecs / pomoTotalSecs : 0.0f;
  int r = 98;
  tft.drawCircle(CX, CY, r, 0x2104);
  tft.drawCircle(CX, CY, r - 1, 0x2104);

  int steps = (int)(frac * 180.0f);
  for (int i = 0; i < steps; i++) {
    float a = ((i * 2.0f) - 90.0f) * DEG_TO_RAD;
    int px = CX + (int)roundf(cosf(a) * r);
    int py = CY + (int)roundf(sinf(a) * r);
    tft.fillCircle(px, py, 4, pomoRunning ? eyeColor : COL_AMBER);
  }

  int mm = pomoRemainSecs / 60;
  int ss = pomoRemainSecs % 60;
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d", mm, ss);
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(4);
  tft.setCursor(60, 96);
  tft.print(buf);

  tft.setTextSize(2);
  tft.setTextColor(pomoRunning ? COL_GREEN : COL_AMBER, COL_BG);
  String lbl = pomoLabel.length() > 0 ? pomoLabel.substring(0, 12) : (pomoRunning ? "FOCUS" : "PAUSED");
  if (!pomoRunning && pomoLabel == "FOCUS") lbl = "PAUSED";
  int tw = lbl.length() * 12;
  tft.setCursor((240 - tw) / 2, 142);
  tft.print(lbl);

  needsRedraw = false;
}

static void drawBar(int y, const char* label, int pct, uint16_t col, const char* unit) {
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(2);
  tft.setCursor(16, y);
  tft.print(label);
  char val[12];
  snprintf(val, sizeof(val), "%d%s", pct, unit);
  tft.setCursor(165, y);
  tft.print(val);

  tft.fillRoundRect(16, y + 22, 208, 16, 6, 0x2104);
  int w = constrain((pct * 208) / 100, 0, 208);
  if (w > 0) tft.fillRoundRect(16, y + 22, w, 16, 6, col);
}

static void drawStats() {
  tft.fillScreen(COL_BG);
  tft.setTextColor(eyeColor, COL_BG);
  tft.setTextSize(2);
  tft.setCursor(52, 14);
  tft.print("PC MONITOR");

  drawBar(54,  "CPU",  statCpu,  eyeColor,  "%");
  drawBar(108, "RAM",  statRam,  COL_GREEN, "%");
  drawBar(162, "TEMP", statTemp, statTemp > 75 ? COL_ANGRY : COL_AMBER, "C");

  drawDateTimeBar();
  needsRedraw = false;
}

static void fetchWeather() {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClient client;
  HTTPClient http;
  if (http.begin(client, WEATHER_URL)) {
    int code = http.GET();
    if (code == 200) {
      String body = http.getString();
      int cw = body.indexOf("\"current_weather\":");
      if (cw >= 0) {
        String sub = body.substring(cw);
        int ti = sub.indexOf("\"temperature\":");
        if (ti >= 0) weatherTemp = sub.substring(ti + 14).toFloat();
        int wi = sub.indexOf("\"windspeed\":");
        if (wi >= 0) weatherWind = sub.substring(wi + 12).toFloat();
        int ci = sub.indexOf("\"weathercode\":");
        if (ci >= 0) weatherCode = sub.substring(ci + 14).toInt();
        lastWeatherMs = millis();
      }
    }
    http.end();
  }
}

static const char* weatherLabel(int code) {
  if (code == 0) return "Clear";
  if (code <= 3) return "Cloudy";
  if (code <= 49) return "Fog";
  if (code <= 69) return "Rain";
  if (code <= 79) return "Snow";
  if (code <= 99) return "Storm";
  return "Unknown";
}

static void drawWeather() {
  tft.fillScreen(COL_BG);
  // Simple sun/cloud icon
  if (weatherCode == 0) {
    tft.fillCircle(120, 68, 22, COL_AMBER);
  } else {
    tft.fillCircle(104, 72, 16, ST77XX_WHITE);
    tft.fillCircle(126, 66, 20, ST77XX_WHITE);
    tft.fillCircle(144, 74, 14, ST77XX_WHITE);
    tft.fillRect(102, 74, 44, 14, ST77XX_WHITE);
    if (weatherCode >= 50 && weatherCode <= 69) {
      tft.drawLine(108, 94, 102, 104, COL_TEAR);
      tft.drawLine(122, 94, 116, 104, COL_TEAR);
      tft.drawLine(136, 94, 130, 104, COL_TEAR);
    }
  }

  tft.setTextColor(eyeColor, COL_BG);
  tft.setTextSize(4);
  char tbuf[16];
  if (isnan(weatherTemp)) strcpy(tbuf, "--.-C");
  else snprintf(tbuf, sizeof(tbuf), "%.1fC", weatherTemp);
  int tw = strlen(tbuf) * 24;
  tft.setCursor((240 - tw) / 2, 122);
  tft.print(tbuf);

  const char* lbl = weatherLabel(weatherCode);
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(2);
  tft.setCursor((240 - strlen(lbl) * 12) / 2, 166);
  tft.print(lbl);

  if (!isnan(weatherWind)) {
    char wbuf[20];
    snprintf(wbuf, sizeof(wbuf), "Wind: %.0f km/h", weatherWind);
    tft.setTextColor(COL_DATE, COL_BG);
    tft.setTextSize(1);
    tft.setCursor((240 - strlen(wbuf) * 6) / 2, 194);
    tft.print(wbuf);
  }

  drawDateTimeBar();
  needsRedraw = false;
}

static void drawPetFace() {
  tft.fillScreen(COL_BG);
  int lx = 74 + lookOffsetX, rx = 166 + lookOffsetX, ey = 104;

  if (currentMood == "happy") {
    drawHappyArc(lx, ey + 6, 26, 20, eyeColor);
    drawHappyArc(rx, ey + 6, 26, 20, eyeColor);
    tft.fillCircle(42, 136, 12, COL_BLUSH);
    tft.fillCircle(198, 136, 12, COL_BLUSH);
    drawSadArc(120, 140, 18, 10, eyeColor);
  } else if (currentMood == "love") {
    int pulse = (animPhase % 2 == 0) ? 20 : 24;
    drawHeart(lx, ey, pulse, COL_PINK);
    drawHeart(rx, ey, pulse, COL_PINK);
    tft.fillCircle(42, 138, 12, COL_BLUSH);
    tft.fillCircle(198, 138, 12, COL_BLUSH);
    drawSadArc(120, 142, 16, 8, COL_PINK);
  } else if (currentMood == "sad") {
    tft.fillRoundRect(lx - 24, ey - 14, 48, 34, 14, eyeDimColor);
    tft.fillRoundRect(rx - 24, ey - 14, 48, 34, 14, eyeDimColor);
    drawThickLine(lx - 26, ey - 10, lx + 20, ey - 28, 8, COL_BG);
    drawThickLine(rx + 26, ey - 10, rx - 20, ey - 28, 8, COL_BG);
    int ty = ey + 26 + (animPhase % 3) * 10;
    tft.fillCircle(rx + 18, ty, 5, COL_TEAR);
    tft.fillTriangle(rx + 13, ty - 2, rx + 23, ty - 2, rx + 18, ty - 11, COL_TEAR);
    drawHappyArc(120, 162, 20, 10, eyeDimColor);
  } else if (currentMood == "angry") {
    tft.fillRoundRect(lx - 26, ey - 14, 52, 34, 10, COL_ANGRY);
    tft.fillRoundRect(rx - 26, ey - 14, 52, 34, 10, COL_ANGRY);
    tft.fillTriangle(lx - 30, ey - 24, lx + 30, ey - 24, lx + 30, ey + 2, COL_BG);
    tft.fillTriangle(rx - 30, ey - 24, rx + 30, ey - 24, rx - 30, ey + 2, COL_BG);
    tft.fillRoundRect(98, 152, 44, 6, 3, COL_ANGRY);
  } else if (currentMood == "sleepy") {
    tft.fillRoundRect(lx - 26, ey + 2, 52, 10, 5, COL_SLEEP);
    tft.fillRoundRect(rx - 26, ey + 2, 52, 10, 5, COL_SLEEP);
    tft.fillCircle(120, 152, 6, COL_SLEEP);
    tft.setTextColor(COL_SLEEP, COL_BG);
    tft.setTextSize(2);
    int zOff = (animPhase % 3) * 6;
    tft.setCursor(166, 62 - zOff); tft.print("z");
    tft.setTextSize(3);
    tft.setCursor(184, 38 - zOff); tft.print("Z");
  } else if (currentMood == "surprised") {
    tft.fillCircle(lx, ey, 28, eyeColor);
    tft.fillCircle(rx, ey, 28, eyeColor);
    tft.fillCircle(lx, ey, 11, COL_BG);
    tft.fillCircle(rx, ey, 11, COL_BG);
    tft.fillCircle(lx - 5, ey - 5, 4, ST77XX_WHITE);
    tft.fillCircle(rx - 5, ey - 5, 4, ST77XX_WHITE);
    tft.drawCircle(120, 158, 11, eyeColor);
    tft.drawCircle(120, 158, 10, eyeColor);
  } else if (currentMood == "thinking") {
    tft.fillRoundRect(lx - 22, ey - 24, 44, 48, 16, eyeColor);
    tft.fillRoundRect(rx - 22, ey - 24, 44, 48, 16, eyeColor);
    tft.fillCircle(lx + 6, ey - 6, 9, COL_BG);
    tft.fillCircle(rx + 6, ey - 6, 9, COL_BG);
    for (int i = 0; i < 3; i++) {
      uint16_t c = (i <= (animPhase % 3)) ? eyeColor : 0x2104;
      tft.fillCircle(100 + i * 20, 158, 5, c);
    }
  } else if (currentMood == "wink") {
    tft.fillRoundRect(lx - 24, ey - 26, 48, 54, 18, eyeColor);
    tft.fillCircle(lx - 7, ey - 10, 7, ST77XX_WHITE);
    drawHappyArc(rx, ey + 6, 26, 18, eyeColor);
    tft.fillCircle(198, 136, 12, COL_BLUSH);
    drawSadArc(120, 144, 18, 10, eyeColor);
  } else {
    if (isBlinking) {
      tft.fillRoundRect(lx - 26, ey, 52, 8, 4, eyeColor);
      tft.fillRoundRect(rx - 26, ey, 52, 8, 4, eyeColor);
    } else {
      tft.fillRoundRect(lx - 24, ey - 28, 48, 56, 18, eyeColor);
      tft.fillRoundRect(rx - 24, ey - 28, 48, 56, 18, eyeColor);
      tft.fillCircle(lx - 7, ey - 12, 7, ST77XX_WHITE);
      tft.fillCircle(rx - 7, ey - 12, 7, ST77XX_WHITE);
    }
    drawSadArc(120, 148, 14, 7, eyeColor);
  }

  drawCaption();
  drawDateTimeBar();
  needsRedraw = false;
}

static void drawDial() {
  tft.fillScreen(COL_BG);
  tft.drawCircle(CX, CY, RADIUS, COL_RING);
  tft.drawCircle(CX, CY, RADIUS - 1, COL_RING);

  for (int i = 0; i < 60; i++) {
    float angle = (i * 6.0f - 90.0f) * DEG_TO_RAD;
    bool isHour = (i % 5 == 0);
    bool isQuarter = (i % 15 == 0);
    int inner = isQuarter ? RADIUS - 16 : (isHour ? RADIUS - 12 : RADIUS - 6);
    int outer = RADIUS - 3;
    int x0 = CX + (int)roundf(cosf(angle) * inner);
    int y0 = CY + (int)roundf(sinf(angle) * inner);
    int x1 = CX + (int)roundf(cosf(angle) * outer);
    int y1 = CY + (int)roundf(sinf(angle) * outer);
    if (isQuarter) drawThickLine(x0, y0, x1, y1, 3, COL_MAJOR);
    else if (isHour) drawThickLine(x0, y0, x1, y1, 2, COL_MAJOR);
    else tft.drawLine(x0, y0, x1, y1, COL_TICK);
  }

  tft.setTextColor(COL_MAJOR, COL_BG);
  tft.setTextSize(2);
  tft.setCursor(CX - 11, CY - RADIUS + 24); tft.print("12");
  tft.setCursor(CX + RADIUS - 32, CY - 7); tft.print("3");
  tft.setCursor(CX - 5, CY + RADIUS - 38); tft.print("6");
  tft.setCursor(CX - RADIUS + 22, CY - 7); tft.print("9");

  dialDrawn = true;
  handsDrawn = false;
  lastMday = -1;
}

static void drawDateBadge(const struct tm* ti) {
  static const char* DAYS[]   = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  static const char* MONTHS[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  char buf[20];
  snprintf(buf, sizeof(buf), "%s %02d %s", DAYS[ti->tm_wday], ti->tm_mday, MONTHS[ti->tm_mon]);
  tft.fillRect(CX - 40, CY + 34, 80, 16, COL_BG);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextSize(1);
  tft.setCursor(CX - (strlen(buf) * 6) / 2, CY + 38);
  tft.print(buf);
}

static void drawHands(const struct tm* ti) {
  float secAngle  = (ti->tm_sec * 6.0f - 90.0f) * DEG_TO_RAD;
  float minAngle  = ((ti->tm_min + ti->tm_sec / 60.0f) * 6.0f - 90.0f) * DEG_TO_RAD;
  float hourAngle = (((ti->tm_hour % 12) + ti->tm_min / 60.0f) * 30.0f - 90.0f) * DEG_TO_RAD;

  if (handsDrawn) {
    drawThickLine(CX, CY, prevHx, prevHy, 5, COL_BG);
    drawThickLine(CX, CY, prevMx, prevMy, 3, COL_BG);
    tft.drawLine(prevSbx, prevSby, prevSx, prevSy, COL_BG);
  }
  if (ti->tm_mday != lastMday || handsDrawn) {
    drawDateBadge(ti);
    lastMday = ti->tm_mday;
  }

  int hx = CX + (int)roundf(cosf(hourAngle) * 52);
  int hy = CY + (int)roundf(sinf(hourAngle) * 52);
  int mx = CX + (int)roundf(cosf(minAngle) * 78);
  int my = CY + (int)roundf(sinf(minAngle) * 78);
  int sx  = CX + (int)roundf(cosf(secAngle) * 90);
  int sy  = CY + (int)roundf(sinf(secAngle) * 90);
  int sbx = CX - (int)roundf(cosf(secAngle) * 18);
  int sby = CY - (int)roundf(sinf(secAngle) * 18);

  drawThickLine(CX, CY, hx, hy, 5, COL_HOUR);
  drawThickLine(CX, CY, mx, my, 3, COL_MIN);
  tft.drawLine(sbx, sby, sx, sy, COL_SEC);
  tft.fillCircle(CX, CY, 5, COL_CENTER);
  tft.fillCircle(CX, CY, 2, COL_BG);

  prevHx = hx; prevHy = hy;
  prevMx = mx; prevMy = my;
  prevSx = sx; prevSy = sy;
  prevSbx = sbx; prevSby = sby;
  handsDrawn = true;
}

static void setMood(const String& mood, const String& text, bool updateText) {
  String m = mood;
  m.toLowerCase();
  if (m.length() > 0) {
    currentMood = m;
    lookOffsetX = 0;
    if (m == "clock") { dialDrawn = false; lastSec = -1; }
    else if (m == "weather") { fetchWeather(); needsRedraw = true; }
    else { needsRedraw = true; }
    saveSettings();
  }
  if (updateText) {
    currentText = text;
    if (currentMood != "clock") needsRedraw = true;
  }
}

static String moodJson() {
  String ip = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String safeText = currentText;
  safeText.replace("\\", "\\\\");
  safeText.replace("\"", "\\\"");
  String safeLabel = pomoLabel;
  safeLabel.replace("\\", "\\\\");
  safeLabel.replace("\"", "\\\"");
  String wt = isnan(weatherTemp) ? "null" : String(weatherTemp, 1);
  String ww = isnan(weatherWind) ? "null" : String(weatherWind, 0);
  String out = "{\"mood\":\"" + currentMood + "\",\"text\":\"" + safeText + "\",\"ip\":\"" + ip +
               "\",\"theme\":\"" + String(cfg.theme) + "\",\"brightness\":" + String(cfg.brightness) +
               ",\"autoDim\":" + String(cfg.autoDim) + ",\"autoIdle\":" + String(cfg.autoIdle) +
               ",\"pomoRunning\":" + String(pomoRunning ? "true" : "false") +
               ",\"pomoRemain\":" + String(pomoRemainSecs) +
               ",\"pomoTotal\":" + String(pomoTotalSecs) +
               ",\"pomoLabel\":\"" + safeLabel + "\"" +
               ",\"weatherTemp\":" + wt + ",\"weatherWind\":" + ww + ",\"weatherCode\":" + String(weatherCode) +
               ",\"weatherLabel\":\"" + String(weatherLabel(weatherCode)) + "\"" +
               ",\"cpu\":" + String(statCpu) + ",\"ram\":" + String(statRam) + ",\"temp\":" + String(statTemp) + "}";
  return out;
}

static void setupWebServer() {
  httpUpdater.setup(&server, "/update");

  server.on("/api/moods", HTTP_GET, []() {
    String json = F("{\"moods\":[\"happy\",\"love\",\"normal\",\"wink\",\"thinking\",\"surprised\",\"sleepy\",\"sad\",\"angry\",\"clock\",\"digital\",\"pomodoro\",\"weather\",\"stats\"],"
                    "\"themes\":[\"cyan\",\"green\",\"amber\",\"pink\",\"white\"],"
                    "\"current\":\"");
    json += currentMood;
    json += F("\",\"endpoints\":[\"/api/mood?set=<mood>&text=<msg>\",\"/api/settings?theme=<t>&brightness=10-255&autoDim=0|1&autoIdle=0|1\",\"/api/timer?action=start|pause|reset&mins=25\",\"/api/stats?cpu=42&ram=60&temp=55\",\"/api/notify?text=Hello&secs=10\"]}");
    server.send(200, "application/json", json);
  });

  server.on("/api/mood", HTTP_ANY, []() {
    if (server.hasArg("set") || server.hasArg("mood") || server.hasArg("text")) {
      String m = server.hasArg("set") ? server.arg("set") : server.arg("mood");
      setMood(m, server.arg("text"), server.hasArg("text"));
    }
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/settings", HTTP_ANY, []() {
    if (server.hasArg("theme")) applyTheme(server.arg("theme"));
    if (server.hasArg("brightness")) cfg.brightness = constrain(server.arg("brightness").toInt(), 10, 255);
    if (server.hasArg("autoDim")) cfg.autoDim = server.arg("autoDim").toInt() ? 1 : 0;
    if (server.hasArg("autoIdle")) cfg.autoIdle = server.arg("autoIdle").toInt() ? 1 : 0;
    applyBrightness();
    saveSettings();
    needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/timer", HTTP_ANY, []() {
    if (server.hasArg("mins")) {
      pomoTotalSecs = constrain(server.arg("mins").toInt(), 1, 180) * 60;
      pomoRemainSecs = pomoTotalSecs;
    }
    if (server.hasArg("label")) {
      pomoLabel = server.arg("label");
      pomoLabel.trim();
      if (pomoLabel.length() == 0) pomoLabel = "FOCUS";
    }
    String act = server.arg("action");
    if (act == "start") { pomoRunning = true; pomoLastTickMs = millis(); currentMood = "pomodoro"; }
    else if (act == "pause") { pomoRunning = false; }
    else if (act == "reset") { pomoRunning = false; pomoRemainSecs = pomoTotalSecs; }
    needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/stats", HTTP_ANY, []() {
    if (server.hasArg("cpu"))  statCpu  = constrain(server.arg("cpu").toInt(), 0, 100);
    if (server.hasArg("ram"))  statRam  = constrain(server.arg("ram").toInt(), 0, 100);
    if (server.hasArg("temp")) statTemp = constrain(server.arg("temp").toInt(), 0, 120);
    if (currentMood == "stats") needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/notify", HTTP_ANY, []() {
    String t = server.arg("text");
    int secs = server.hasArg("secs") ? constrain(server.arg("secs").toInt(), 2, 60) : 10;
    if (t.length() > 0) {
      if (!notifyActive) prevMood = currentMood;
      notifyText = t;
      notifyUntilMs = millis() + (unsigned long)secs * 1000UL;
      notifyActive = true;
      drawNotificationBanner();
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  // Web UI
  server.on("/", HTTP_GET, []() {
    String ip = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    String html = F(
      "<!DOCTYPE html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>SmallTV Desk Pet v3.0</title>"
      "<style>"
      "body{font-family:system-ui,sans-serif;background:#0f1115;color:#eee;padding:16px;max-width:480px;margin:auto;}"
      "h1{margin:0 0 4px;font-size:21px;}"
      ".card{background:#191d24;padding:13px;border-radius:12px;margin-top:12px;}"
      ".grid{display:grid;grid-template-columns:repeat(2,1fr);gap:7px;margin-top:8px;}"
      ".row{display:flex;gap:7px;flex-wrap:wrap;margin-top:8px;align-items:center;}"
      "button{padding:10px;border:0;border-radius:8px;background:#262c36;color:#fff;font-size:14px;cursor:pointer;}"
      "button:hover{background:#00bcd4;color:#000;}"
      "button.primary{background:#00acc1;color:#000;font-weight:600;width:100%;margin-top:7px;}"
      ".dot{width:28px;height:28px;border-radius:50%;padding:0;border:2px solid #fff3;}"
      "a.btn{display:block;text-align:center;padding:10px;background:#d32f2f;color:#fff;text-decoration:none;border-radius:8px;margin-top:12px;}"
      "input[type=text],input[type=password],input:not([type]){width:100%;padding:8px;margin:4px 0;box-sizing:border-box;border-radius:6px;border:1px solid #333;background:#0f1115;color:#fff;}"
      "small{color:#9aa4b2;}"
      ".prevwrap{display:flex;justify-content:center;margin:8px 0 2px;}"
      "canvas{background:#000;border:2px solid #2c3340;border-radius:14px;box-shadow:0 6px 24px rgba(0,0,0,.5);}"
      "</style></head><body>"
      "<h1>SmallTV Desk Pet</h1>"
      "<small>v3.0 &bull; http://smalltv.local/ &bull; IP: "
    );
    html += ip;
    html += F(
      "</small>"
      "<div class='card'><b>Live Preview</b>"
      "<div class='prevwrap'><canvas id='prev' width='240' height='240'></canvas></div>"
      "<div id='st' style='text-align:center;font-size:12px;color:#4dd0e1;margin-top:4px;'></div></div>"
      "<div class='card'><b>Emotions &amp; Modes</b><div class='grid'>"
      "<button onclick=\"setMood('happy')\">&#x1F604; Happy</button>"
      "<button onclick=\"setMood('love')\">&#x1F60D; Love</button>"
      "<button onclick=\"setMood('normal')\">&#x1F642; Normal</button>"
      "<button onclick=\"setMood('wink')\">&#x1F609; Wink</button>"
      "<button onclick=\"setMood('thinking')\">&#x1F914; Thinking</button>"
      "<button onclick=\"setMood('surprised')\">&#x1F632; Surprised</button>"
      "<button onclick=\"setMood('sleepy')\">&#x1F634; Sleepy</button>"
      "<button onclick=\"setMood('sad')\">&#x1F622; Sad</button>"
      "<button onclick=\"setMood('angry')\">&#x1F620; Angry</button>"
      "<button onclick=\"setMood('clock')\">&#x1F552; Analog Clock</button>"
      "<button onclick=\"setMood('digital')\">&#x1F522; Digital Clock</button>"
      "<button onclick=\"setMood('pomodoro')\">&#x23F1; Pomodoro</button>"
      "<button onclick=\"setMood('weather')\">&#x26C5; Weather</button>"
      "<button onclick=\"setMood('stats')\">&#x1F4BB; PC Stats</button>"
      "</div>"
      "<input id='msg' placeholder='Caption (e.g. Done!)'>"
      "<button class='primary' onclick=\"sendMsg()\">Update Caption</button></div>"
      "<div class='card'><b>Pomodoro Timer</b>"
      "<div class='row'><input id='pm' type='number' min='1' max='180' value='25' placeholder='Mins' style='width:80px;flex:none'>"
      "<input id='pl' placeholder='Label (e.g. Deep Work)' style='flex:1'></div>"
      "<button class='primary' onclick=\"customTimer()\">&#x25B6; Start Custom</button>"
      "<div class='grid' style='margin-top:7px'>"
      "<button onclick=\"timer('pause')\">&#x23F8; Pause</button>"
      "<button onclick=\"timer('reset')\">&#x21BA; Reset</button>"
      "<button onclick=\"fetch('/api/timer?action=start&mins=25&label=FOCUS').then(sync)\">Focus 25m</button>"
      "<button onclick=\"fetch('/api/timer?action=start&mins=5&label=BREAK').then(sync)\">&#x2615; Break 5m</button>"
      "</div></div>"
      "<div class='card'><b>Notification Banner</b>"
      "<input id='ntf' placeholder='e.g. Meeting in 5m!'>"
      "<button class='primary' onclick=\"sendNtf()\">Flash Notice (10s)</button></div>"
      "<div class='card'><b>Display Settings</b>"
      "<div class='row'><small>Eye Color:</small>"
      "<button class='dot' style='background:#0ff' onclick=\"cfgSet('theme=cyan')\"></button>"
      "<button class='dot' style='background:#0f0' onclick=\"cfgSet('theme=green')\"></button>"
      "<button class='dot' style='background:#fa0' onclick=\"cfgSet('theme=amber')\"></button>"
      "<button class='dot' style='background:#f0f' onclick=\"cfgSet('theme=pink')\"></button>"
      "<button class='dot' style='background:#fff' onclick=\"cfgSet('theme=white')\"></button></div>"
      "<div class='row'><small>Brightness:</small><input id='br' type='range' min='15' max='255' value='220' style='flex:1' onchange=\"cfgSet('brightness='+this.value)\"></div>"
      "<div class='row'>"
      "<label><input id='ad' type='checkbox' onchange=\"cfgSet('autoDim='+(this.checked?1:0))\"> Night Auto-Dim</label>"
      "<label><input id='ai' type='checkbox' onchange=\"cfgSet('autoIdle='+(this.checked?1:0))\"> Auto-Idle</label>"
      "</div></div>"
      "<div class='card'><b>Wi-Fi Setup</b>"
      "<form method='POST' action='/wifi'>"
      "<input name='ssid' placeholder='Wi-Fi SSID' required>"
      "<input name='pass' type='password' placeholder='Password'>"
      "<button class='primary' type='submit'>Save &amp; Reboot</button>"
      "</form></div>"
      "<a class='btn' href='/update'>OTA Firmware Update (/update)</a>"
      "<script>"
      "const TM={cyan:'#00ffff',green:'#00ff00',amber:'#ffaa00',pink:'#ff00ff',white:'#ffffff'};"
      "let S={mood:'happy',text:'',theme:'cyan',pomoRemain:1500,cpu:0,ram:0,temp:0},ph=0;"
      "const ctx=document.getElementById('prev').getContext('2d');"
      "function heart(x,y,r,c){ctx.fillStyle=c;ctx.beginPath();ctx.arc(x-r/2,y-r/3,r/2+1,0,6.28);ctx.arc(x+r/2,y-r/3,r/2+1,0,6.28);ctx.fill();ctx.beginPath();ctx.moveTo(x-r-1,y-r/6);ctx.lineTo(x+r+1,y-r/6);ctx.lineTo(x,y+r);ctx.closePath();ctx.fill();}"
      "function rr(x,y,w,h,r,c){ctx.fillStyle=c;ctx.beginPath();ctx.roundRect(x,y,w,h,r);ctx.fill();}"
      "function aU(cx,cy,w,h,c){ctx.strokeStyle=c;ctx.lineWidth=6;ctx.lineCap='round';ctx.beginPath();ctx.moveTo(cx-w,cy);ctx.quadraticCurveTo(cx,cy-h*1.8,cx+w,cy);ctx.stroke();}"
      "function aD(cx,cy,w,h,c){ctx.strokeStyle=c;ctx.lineWidth=5;ctx.lineCap='round';ctx.beginPath();ctx.moveTo(cx-w,cy);ctx.quadraticCurveTo(cx,cy+h*1.6,cx+w,cy);ctx.stroke();}"
      "function draw(){"
      "ctx.fillStyle='#000';ctx.fillRect(0,0,240,240);"
      "const now=new Date(),ec=TM[S.theme]||'#0ff',p2=n=>String(n).padStart(2,'0');"
      "if(S.mood==='clock'){ctx.strokeStyle='#777';ctx.lineWidth=2;ctx.beginPath();ctx.arc(120,120,112,0,6.28);ctx.stroke();"
      "const s=now.getSeconds(),m=now.getMinutes()+s/60,h=(now.getHours()%12)+m/60;"
      "const hd=(d,l,w,c)=>{const a=(d-90)*Math.PI/180;ctx.strokeStyle=c;ctx.lineWidth=w;ctx.beginPath();ctx.moveTo(120,120);ctx.lineTo(120+Math.cos(a)*l,120+Math.sin(a)*l);ctx.stroke();};"
      "hd(h*30,52,5,'#fff');hd(m*6,78,3,'#e0f2fe');hd(s*6,90,2,'#ff3b30');return;}"
      "if(S.mood==='digital'){ctx.fillStyle=ec;ctx.font='bold 56px monospace';ctx.textAlign='center';ctx.fillText(p2(now.getHours())+':'+p2(now.getMinutes()),120,118);ctx.fillStyle='#9aa4b2';ctx.font='22px monospace';ctx.fillText(':'+p2(now.getSeconds()),175,152);return;}"
      "if(S.mood==='pomodoro'){const tot=S.pomoTotal||1500;ctx.strokeStyle='#222';ctx.lineWidth=6;ctx.beginPath();ctx.arc(120,120,96,0,6.28);ctx.stroke();ctx.strokeStyle=ec;ctx.beginPath();ctx.arc(120,120,96,-1.57,-1.57+(S.pomoRemain/tot)*6.28);ctx.stroke();ctx.fillStyle='#fff';ctx.font='bold 38px monospace';ctx.textAlign='center';ctx.fillText(p2(Math.floor(S.pomoRemain/60))+':'+p2(S.pomoRemain%60),120,122);ctx.fillStyle=S.pomoRunning?'#0f0':'#fa0';ctx.font='bold 16px monospace';ctx.fillText((S.pomoLabel||'FOCUS').slice(0,12),120,154);return;}"
      "if(S.mood==='stats'){ctx.fillStyle=ec;ctx.font='bold 18px monospace';ctx.textAlign='center';ctx.fillText('PC MONITOR',120,28);ctx.fillStyle='#fff';ctx.textAlign='left';ctx.font='16px monospace';ctx.fillText('CPU '+S.cpu+'%',18,70);rr(18,78,204,14,5,'#222');rr(18,78,S.cpu*2.04,14,5,ec);ctx.fillText('RAM '+S.ram+'%',18,124);rr(18,132,204,14,5,'#222');rr(18,132,S.ram*2.04,14,5,'#0f0');ctx.fillText('TEMP '+S.temp+'C',18,178);rr(18,186,204,14,5,'#222');rr(18,186,Math.min(100,S.temp)*2.04,14,5,'#fa0');return;}"
      "if(S.mood==='weather'){if(S.weatherCode===0){ctx.fillStyle='#fa0';ctx.beginPath();ctx.arc(120,68,22,0,6.28);ctx.fill();}else{ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(104,72,16,0,6.28);ctx.arc(126,66,20,0,6.28);ctx.arc(144,74,14,0,6.28);ctx.fill();ctx.fillRect(102,74,44,14);}ctx.fillStyle=ec;ctx.font='bold 38px monospace';ctx.textAlign='center';ctx.fillText(S.weatherTemp!=null?S.weatherTemp.toFixed(1)+'C':'--.-C',120,144);ctx.fillStyle='#fff';ctx.font='bold 18px monospace';ctx.fillText(S.weatherLabel||'Unknown',120,176);if(S.weatherWind!=null){ctx.fillStyle='#9aa4b2';ctx.font='13px monospace';ctx.fillText('Wind: '+S.weatherWind+' km/h',120,198);}return;}"
      "const lx=74,rx=166,ey=104;"
      "if(S.mood==='happy'){aU(lx,ey+8,24,18,ec);aU(rx,ey+8,24,18,ec);ctx.fillStyle='#f7a';ctx.beginPath();ctx.arc(42,136,12,0,6.28);ctx.arc(198,136,12,0,6.28);ctx.fill();aD(120,140,18,10,ec);}"
      "else if(S.mood==='love'){const p=ph%2?23:19;heart(lx,ey,p,'#f0f');heart(rx,ey,p,'#f0f');aD(120,142,16,8,'#f0f');}"
      "else if(S.mood==='sad'){rr(lx-24,ey-14,48,34,14,ec);rr(rx-24,ey-14,48,34,14,ec);ctx.fillStyle='#3bf';ctx.beginPath();ctx.arc(rx+18,ey+26+(ph%3)*10,5,0,6.28);ctx.fill();aU(120,164,20,10,ec);}"
      "else if(S.mood==='angry'){rr(lx-26,ey-14,52,34,10,'#f30');rr(rx-26,ey-14,52,34,10,'#f30');rr(98,152,44,6,3,'#f30');}"
      "else if(S.mood==='sleepy'){rr(lx-26,ey+2,52,10,5,'#a8f');rr(rx-26,ey+2,52,10,5,'#a8f');ctx.fillStyle='#a8f';ctx.font='bold 22px monospace';ctx.fillText('Z',186,46-(ph%3)*6);}"
      "else if(S.mood==='surprised'){ctx.fillStyle=ec;ctx.beginPath();ctx.arc(lx,ey,28,0,6.28);ctx.arc(rx,ey,28,0,6.28);ctx.fill();ctx.fillStyle='#000';ctx.beginPath();ctx.arc(lx,ey,11,0,6.28);ctx.arc(rx,ey,11,0,6.28);ctx.fill();}"
      "else if(S.mood==='thinking'){rr(lx-22,ey-24,44,48,16,ec);rr(rx-22,ey-24,44,48,16,ec);ctx.fillStyle='#000';ctx.beginPath();ctx.arc(lx+6,ey-6,9,0,6.28);ctx.arc(rx+6,ey-6,9,0,6.28);ctx.fill();}"
      "else if(S.mood==='wink'){rr(lx-24,ey-26,48,54,18,ec);aU(rx,ey+8,24,16,ec);aD(120,144,18,10,ec);}"
      "else{rr(lx-24,ey-28,48,56,18,ec);rr(rx-24,ey-28,48,56,18,ec);ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(lx-7,ey-12,7,0,6.28);ctx.arc(rx-7,ey-12,7,0,6.28);ctx.fill();aD(120,148,14,7,ec);}"
      "if(S.text){ctx.fillStyle='#fff';ctx.font='bold 16px monospace';ctx.textAlign='center';ctx.fillText(S.text.slice(0,18),120,206);}"
      "const D=['Sun','Mon','Tue','Wed','Thu','Fri','Sat'],M=['Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'];"
      "ctx.fillStyle='#9aa4b2';ctx.font='12px monospace';ctx.textAlign='center';ctx.fillText(D[now.getDay()]+' '+p2(now.getDate())+' '+M[now.getMonth()]+'  '+p2(now.getHours())+':'+p2(now.getMinutes())+':'+p2(now.getSeconds()),120,232);}"
      "function sync(){fetch('/api/mood').then(r=>r.json()).then(d=>{S=d;document.getElementById('br').value=d.brightness;document.getElementById('ad').checked=!!d.autoDim;document.getElementById('ai').checked=!!d.autoIdle;document.getElementById('st').innerText='Mode: '+d.mood+' | Color: '+d.theme;draw();});}"
      "function setMood(m){const t=document.getElementById('msg').value;fetch('/api/mood?set='+encodeURIComponent(m)+'&text='+encodeURIComponent(t)).then(()=>sync());}"
      "function sendMsg(){const t=document.getElementById('msg').value;fetch('/api/mood?text='+encodeURIComponent(t)).then(()=>sync());}"
      "function cfgSet(q){fetch('/api/settings?'+q).then(()=>sync());}"
      "function timer(a){fetch('/api/timer?action='+a).then(()=>sync());}"
      "function customTimer(){const m=document.getElementById('pm').value||25,l=document.getElementById('pl').value||'FOCUS';fetch('/api/timer?action=start&mins='+encodeURIComponent(m)+'&label='+encodeURIComponent(l)).then(()=>sync());}"
      "function sendNtf(){const t=document.getElementById('ntf').value;if(t)fetch('/api/notify?text='+encodeURIComponent(t)+'&secs=10');}"
      "sync();setInterval(()=>{ph++;draw();},600);setInterval(sync,2500);"
      "</script></body></html>"
    );
    server.send(200, "text/html", html);
  });

  server.on("/wifi", HTTP_POST, []() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.length() > 0) {
      server.send(200, "text/html", "<html><body style='background:#111;color:#eee;font-family:sans-serif;padding:24px;'>"
                                    "<h2>Saved!</h2><p>Connecting to <b>" + ssid + "</b> and rebooting...</p></body></html>");
      WiFi.persistent(true);
      WiFi.mode(WIFI_STA);
      WiFi.begin(ssid.c_str(), pass.c_str());
      delay(800);
      ESP.restart();
    } else {
      server.send(400, "text/plain", "SSID required");
    }
  });

  server.begin();
}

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
  server.handleClient();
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
