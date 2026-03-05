#include <Arduino.h>
#include "jbd_bms.h"

void setup() {
    Serial.begin(115200);
    Serial.println("[MAIN] Booting...");

    bmsInit("***REMOVED***", 5000);   // device name fragment, poll interval ms
}

void loop() {
    bmsTask();   // non-blocking – drives all BMS BLE logic

    // ── Example: consume BMS data from another module ────────────────────────
    static uint32_t lastPrint = 0;
    if (millis() - lastPrint >= 6000) {
        Serial.printf("[MAIN] BMS State: %d\n", bmsGetState());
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

}
