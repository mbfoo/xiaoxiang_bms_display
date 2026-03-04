#include <Arduino.h>
#include "Watchdog.h"
#include <esp_task_wdt.h>

// Initialize hardware watchdog with timeout in milliseconds
void watchdogInit(unsigned long timeout_ms) {
  // Configure the watchdog with the specified timeout
  // ESP32 uses the Task WDT which operates at approximately 0.5 second resolution
  unsigned long timeout_seconds = (timeout_ms + 999) / 1000;  // Round up to next second
  
  // Disable default watchdog
  esp_task_wdt_deinit();
  
  // Initialize with custom timeout
  esp_task_wdt_config_t config = {
    .timeout_ms = timeout_ms,
    .idle_core_mask = 0,  // Monitor both cores
    .trigger_panic = true  // Trigger panic (reset)
  };
  
  ESP_ERROR_CHECK(esp_task_wdt_init(&config));
  // Subscribe current task to watchdog
  ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
  
  Serial.printf("Watchdog initialized with %lu ms timeout\n", timeout_ms);
}

// Feed/reset the watchdog to prevent timeout
void watchdogFeed() {
  esp_task_wdt_reset();
}

// Manually trigger a watchdog reset
void watchdogReset() {
  Serial.println("Triggering watchdog reset...");
  // Simply stop feeding the watchdog to trigger reset
  esp_task_wdt_deinit();
}
