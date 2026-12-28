#include "modes.h"
#include "config.h"
#include "display.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <math.h>

static int prevHx = CX, prevHy = CY;
static int prevMx = CX, prevMy = CY;
static int prevSx = CX, prevSy = CY;
static int prevSbx = CX, prevSby = CY;
static bool handsDrawn = false;
static int lastMday = -1;

void drawPetFace() {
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

void drawDial() {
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

void drawHands(const struct tm* ti) {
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

void drawDigitalClock() {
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

void drawPomodoro() {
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

  tft.fillRoundRect(16, y + 20, 208, 12, 5, 0x2104);
  int w = constrain((pct * 208) / 100, 0, 208);
  if (w > 0) tft.fillRoundRect(16, y + 20, w, 12, 5, col);
}

void drawStats() {
  tft.fillScreen(COL_BG);
  tft.setTextColor(eyeColor, COL_BG);
  tft.setTextSize(2);
  tft.setCursor(52, 8);
  tft.print("PC MONITOR");

  drawBar(34,  "CPU",  statCpu,  eyeColor,  "%");
  drawBar(76,  "RAM",  statRam,  COL_GREEN, "%");
  drawBar(118, "TEMP", statTemp, statTemp > 75 ? COL_ANGRY : COL_AMBER, "C");

  // Battery info section (level bar + health & charge limit)
  tft.setTextColor(ST77XX_WHITE, COL_BG);
  tft.setTextSize(2);
  tft.setCursor(16, 160);
  tft.print("BAT");
  char bval[12];
  if (statBatPct >= 0) snprintf(bval, sizeof(bval), "%d%%", statBatPct);
  else strcpy(bval, "--");
  tft.setCursor(165, 160);
  tft.print(bval);

  uint16_t bcol = (statBatPct >= 0 && statBatPct <= 20) ? COL_ANGRY : COL_GREEN;
  tft.fillRoundRect(16, 180, 208, 10, 4, 0x2104);
  if (statBatPct > 0) {
    int bw = constrain((statBatPct * 208) / 100, 0, 208);
    tft.fillRoundRect(16, 180, bw, 10, 4, bcol);
  }

  char hbuf[32];
  String hs = (statBatHealth >= 0) ? (String(statBatHealth) + "%") : "--";
  String ls = (statBatLimit >= 0)  ? (String(statBatLimit) + "%")  : "--";
  snprintf(hbuf, sizeof(hbuf), "Health: %s  Limit: %s", hs.c_str(), ls.c_str());
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextSize(1);
  tft.setCursor((240 - (int)strlen(hbuf) * 6) / 2, 198);
  tft.print(hbuf);

  drawDateTimeBar();
  needsRedraw = false;
}

void fetchWeather() {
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

const char* weatherLabel(int code) {
  if (code == 0) return "Clear";
  if (code <= 3) return "Cloudy";
  if (code <= 49) return "Fog";
  if (code <= 69) return "Rain";
  if (code <= 79) return "Snow";
  if (code <= 99) return "Storm";
  return "Unknown";
}

void drawWeather() {
  tft.fillScreen(COL_BG);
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
