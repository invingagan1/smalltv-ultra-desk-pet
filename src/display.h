#pragma once

#include <Arduino.h>

void drawThickLine(int x0, int y0, int x1, int y1, int thickness, uint16_t color);
void drawHeart(int cx, int cy, int r, uint16_t color);
void drawHappyArc(int cx, int cy, int w, int h, uint16_t color);
void drawSadArc(int cx, int cy, int w, int h, uint16_t color);
void drawCaption();
void drawDateTimeBar();
void drawNotificationBanner();
