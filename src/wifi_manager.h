#pragma once
#include <Arduino.h>

// ─── Timing ───────────────────────────────────────────────────────────────────
#ifndef WIFI_CONNECT_TIMEOUT_MS
  #define WIFI_CONNECT_TIMEOUT_MS   15000   // give up and retry after 15 s
#endif
#ifndef WIFI_RETRY_INTERVAL_MS
  #define WIFI_RETRY_INTERVAL_MS    10000   // wait before next attempt
#endif
#ifndef WIFI_MONITOR_INTERVAL_MS
  #define WIFI_MONITOR_INTERVAL_MS   5000   // check link health every 5 s
#endif

// ─── State ────────────────────────────────────────────────────────────────────
enum class WifiState {
    IDLE,
    CONNECTING,
    CONNECTED,
    WAITING_RETRY,    // connection failed, cooling down before next attempt
};

// ─── Init / task ──────────────────────────────────────────────────────────────

/** Call once from setup(). */
void wifiInit();

/** Call every loop(). Non-blocking. */
void wifiTask();

// ─── API ──────────────────────────────────────────────────────────────────────

WifiState   wifiGetState();
bool        wifiIsConnected();
String      wifiGetIp();
String      wifiGetSsid();
int8_t      wifiGetRssi();          // dBm; 0 when not connected
uint32_t    wifiGetUptime();        // seconds connected; 0 when not connected

/** Force an immediate reconnect (e.g. after config change). */
void        wifiReconnect();

/** Print current status to Serial. */
void        wifiPrint();
