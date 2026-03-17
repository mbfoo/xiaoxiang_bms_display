#include "web_api.h"
#include "config_store.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "soc_limiter.h"
#include "mqtt_client.h"
#include "wifi_manager.h"
#include "battery_estimator.h"
#include <ArduinoJson.h>
#include "history.h"
#include "history_sd.h"
#include "display.h"
#include "lcd_driver.h"

static WebServer* s_srv = nullptr;  // back-pointer set in webApiRegisterRoutes()
static bool s_screenshotPending = false;


// ─── /api/status ─────────────────────────────────────────────────────────────

static void handleApiStatus() {
    DynamicJsonDocument doc(1024);

    doc["uptime_s"]    = millis() / 1000UL;
    doc["free_heap_b"] = ESP.getFreeHeap();
    doc["wifi"]["rssi"]   = wifiGetRssi();
    doc["wifi"]["ip"]     = wifiGetIp();
    doc["wifi"]["uptime"] = wifiGetUptime();

    doc["bms"]["connected"]  = bmsGetState() == BmsState::CONNECTED;
    doc["bms"]["data_valid"] = bmsIsDataValid();
    if (bmsIsDataValid()) {
        const BmsBasicInfo& b = bmsGetData().basic;
        doc["bms"]["voltage_v"]  = b.totalVoltage_V;
        doc["bms"]["current_a"]  = b.current_A;
        doc["bms"]["soc_pct"]    = b.stateOfCharge_pct;
        doc["bms"]["charge_fet"] = (bool)(b.fetStatus & 0x01);
        doc["bms"]["disch_fet"]  = (bool)(b.fetStatus & 0x02);
    }

    doc["mqtt"]["connected"]     = mqttIsConnected();
    doc["mqtt"]["publish_count"] = mqttGetPublishCount();

    doc["soc_limiter"]["enabled"]  = configGetSocLimitEnabled();
    doc["soc_limiter"]["limiting"] = socLimiterIsLimiting();

    String out;
    serializeJson(doc, out);
    s_srv->send(200, "application/json", out);
}

static void handleApiScreenshot() {
    lcdCaptureBegin();
    lv_obj_invalidate(lv_scr_act());

    uint32_t deadline = millis() + 3000;
    while (!lcdCaptureIsDone() && millis() < deadline) {
        lv_task_handler();
        delay(5);
    }

    if (millis() >= deadline) {
        s_srv->send(503, "text/plain", "Capture timeout");
        return;
    }

    s_srv->sendHeader("Location", "/screenshot.bmp");
    s_srv->send(302, "text/plain", "");
}


// ─── /api/config GET ─────────────────────────────────────────────────────────

static void handleApiConfigGet() {
    DynamicJsonDocument doc(1024);

    doc["wifi"]["ssid"]   = configGetWifiSsid();
    doc["wifi"]["apSsid"] = configGetApSsid();

    doc["bms"]["deviceName"]    = configGetBmsDeviceName();
    doc["bms"]["pollInterval"]  = configGetBmsPollInterval();

    doc["mqtt"]["enabled"]  = configGetMqttEnabled();
    doc["mqtt"]["server"]   = configGetMqttServer();
    doc["mqtt"]["port"]     = configGetMqttPort();
    doc["mqtt"]["topic"]    = configGetMqttTopic();
    doc["mqtt"]["interval"] = configGetMqttInterval();

    doc["socLimit"]["enabled"]      = configGetSocLimitEnabled();
    doc["socLimit"]["socLimitMax"]  = configGetMaxChargeSoc();

    doc["estimator"]["tau"] = configGetEstTau();

    doc["display"]["backlight"] = configGetBacklight();
    doc["display"]["timeout"]   = configGetDisplayTimeout();

    String out;
    serializeJson(doc, out);
    s_srv->send(200, "application/json", out);
}

// ─── /api/config/save POST ───────────────────────────────────────────────────

