#pragma once
#include <Arduino.h>

#define CONFIG_MAGIC   0xBEEF
#define CONFIG_VERSION 8

struct __attribute__((packed)) ConfigData {
    uint16_t magic;
    uint8_t  version;
    char     wifiSsid[64];
    char     wifiPassword[64];
    char     bmsDeviceName[32];
    char     mqttServer[64];
    char     mqttTopic[64];
    uint8_t  maxChargeSoc;
    bool     socLimitEnabled;
    bool     apEnabled;
    char     apSsid[32];
    char     apPassword[32];
    uint8_t  backlightPct;
    float    estTauSeconds;     // EMA filter time constant (seconds)
};

void configInit();
void configSave();
void configPrint();

const ConfigData& configGet();
const char* configGetWifiSsid();
const char* configGetWifiPassword();
const char* configGetBmsDeviceName();
const char* configGetMqttServer();
const char* configGetMqttTopic();
uint8_t     configGetMaxChargeSoc();
bool        configGetSocLimitEnabled();
bool        configGetApEnabled();
const char* configGetApSsid();
const char* configGetApPassword();
uint8_t     configGetBacklight();
float       configGetEstTau();

void configSetWifiSsid       (const char* v);
void configSetWifiPassword   (const char* v);
void configSetBmsDeviceName  (const char* v);
void configSetMqttServer     (const char* v);
void configSetMqttTopic      (const char* v);
void configSetMaxChargeSoc   (uint8_t v);
void configSetSocLimitEnabled(bool v);
void configSetApEnabled      (bool v);
void configSetApSsid         (const char* v);
void configSetApPassword     (const char* v);
void configSetBacklight      (uint8_t v);
void configSetEstTau         (float tau);
