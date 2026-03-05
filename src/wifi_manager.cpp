#include "wifi_manager.h"
#include "config_store.h"
#include <WiFi.h>

// ─── Internal state ───────────────────────────────────────────────────────────
static WifiState s_state           = WifiState::IDLE;
static uint32_t  s_stateEnteredMs  = 0;
static uint32_t  s_lastScanMs      = 0;
static uint32_t  s_lastMonitorMs   = 0;
static bool      s_apWasUp         = false;   // remember to restore AP after scan

// ─── Helpers ─────────────────────────────────────────────────────────────────
static void enterState(WifiState next) {
    s_state          = next;
    s_stateEnteredMs = millis();
}

static uint32_t elapsed() {
    return millis() - s_stateEnteredMs;
}

// ─── Start STA connection (non-blocking) ─────────────────────────────────────
static void beginStaConnect() {
    const char* ssid = configGetWifiSsid();
    const char* pass = configGetWifiPassword();

    Serial.printf("[WIFI] Connecting to SSID \"%s\"...\n", ssid);
    WiFi.disconnect(false);
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, pass);
    enterState(WifiState::STA_CONNECTING);
}

// ─── Start AP ─────────────────────────────────────────────────────────────────
static void beginAp() {
    Serial.printf("[WIFI] Starting AP  SSID=\"%s\"  IP=%s\n",
                  WIFI_AP_SSID, WIFI_AP_IP);
    WiFi.mode(WIFI_AP);
    IPAddress ip, gw, mask;
    ip.fromString(WIFI_AP_IP);
    gw   = ip;
    mask.fromString("255.255.255.0");
    WiFi.softAPConfig(ip, gw, mask);

    if (strlen(WIFI_AP_PASSWORD) >= 8)
        WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASSWORD);
    else
        WiFi.softAP(WIFI_AP_SSID);   // open AP

    Serial.printf("[WIFI] AP up  IP=%s\n", WiFi.softAPIP().toString().c_str());
    s_lastScanMs = millis();          // reset scan timer from AP start
    enterState(WifiState::AP_ACTIVE);
}

// ─── Start async background scan ─────────────────────────────────────────────
static void beginScan() {
    Serial.println("[WIFI] Starting async network scan...");
    // WIFI_AP_STA keeps AP alive during scan; we switch to it here.
    // AP is only fully stopped if the user specified so (flag s_apWasUp).
    WiFi.mode(WIFI_AP_STA);           // STA scan layer on top of AP
    WiFi.scanNetworks(true /*async*/, false /*show hidden*/);
    enterState(WifiState::AP_SCANNING);
}

