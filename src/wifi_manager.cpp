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
static uint32_t elapsed() { return millis() - s_stateEnteredMs; }

static void beginConnect() {
    const char* ssid = configGetWifiSsid();
    const char* pass = configGetWifiPassword();
    Serial.printf("[WIFI] Connecting to %s (attempt %d)...\n", ssid, s_retryCount + 1);
    WiFi.disconnect(false);
    WiFi.begin(ssid, pass);
    enterState(WifiState::CONNECTING);
}

// ─────────────────────────────────────────────────────────────────────────────
// wifiInit  — cold-boot only, WiFi driver not yet started
// ─────────────────────────────────────────────────────────────────────────────
void wifiInit() {
    WiFi.setAutoReconnect(false);
    WiFi.persistent(false);

    if (configGetApEnabled()) {
        // Start AP — mode must be set BEFORE softAP()
        WiFi.mode(WIFI_AP);
        delay(100);
        WiFi.softAP(configGetApSsid(), configGetApPassword());
        enterState(WifiState::AP);
        Serial.printf("[WIFI] AP mode active  SSID=%s  IP=%s\n",
            configGetApSsid(), WiFi.softAPIP().toString().c_str());
    } else {
        WiFi.mode(WIFI_STA);
        delay(100);
        Serial.printf("[WIFI] STA mode  SSID=%s\n", configGetWifiSsid());
        s_retryCount = 0;
        beginConnect();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// wifiApplyConfig  — runtime switch (called from web UI save)
//                    WiFi driver is already running here, so
//                    disconnect calls are safe.
// ─────────────────────────────────────────────────────────────────────────────
void wifiApplyConfig() {
    if (configGetApEnabled()) {
        WiFi.disconnect(true);
        delay(50);
        WiFi.mode(WIFI_AP);
        delay(50);
        WiFi.softAP(configGetApSsid(), configGetApPassword());
        enterState(WifiState::AP);
        Serial.printf("[WIFI] Switched to AP  SSID=%s  IP=%s\n",
            configGetApSsid(), WiFi.softAPIP().toString().c_str());
    } else {
        WiFi.softAPdisconnect(true);
        delay(50);
        WiFi.mode(WIFI_STA);
        delay(100);
        s_retryCount = 0;
        beginConnect();
        Serial.printf("[WIFI] Switched to STA  SSID=%s\n", configGetWifiSsid());
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// wifiTask
// ─────────────────────────────────────────────────────────────────────────────
void wifiTask() {
    uint32_t now = millis();
    switch (s_state) {

    case WifiState::AP:
        return;   // softAP runs autonomously, nothing to poll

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
        if (status == WL_CONNECT_FAILED  ||
            status == WL_NO_SSID_AVAIL   ||
            elapsed() > WIFI_CONNECT_TIMEOUT_MS) {
            s_retryCount++;
            Serial.printf("[WIFI] Connect failed (status=%d) retry %d in %lu s\n",
                status, s_retryCount, WIFI_RETRY_INTERVAL_MS / 1000UL);
            WiFi.disconnect(false);
            enterState(WifiState::WAITING_RETRY);
        }
        break;
    }

    case WifiState::CONNECTED:
        if (now - s_lastMonitorMs > WIFI_MONITOR_INTERVAL_MS) {
            s_lastMonitorMs = now;
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("[WIFI] Link lost — reconnecting...");
                s_retryCount = 0;
                beginConnect();
            }
        }
        break;

    case WifiState::WAITING_RETRY:
        if (elapsed() > WIFI_RETRY_INTERVAL_MS) beginConnect();
        break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// API
// ─────────────────────────────────────────────────────────────────────────────
WifiState wifiGetState()    { return s_state; }
bool      wifiIsConnected() { return s_state == WifiState::CONNECTED; }
bool      wifiIsAp()        { return s_state == WifiState::AP; }

String wifiGetIp()   { return wifiIsConnected() ? WiFi.localIP().toString()  : String("--"); }
String wifiGetApIp() { return wifiIsAp()        ? WiFi.softAPIP().toString() : String("--"); }
String wifiGetSsid() { return wifiIsConnected() ? WiFi.SSID()               : String("--"); }

int8_t   wifiGetRssi()   { return wifiIsConnected() ? (int8_t)WiFi.RSSI() : 0; }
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
    static const char* str[] = {"IDLE","CONNECTING","CONNECTED","WAITING_RETRY","AP"};
    Serial.println("─── WIFI ───");
    Serial.printf("  State:   %s\n", str[(int)s_state]);
    Serial.printf("  SSID:    %s\n", wifiGetSsid().c_str());
    Serial.printf("  IP:      %s\n", wifiGetIp().c_str());
    Serial.printf("  RSSI:    %d dBm\n", wifiGetRssi());
    Serial.printf("  Uptime:  %lu s\n", wifiGetUptime());
    Serial.printf("  Retries: %d\n", s_retryCount);
    if (wifiIsAp())
        Serial.printf("  AP IP:   %s\n", wifiGetApIp().c_str());
    Serial.println();
}
