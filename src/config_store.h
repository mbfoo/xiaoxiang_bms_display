#pragma once
#include <Arduino.h>

// ─── Bump this when the ConfigData struct layout changes ──────────────────────
#define CONFIG_VERSION  2

// ─── Field size constants (change here only) ──────────────────────────────────
#define CFG_SSID_LEN        64
#define CFG_PASSWORD_LEN    64
#define CFG_BMS_NAME_LEN    32
#define CFG_MQTT_SERVER_LEN 64
#define CFG_MQTT_TOPIC_LEN  64

// ─── The config payload – only data, no metadata ──────────────────────────────
// To extend: add new fields at the END only, then bump CONFIG_VERSION.
struct ConfigData {
    // ── existing fields (do not reorder) ──────────────────────────────────────
    char wifiSsid      [CFG_SSID_LEN];
    char wifiPassword  [CFG_PASSWORD_LEN];
    char bmsDeviceName [CFG_BMS_NAME_LEN];
    char mqttServer    [CFG_MQTT_SERVER_LEN];
    char mqttTopic     [CFG_MQTT_TOPIC_LEN];

    // ── v2 additions ──────────────────────────────────────────────────────────
    uint8_t maxChargeSoc;       // 0–100 %, default 80
    bool    socLimitEnabled;    // if true, charge FET cut at maxChargeSoc
    // ── add future fields below this line ────────────────────────────────────
};

// ─── Init ─────────────────────────────────────────────────────────────────────

/**
 * Call once from setup().
 * Reads EEPROM; if magic, version, or CRC is invalid the defaults are loaded
 * and immediately written back so EEPROM is always in a consistent state.
 */
void configInit();

// ─── Persist ──────────────────────────────────────────────────────────────────

/** Write current config to EEPROM. Call after any set* function. */
void configSave();

/** Overwrite current config with built-in defaults and save to EEPROM. */
void configResetDefaults();

/** True when the loaded data passed the CRC check (false after a reset). */
bool configIsValid();

// ─── Bulk access ──────────────────────────────────────────────────────────────

/** Returns a const reference to the live config struct. */
const ConfigData& configGet();

/**
 * Overwrites the entire config at once and saves.
 * Useful for a first-time provisioning flow.
 */
void configSet(const ConfigData& data);

// ─── Individual getters ───────────────────────────────────────────────────────

const char* configGetWifiSsid();
const char* configGetWifiPassword();
const char* configGetBmsDeviceName();
const char* configGetMqttServer();
const char* configGetMqttTopic();
uint8_t configGetMaxChargeSoc();
bool    configGetSocLimitEnabled();

// ─── Individual setters (call configSave() after to persist) ─────────────────

void configSetWifiSsid      (const char* value);
void configSetWifiPassword  (const char* value);
void configSetBmsDeviceName (const char* value);
void configSetMqttServer    (const char* value);
void configSetMqttTopic     (const char* value);
void configSetMaxChargeSoc(uint8_t value);      // clamps to 1–100
void configSetSocLimitEnabled(bool enabled);




// ─── Debug ────────────────────────────────────────────────────────────────────

/** Prints all fields to Serial (password is masked). */
void configPrint();