// ─── Check if target SSID is in scan results ─────────────────────────────────
static bool targetSsidFound() {
    const char* target = configGetWifiSsid();
    int n = WiFi.scanComplete();
    if (n <= 0) return false;

    for (int i = 0; i < n; i++) {
        if (WiFi.SSID(i) == String(target)) {
            Serial.printf("[WIFI] Target SSID \"%s\" found  RSSI=%d dBm\n",
                          target, WiFi.RSSI(i));
            return true;
        }
    }
    Serial.printf("[WIFI] Target SSID \"%s\" not in scan results (%d networks seen)\n",
                  target, n);
    return false;
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: init / task
// ═══════════════════════════════════════════════════════════════════════════════

void wifiInit() {
    WiFi.setAutoReconnect(false);  // we manage reconnect ourselves
    WiFi.persistent(false);        // don't store credentials in flash

    Serial.printf("[WIFI] Init  target SSID=\"%s\"\n", configGetWifiSsid());
    enterState(WifiState::IDLE);
    beginStaConnect();
}

void wifiTask() {
    uint32_t now = millis();

    switch (s_state) {

    // ── IDLE ──────────────────────────────────────────────────────────────────
    case WifiState::IDLE:
        // wifiInit() transitions away from IDLE immediately
        break;

    // ── STA_CONNECTING ────────────────────────────────────────────────────────
    case WifiState::STA_CONNECTING: {
        wl_status_t status = WiFi.status();

        if (status == WL_CONNECTED) {
            Serial.printf("[WIFI] STA connected  IP=%s  RSSI=%d dBm\n",
                          WiFi.localIP().toString().c_str(), WiFi.RSSI());
            enterState(WifiState::STA_CONNECTED);
            s_lastMonitorMs = now;
            break;
        }

        if (status == WL_CONNECT_FAILED ||
            status == WL_NO_SSID_AVAIL  ||
            elapsed() >= WIFI_STA_CONNECT_TIMEOUT_MS) {
            Serial.printf("[WIFI] STA connect failed (status=%d, elapsed=%lums) – opening AP\n",
                          status, elapsed());
            beginAp();
        }
        break;
    }

    // ── STA_CONNECTED ─────────────────────────────────────────────────────────
    case WifiState::STA_CONNECTED:
        if (now - s_lastMonitorMs >= WIFI_STA_MONITOR_INTERVAL_MS) {
            s_lastMonitorMs = now;
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("[WIFI] STA link lost – reconnecting...");
                beginStaConnect();
            }
        }
        break;

    // ── AP_STARTING ───────────────────────────────────────────────────────────
    case WifiState::AP_STARTING:
        // beginAp() transitions directly to AP_ACTIVE; this state is a hook
        // for future async AP startup if needed.
        beginAp();
        break;

    // ── AP_ACTIVE ─────────────────────────────────────────────────────────────
    case WifiState::AP_ACTIVE:
        if (now - s_lastScanMs >= WIFI_AP_SCAN_INTERVAL_MS) {
            s_lastScanMs = now;

            uint8_t clients = WiFi.softAPgetStationNum();
            if (clients > 0) {
                Serial.printf("[WIFI] Skipping scan – %d client(s) on AP\n", clients);
                break;
            }

            Serial.println("[WIFI] Periodic scan triggered (no AP clients)");
            s_apWasUp = true;
            // Use AP+STA dual mode so AP stays reachable during scan;
            // beginScan() switches to WIFI_AP_STA
            beginScan();
        }
        break;

    // ── AP_SCANNING ───────────────────────────────────────────────────────────
    case WifiState::AP_SCANNING: {
        int scanResult = WiFi.scanComplete();

        if (scanResult == WIFI_SCAN_RUNNING) {
            // Still in progress; check for timeout
            if (elapsed() >= WIFI_SCAN_TIMEOUT_MS) {
                Serial.println("[WIFI] Scan timeout – restoring AP");
                WiFi.scanDelete();
                beginAp();
            }
            break;
        }

        // Scan finished (scanResult >= 0 or WIFI_SCAN_FAILED)
        WiFi.scanDelete();

        if (scanResult < 0) {
            Serial.println("[WIFI] Scan failed – restoring AP");
            beginAp();
            break;
        }

        if (targetSsidFound()) {
            Serial.println("[WIFI] Target found – stopping AP and connecting");
            WiFi.softAPdisconnect(true);
            s_apWasUp = false;
            // Small yield before STA connect
            delay(100);
            beginStaConnect();          // transitions to STA_CONNECTING
        } else {
            Serial.println("[WIFI] Target not found – keeping AP");
            beginAp();
        }
        break;
    }

    // ── AP_STA_FOUND ──────────────────────────────────────────────────────────
    // Reserved for future use (e.g. user confirmation before switching)
    case WifiState::AP_STA_FOUND:
        beginStaConnect();
        break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: API
// ═══════════════════════════════════════════════════════════════════════════════

WifiState wifiGetState()       { return s_state; }
bool      wifiIsStaConnected() { return s_state == WifiState::STA_CONNECTED; }
bool      wifiIsApActive()     { return s_state == WifiState::AP_ACTIVE ||
                                        s_state == WifiState::AP_SCANNING; }
uint8_t   wifiApClientCount()  { return WiFi.softAPgetStationNum(); }
String    wifiGetStaIp()       { return WiFi.localIP().toString(); }
String    wifiGetApIp()        { return WiFi.softAPIP().toString(); }
int8_t    wifiGetRssi()        { return wifiIsStaConnected() ? WiFi.RSSI() : 0; }
String    wifiGetSsid()        { return wifiIsStaConnected() ? WiFi.SSID() : String(""); }

void wifiReconnect() {
    Serial.println("[WIFI] Manual reconnect requested");
    WiFi.softAPdisconnect(true);
    beginStaConnect();
}

void wifiPrint() {
    const char* stateStr[] = {
        "IDLE", "STA_CONNECTING", "STA_CONNECTED",
        "AP_STARTING", "AP_ACTIVE", "AP_SCANNING", "AP_STA_FOUND"
    };
    Serial.println("\n========== WIFI ==========");
    Serial.printf("  State         : %s\n", stateStr[(int)s_state]);
    if (wifiIsStaConnected()) {
        Serial.printf("  STA SSID      : %s\n",  WiFi.SSID().c_str());
        Serial.printf("  STA IP        : %s\n",  wifiGetStaIp().c_str());
        Serial.printf("  RSSI          : %d dBm\n", wifiGetRssi());
    }
    if (wifiIsApActive()) {
        Serial.printf("  AP SSID       : %s\n",  WIFI_AP_SSID);
        Serial.printf("  AP IP         : %s\n",  wifiGetApIp().c_str());
        Serial.printf("  AP clients    : %d\n",  wifiApClientCount());
    }
    Serial.println("===========================\n");
}
