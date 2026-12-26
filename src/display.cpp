#include "display.h"
#include "config.h"
#include <time.h>
#include <math.h>

void drawThickLine(int x0, int y0, int x1, int y1, int thickness, uint16_t color) {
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

void drawHeart(int cx, int cy, int r, uint16_t color) {
  tft.fillCircle(cx - r / 2, cy - r / 3, r / 2 + 1, color);
  tft.fillCircle(cx + r / 2, cy - r / 3, r / 2 + 1, color);
  tft.fillTriangle(cx - r - 1, cy - r / 6, cx + r + 1, cy - r / 6, cx, cy + r, color);
}

void drawHappyArc(int cx, int cy, int w, int h, uint16_t color) {
  for (int t = 0; t < 7; t++) {
    for (int x = -w; x <= w; x++) {
      float nx = (float)x / w;
      int y = (int)(-h * (1.0f - nx * nx));
      tft.drawPixel(cx + x, cy + y + t, color);
    }
  }
}

void drawSadArc(int cx, int cy, int w, int h, uint16_t color) {
  for (int t = 0; t < 5; t++) {
    for (int x = -w; x <= w; x++) {
      float nx = (float)x / w;
      int y = (int)(h * (1.0f - nx * nx));
      tft.drawPixel(cx + x, cy + y + t, color);
    }
  }
}

void drawCaption() {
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

void drawDateTimeBar() {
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

void drawNotificationBanner() {
  tft.fillScreen(0x0210); // deep navy
  tft.drawRoundRect(10, 10, 220, 220, 16, eyeColor);
  tft.drawRoundRect(12, 12, 216, 216, 14, eyeColor);

  tft.setTextColor(eyeColor, 0x0210);
  tft.setTextSize(2);
  tft.setCursor(58, 38);
  tft.print("NOTICE");

  tft.setTextColor(ST77XX_WHITE, 0x0210);
  tft.setTextSize(2);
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