static void handleApiConfigSave() {
    auto arg = [&](const char* n) -> String {
        return s_srv->hasArg(n) ? s_srv->arg(n) : String("");
    };

    // Snapshot for change detection
    String   oldWifiSsid   = configGetWifiSsid();
    String   oldWifiPass   = configGetWifiPassword();
    bool     oldApEnabled  = configGetApEnabled();
    String   oldApSsid     = configGetApSsid();
    String   oldApPass     = configGetApPassword();
    String   oldMqttServer = configGetMqttServer();
    uint16_t oldMqttPort   = configGetMqttPort();
    bool     oldMqttEn     = configGetMqttEnabled();

    // WiFi
    configSetWifiSsid(arg("wifiSsid").c_str());
    String wifiPass = arg("wifiPassword");
    if (wifiPass.length() > 0) configSetWifiPassword(wifiPass.c_str());
    configSetApEnabled(arg("apEnabled") == "1");
    configSetApSsid(arg("apSsid").c_str());
    String apPass = arg("apPassword");
    if (apPass.length() > 0) configSetApPassword(apPass.c_str());

    // BMS
    configSetBmsDeviceName(arg("bmsDeviceName").c_str());
    String pollStr = arg("bmsPollInterval");
    if (pollStr.length() > 0) configSetBmsPollInterval(pollStr.toInt());

    // MQTT
    configSetMqttEnabled(arg("mqttEnabled") == "1");
    configSetMqttServer(arg("mqttServer").c_str());
    String mqttPort = arg("mqttPort");
    if (mqttPort.length() > 0) configSetMqttPort(mqttPort.toInt());
    configSetMqttTopic(arg("mqttTopic").c_str());
    String mqttInterval = arg("mqttInterval");
    if (mqttInterval.length() > 0) configSetMqttInterval(mqttInterval.toInt());

    // SOC limiter
    configSetSocLimitEnabled(arg("socLimitEnabled") == "1");
    String soc = arg("socLimitMax");
    if (soc.length() > 0) configSetMaxChargeSoc((uint8_t)soc.toInt());

    // Estimator
    String tauStr = arg("estTau");
    if (tauStr.length() > 0) {
        float tau = tauStr.toFloat();
        configSetEstTau(tau);
        batEstSetTau(tau);
    }

    // display
    String dto = arg("displayTimeout");
    if (dto.length() > 0) configSetDisplayTimeout((uint16_t)dto.toInt());

    configSave();
    socLimiterApplyConfig();

    bool wifiChanged = (oldWifiSsid  != configGetWifiSsid())    ||
                       (oldWifiPass  != configGetWifiPassword()) ||
                       (oldApEnabled != configGetApEnabled())    ||
                       (oldApSsid    != configGetApSsid())       ||
                       (oldApPass    != configGetApPassword());

    bool mqttChanged = (oldMqttServer != configGetMqttServer()) ||
                       (oldMqttPort   != configGetMqttPort())   ||
                       (oldMqttEn     != configGetMqttEnabled());

    if (wifiChanged) wifiApplyConfig();
    if (mqttChanged) mqttApplyConfig();

    displayApplyConfig();

    s_srv->send(200, "text/plain", "OK");
    Serial.printf("[API] Config saved (wifi=%d mqtt=%d)\n", wifiChanged, mqttChanged);
}

// ─── /api/mqtt/publish POST ──────────────────────────────────────────────────

static void handleApiMqttPublish() {
    mqttPublishNow();
    s_srv->send(200, "text/plain", "OK");
}

// ─── /api/now ────────────────────────────────────────────────────────────────

static void handleApiNow() {
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"now\":%lu}", historyNow());
    s_srv->send(200, "application/json", buf);
}


static String uptimeString() {
    uint32_t sec  = millis() / 1000;
    uint32_t days = sec / 86400; sec %= 86400;
    uint32_t h    = sec / 3600;  sec %= 3600;
    uint32_t m    = sec / 60;    sec %= 60;
    char buf[32];
    snprintf(buf, sizeof(buf), "%lud %02lu:%02lu:%02lu", days, h, m, sec);
    return String(buf);
}

static String formatTime(uint32_t secs) {
    char buf[24];
    batEstFormatTime(secs, buf, sizeof(buf));
    return String(buf);
}

static const char* socLimiterStateStr() {
    switch (socLimiterGetState()) {
        case SocLimiterState::LIMITER_DISABLED: return "Disabled";
        case SocLimiterState::MONITORING:       return "Monitoring";
        case SocLimiterState::LIMITING:         return "Limiting (FET OFF)";
        case SocLimiterState::WAITING_FOR_BMS:  return "Waiting for BMS";
        default:                                return "Unknown";
    }
}

static const char* wifiStateStr() {
    switch (wifiGetState()) {
        case WifiState::IDLE:          return "Idle";
        case WifiState::CONNECTING:    return "Connecting";
        case WifiState::CONNECTED:     return "Connected";
        case WifiState::WAITING_RETRY: return "Waiting to retry";
        case WifiState::AP:            return "AP";
        default:                       return "Unknown";
    }
}


