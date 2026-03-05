#include "wifi_manager.h"
#include "config_store.h"
#include <WiFi.h>

static WifiState s_state          = WifiState::IDLE;
static uint32_t  s_stateEnteredMs = 0;
static uint32_t  s_lastMonitorMs  = 0;
static uint32_t  s_connectedSince = 0;
static uint8_t   s_retryCount     = 0;

static void enterState(WifiState next) {
    s_state          = next;
    s_stateEnteredMs = millis();
}

static uint32_t elapsed() {
    return millis() - s_stateEnteredMs;
}

// Only call WiFi.begin() here – mode is set once in wifiInit() and never changed
static void beginConnect() {
    const char* ssid = configGetWifiSsid();
    const char* pass = configGetWifiPassword();

    Serial.printf("[WIFI] Connecting to \"%s\"  (attempt #%d)...\n",
                  ssid, s_retryCount + 1);

    WiFi.disconnect(false);   // soft disconnect only – stack stays up
    WiFi.begin(ssid, pass);
    enterState(WifiState::CONNECTING);
}

// ═══════════════════════════════════════════════════════════════════════════════

void wifiInit() {
    WiFi.setAutoReconnect(false);
    WiFi.persistent(false);

    // Initialise the stack exactly once with the correct mode
    WiFi.mode(WIFI_STA);
    delay(100);

    Serial.printf("[WIFI] Init  SSID=\"%s\"\n", configGetWifiSsid());
    s_retryCount = 0;
    beginConnect();
}

void wifiTask() {
    uint32_t now = millis();

    switch (s_state) {

    case WifiState::IDLE:
        beginConnect();
        break;

    case WifiState::CONNECTING: {
        wl_status_t status = WiFi.status();

        if (status == WL_CONNECTED) {
            s_retryCount     = 0;
            s_connectedSince = now;
            s_lastMonitorMs  = now;
            Serial.printf("[WIFI] Connected  IP=%s  RSSI=%d dBm\n",
                          WiFi.localIP().toString().c_str(), WiFi.RSSI());
            enterState(WifiState::CONNECTED);
            break;
        }

        if (status == WL_CONNECT_FAILED ||
            status == WL_NO_SSID_AVAIL  ||
            elapsed() >= WIFI_CONNECT_TIMEOUT_MS) {

            s_retryCount++;
            Serial.printf("[WIFI] Connect failed (status=%d) – retry #%d in %lu s\n",
                          status, s_retryCount, WIFI_RETRY_INTERVAL_MS / 1000UL);
            // Just stop the current attempt; WAITING_RETRY timer will re-call beginConnect()
            WiFi.disconnect(false);
            enterState(WifiState::WAITING_RETRY);
        }
        break;
    }

    case WifiState::CONNECTED:
        if (now - s_lastMonitorMs >= WIFI_MONITOR_INTERVAL_MS) {
            s_lastMonitorMs = now;
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("[WIFI] Link lost – reconnecting...");
                s_retryCount = 0;
                beginConnect();
            }
        }
        break;

    case WifiState::WAITING_RETRY:
        if (elapsed() >= WIFI_RETRY_INTERVAL_MS) {
            beginConnect();
        }
        break;
    }
}

// ─── API ──────────────────────────────────────────────────────────────────────

WifiState wifiGetState()    { return s_state; }
bool      wifiIsConnected() { return s_state == WifiState::CONNECTED; }
String    wifiGetIp()       { return wifiIsConnected() ? WiFi.localIP().toString() : String("--"); }
String    wifiGetSsid()     { return wifiIsConnected() ? WiFi.SSID()               : String("--"); }
int8_t    wifiGetRssi()     { return wifiIsConnected() ? (int8_t)WiFi.RSSI()       : 0; }

uint32_t wifiGetUptime() {
    if (!wifiIsConnected()) return 0;
    return (millis() - s_connectedSince) / 1000;
}

void wifiReconnect() {
    Serial.println("[WIFI] Manual reconnect requested");
    s_retryCount = 0;
    beginConnect();
}

void wifiPrint() {
    const char* stateStr[] = { "IDLE", "CONNECTING", "CONNECTED", "WAITING_RETRY" };
    Serial.println("\n========= WIFI =========");
    Serial.printf("  State      : %s\n",     stateStr[(int)s_state]);
    Serial.printf("  SSID       : %s\n",     wifiGetSsid().c_str());
    Serial.printf("  IP         : %s\n",     wifiGetIp().c_str());
    Serial.printf("  RSSI       : %d dBm\n", wifiGetRssi());
    Serial.printf("  Uptime     : %lu s\n",  wifiGetUptime());
    Serial.printf("  Retries    : %d\n",     s_retryCount);
    Serial.println("========================\n");
}
