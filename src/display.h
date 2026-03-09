#pragma once
#include <Arduino.h>

/** Call once from setup(). Initialises the SPI display. */
void displayInit();

/** Call every loop(). Refreshes the screen content. Non-blocking. */
void displayTask();

/** Force an immediate screen redraw. */
void displayRefresh();