static void handleApiData() {
    StaticJsonDocument<2048> doc;

    const BmsData& bms = bmsGetData();
    JsonObject jBms    = doc.createNestedObject("bms");
    jBms["connected"]  = (bmsGetState() == BmsState::CONNECTED);
    jBms["dataValid"]  = bmsIsDataValid();

    if (bmsIsDataValid()) {
        const BmsBasicInfo& b = bms.basic;
        jBms["voltage"]      = serialized(String(b.totalVoltage_V,     2));
        jBms["current"]      = serialized(String(b.current_A,          2));
        jBms["soc"]          = b.stateOfCharge_pct;
        jBms["remainCap"]    = serialized(String(b.remainCapacity_Ah,  2));
        jBms["nominalCap"]   = serialized(String(b.nominalCapacity_Ah, 2));
        jBms["cycles"]       = b.cycleCount;
        jBms["chargeFet"]    = (bool)(b.fetStatus & 0x01);
        jBms["dischargeFet"] = (bool)(b.fetStatus & 0x02);
        jBms["protection"]   = b.protectionStatus;

        JsonArray jTemps = jBms.createNestedArray("temps");
        for (uint8_t i = 0; i < b.numNTC && i < 8; i++)
            jTemps.add(serialized(String(b.temperature_C[i], 1)));

        JsonArray jCells = jBms.createNestedArray("cells");
        if (bms.cells.valid)
            for (uint8_t i = 0; i < bms.cells.cellCount; i++)
                jCells.add(bms.cells.cellVoltage_mV[i]);
    }

    JsonObject jEst = doc.createNestedObject("estimator");
    jEst["valid"]   = batEstIsValid();
    if (batEstIsValid()) {
        const BatEstimate& e    = batEstGet();
        jEst["filteredCurrent"] = serialized(String(e.filteredCurrent_A,  3));
        jEst["power"]           = serialized(String(e.power_W,            1));
        jEst["remainEnergy"]    = serialized(String(e.remainingEnergy_Wh, 1));
        jEst["energyToFull"]    = serialized(String(e.energyToFull_Wh,    1));
        jEst["dischargeTimeValid"] = e.dischargeTimeValid;
        jEst["dischargeTimeSec"]   = e.remainingDischargeTime_s;
        jEst["dischargeTimeStr"]   = formatTime(e.remainingDischargeTime_s);
        jEst["chargeTimeValid"]    = e.chargeTimeValid;
        jEst["chargeTimeSec"]      = e.remainingChargeTime_s;
        jEst["chargeTimeStr"]      = formatTime(e.remainingChargeTime_s);
    }

    JsonObject jLim  = doc.createNestedObject("socLimiter");
    jLim["enabled"]  = configGetSocLimitEnabled();
    jLim["limiting"] = socLimiterIsLimiting();
    jLim["state"]    = socLimiterStateStr();
    jLim["threshold"]= socLimiterGetThreshold();
    jLim["resumeAt"] = socLimiterGetResumeAt();

    JsonObject jWifi   = doc.createNestedObject("wifi");
    jWifi["state"]     = wifiStateStr();
    jWifi["connected"] = wifiIsConnected();
    jWifi["ip"]        = wifiGetIp();
    jWifi["ssid"]      = wifiGetSsid();
    jWifi["rssi"]      = wifiGetRssi();
    jWifi["uptime"]    = wifiGetUptime();
    jWifi["apEnabled"] = configGetApEnabled();
    jWifi["apSsid"]    = configGetApSsid();
    jWifi["apIp"]      = wifiIsAp() ? wifiGetApIp() : String("--");
    jWifi["mode"]      = wifiIsAp() ? "AP" : "STA";

    JsonObject jMcu    = doc.createNestedObject("mcu");
    jMcu["uptime"]     = uptimeString();
    jMcu["freeHeap"]   = ESP.getFreeHeap();
    jMcu["heapSize"]   = ESP.getHeapSize();
    jMcu["cpuFreqMHz"] = ESP.getCpuFreqMHz();
    jMcu["flashSize"]  = ESP.getFlashChipSize();
    jMcu["sdkVersion"] = ESP.getSdkVersion();

    String json;
    serializeJson(doc, json);
    s_srv->send(200, "application/json", json);
}

