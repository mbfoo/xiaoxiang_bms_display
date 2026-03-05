#pragma once
#include <Arduino.h>

// ─── AP credentials (override in build flags if needed) ───────────────────────
#ifndef WIFI_AP_SSID
  #define WIFI_AP_SSID      "***REMOVED***-ap"
#endif
#ifndef WIFI_AP_PASSWORD
  #define WIFI_AP_PASSWORD  "***REMOVED***"     // min 8 chars; set "" for open AP
#endif
#ifndef WIFI_AP_IP
  #define WIFI_AP_IP        "192.168.4.1"
#endif

// ─── Timing constants ─────────────────────────────────────────────────────────
#define WIFI_STA_CONNECT_TIMEOUT_MS   15000   // give up STA connect after 15 s
#define WIFI_AP_SCAN_INTERVAL_MS     300000   // rescan every 5 min
#define WIFI_SCAN_TIMEOUT_MS          10000   // abort stuck scan after 10 s
#define WIFI_STA_MONITOR_INTERVAL_MS   5000   // check STA link health every 5 s

// ─── Connection state ─────────────────────────────────────────────────────────
enum class WifiState {
    IDLE,            // not yet initialised
    STA_CONNECTING,  // attempting connection to configured SSID
    STA_CONNECTED,   // fully connected, IP assigned
    AP_STARTING,     // opening access point
    AP_ACTIVE,       // AP running, waiting for periodic scan timer
    AP_SCANNING,     // AP closed/suspended, async scan running
    AP_STA_FOUND,    // target SSID spotted, attempting STA connection
};

// ─── Init / task ──────────────────────────────────────────────────────────────

/**
 * Call once from setup().
 * Reads SSID + password from config_store and attempts STA connection.
 */
void wifiInit();

/**
 * Call every iteration of loop(). Fully non-blocking.
 */
void wifiTask();

// ─── API ──────────────────────────────────────────────────────────────────────

WifiState   wifiGetState();
bool        wifiIsStaConnected();   // true when STA has an IP
bool        wifiIsApActive();       // true when soft-AP is up
uint8_t     wifiApClientCount();    // number of devices connected to the AP
String      wifiGetStaIp();
String      wifiGetApIp();
int8_t      wifiGetRssi();          // dBm, 0 if not connected
String      wifiGetSsid();          // currently connected STA SSID

/** Force an immediate reconnect attempt (e.g. after config change). */
void wifiReconnect();

/** Debug: print current state and IP info to Serial. */
void wifiPrint();
