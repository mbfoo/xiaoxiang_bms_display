#pragma once
#include <Arduino.h>

void displayInit();   // call once from setup()
void displayTask();   // call every loop() – non-blocking
void displayRefresh();