static void handleApiFet() {
    bool changed = false;

    if (s_srv->hasArg("charge")) {
        bool on = (s_srv->arg("charge") == "1");
        Serial.printf("[WEB] FET charge -> %s\n", on ? "ON" : "OFF");
        if (!socLimiterIsInLimiterAction()) {
            socLimiterSetManualOverride();
        }
        bmsSetChargeFet(on);
        changed = true;
    }
    if (s_srv->hasArg("discharge")) {
        bool on = s_srv->arg("discharge") == "1";
        bmsSetDischargeFet(on);
        changed = true;
    }
    if (!changed) {
        s_srv->send(400, "text/plain", "supply charge= and/or discharge=");
        return;
    }

    StaticJsonDocument<64> doc;
    if (bmsIsDataValid()) {
        doc["chargeFet"]    = (bool)(bmsGetData().basic.fetStatus & 0x01);
        doc["dischargeFet"] = (bool)(bmsGetData().basic.fetStatus & 0x02);
    } else {
        doc["chargeFet"]    = nullptr;
        doc["dischargeFet"] = nullptr;
    }
    String json;
    serializeJson(doc, json);
    s_srv->send(200, "application/json", json);
}


static void handleApiHistory() {
    uint32_t nowSec  = historyNow();
    uint32_t toSec   = nowSec;
    uint32_t fromSec = (nowSec > 300) ? nowSec - 300 : 0;

    if (s_srv->hasArg("from")) {
        int32_t v = (int32_t)s_srv->arg("from").toInt();
        fromSec = (v < 0) ? 0 : (uint32_t)v;
    }
    if (s_srv->hasArg("to")) {
        int32_t v = (int32_t)s_srv->arg("to").toInt();
        toSec = (v < 0) ? 0 : (uint32_t)v;
    }
    if (toSec <= fromSec) toSec = fromSec + 1;

    uint32_t window = toSec - fromSec;
    uint8_t  tier   = 2;
    if      (window <= (uint32_t)(HISTORY_T0_CAPACITY * HISTORY_T0_INTERVAL_S)) tier = 0;
    else if (window <= (uint32_t)(HISTORY_T1_CAPACITY * HISTORY_T1_INTERVAL_S)) tier = 1;

    const RingBuf_t* r = historyGetRingBuf(tier);
    if (!r) { s_srv->send(500, "text/plain", "bad tier"); return; }

    Serial.printf("[API] /api/history from=%lu to=%lu window=%lus tier=%u count=%u\n",
        fromSec, toSec, window, tier, r->count);

    s_srv->setContentLength(CONTENT_LENGTH_UNKNOWN);
    s_srv->send(200, "application/json", "");

    char hdr[160];
    snprintf(hdr, sizeof(hdr),
        "{\"tier\":%u,\"interval\":%lu,\"from\":%lu,"
        "\"to\":%lu,\"now\":%lu,\"points\":[",
        tier, historyGetInterval(tier), fromSec, toSec, nowSec);
    s_srv->sendContent(hdr);

    bool firstPoint = true;
    for (uint16_t i = 0; i < r->count; i++) {
        uint32_t raw = (uint32_t)r->head + r->capacity - r->count + i;
        const HistoryPoint& pt = r->buf[raw % r->capacity];
        if (pt.ts < fromSec || pt.ts > toSec) continue;

        char buf[112];
        snprintf(buf, sizeof(buf),
            "%s{\"t\":%lu,\"s\":%u,\"c\":%d,\"v\":[%u,%u,%u,%u],\"u\":%u}",
            firstPoint ? "" : ",",
            pt.ts, pt.soc, (int)pt.current_cA,
            pt.cell_mV[0], pt.cell_mV[1], pt.cell_mV[2], pt.cell_mV[3],
            pt.voltage_mV);
        s_srv->sendContent(buf);
        firstPoint = false;
    }

    s_srv->sendContent("]}");
    s_srv->sendContent("");
}

// ─── Registration ─────────────────────────────────────────────────────────────

void webApiRegisterRoutes(WebServer& server) {
    s_srv = &server;
    server.on("/api/now",          HTTP_GET,  handleApiNow);
    server.on("/api/data",         HTTP_GET,  handleApiData);
    server.on("/api/history",      HTTP_GET,  handleApiHistory);
    server.on("/api/fet",          HTTP_POST, handleApiFet);
    server.on("/api/status",       HTTP_GET,  handleApiStatus);
    server.on("/api/config",       HTTP_GET,  handleApiConfigGet);
    server.on("/api/config/save",  HTTP_POST, handleApiConfigSave);
    server.on("/api/mqtt/publish", HTTP_POST, handleApiMqttPublish);
    server.on("/api/screenshot",   HTTP_GET,  handleApiScreenshot);
}