#pragma once

#include <Arduino.h>
#include <time.h>

void drawPetFace();
void drawDial();
void drawHands(const struct tm* ti);
void drawDigitalClock();
void drawPomodoro();
void drawStats();
void fetchWeather();
const char* weatherLabel(int code);
void drawWeather();
