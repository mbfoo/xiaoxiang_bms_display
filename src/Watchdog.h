#ifndef WATCHDOG_H_
#define WATCHDOG_H_

#include <Arduino.h>

// Watchdog initialization and management
void watchdogInit(unsigned long timeout_ms);
void watchdogFeed();
void watchdogReset();

#endif /* WATCHDOG_H_ */
