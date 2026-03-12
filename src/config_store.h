#pragma once
#include <Arduino.h>

#define CONFIG_MAGIC   0xBEEF
#define CONFIG_VERSION 10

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
    uint16_t bmsPollInterval;   // BMS poll rate in ms  (default 5000)
    bool     mqttEnabled;       // explicit on/off toggle
    uint16_t mqttPort;          // broker port           (default 1883)
    uint16_t mqttInterval;      // publish interval in s (default 30)
    uint16_t displayTimeout;      // publish interval in s (default 30)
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
uint16_t    configGetBmsPollInterval();
bool        configGetMqttEnabled();
uint16_t    configGetMqttPort();
uint16_t    configGetMqttInterval();
uint16_t    configGetDisplayTimeout();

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
void configSetBmsPollInterval(uint16_t v);
void configSetMqttEnabled    (bool v);
void configSetMqttPort       (uint16_t v);
void configSetMqttInterval   (uint16_t v);
void configSetDisplayTimeout (uint16_t v);