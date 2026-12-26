#include "settings.h"
#include "config.h"
#include <EEPROM.h>
#include <time.h>

void applyTheme(const String& t) {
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

void saveSettings() {
  cfg.magic = CFG_MAGIC;
  strncpy(cfg.mood, currentMood.c_str(), sizeof(cfg.mood) - 1);
  cfg.mood[sizeof(cfg.mood) - 1] = '\0';
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

void loadSettings() {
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

void applyBrightness() {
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
