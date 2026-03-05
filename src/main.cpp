#include <Arduino.h>
#include "jbd_bms.h"
#include "config_store.h"
#include "wifi_manager.h"
#include "battery_estimator.h"
#include "soc_limiter.h"
#include "web_server.h"
#include "watchdog.h"

void setup() {
    Serial.begin(115200);
    Serial.println("[MAIN] Booting...");
    
    // Config must be loaded before any module that depends on it
    configInit();
    configPrint();

    watchdogInit();   // start HW watchdog early so hangs during init are caught

    wifiInit();

    bmsInit(configGetBmsDeviceName(), 5000);   // device name fragment, poll interval ms
    batEstInit();         // uses default tau = BAT_EST_TAU_S (30 s)
    socLimiterInit();
    webServerInit();
}

void loop() {
    watchdogTask();   // feed HW WDT + check BMS timeout — must be first
    wifiTask();   // non-blocking WiFi state machine
    bmsTask();   // non-blocking – drives all BMS BLE logic
    batEstTask();   // non-blocking, recalculates every BAT_EST_UPDATE_INTERVAL_MS
    socLimiterTask();   // evaluates every SOC_LIMITER_CHECK_INTERVAL_MS
    webServerTask();   // non-blocking handleClient()

    // ── Example: consume BMS data from another module ────────────────────────
    static uint32_t lastPrint = 0;
    if (millis() - lastPrint >= 6000) {
        Serial.printf("[MAIN] BMS State: %d\n", bmsGetState());
        wifiPrint();
        batEstPrint();
        socLimiterPrint();
        watchdogPrint();
        lastPrint = millis();
        
        if (bmsIsDataValid()) {
            Serial.printf("[MAIN] %.2fV  %.2fA  SOC=%d%%  T=%.1fC  Cell1=%dmV\n",
                        bmsGetVoltage(),
                        bmsGetCurrent(),
                        bmsGetSOC(),
                        bmsGetTemperature(0),
                        bmsGetCellVoltage(0));
        }
    }

    static uint32_t lastDemo = 0;

    // Example: after 15 s connected and data valid, toggle FETs as a demo
    // if (bmsIsDataValid() && millis() - lastDemo >= 15000) {
    //     lastDemo = millis();

    //     static uint8_t step = 0;
    //     switch (step++ % 4) {
    //         case 0:
    //             Serial.println("[MAIN] Demo: both FETs ON");
    //             bmsSetFets(true, true);
    //             break;
    //         case 1:
    //             Serial.println("[MAIN] Demo: charge FET OFF");
    //             bmsSetChargeFet(false);
    //             break;
    //         case 2:
    //             Serial.println("[MAIN] Demo: discharge FET OFF (charge ON)");
    //             bmsSetDischargeFet(false);
    //             break;
    //         case 3:
    //             Serial.println("[MAIN] Demo: both FETs OFF");
    //             bmsSetFets(false, false);
    //             break;
    //     }
    // }

}
