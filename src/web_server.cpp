#include "web_server.h"
#include "config_store.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "soc_limiter.h"
#include "wifi_manager.h"
#include <WebServer.h>
#include <ArduinoJson.h>
#include "history.h"
#include <SD.h>
#include "history_sd.h"
#include "mqtt_client.h"


static WebServer s_server(80);
static bool      s_active = false;

// ═══════════════════════════════════════════════════════════════════════════════
// Helpers
// ═══════════════════════════════════════════════════════════════════════════════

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
        case SocLimiterState::LIMITER_DISABLED:        return "Disabled";
        case SocLimiterState::MONITORING:      return "Monitoring";
        case SocLimiterState::LIMITING:        return "Limiting (FET OFF)";
        case SocLimiterState::WAITING_FOR_BMS: return "Waiting for BMS";
        default:                               return "Unknown";
    }
}

static const char* wifiStateStr() {
    switch (wifiGetState()) {
        case WifiState::IDLE:          return "Idle";
        case WifiState::CONNECTING:    return "Connecting";
        case WifiState::CONNECTED:     return "Connected";
        case WifiState::WAITING_RETRY: return "Waiting to retry";
        case WifiState::AP:            return "AP";   // ← add this
        default:                       return "Unknown";
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// JSON data API  —  GET /api/data
// ═══════════════════════════════════════════════════════════════════════════════

static void handleApiData() {
    StaticJsonDocument<2048> doc;   // fix: was 1024, too small with cell arrays

    // ── BMS basic ─────────────────────────────────────────────────────────────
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

    // ── Estimator ─────────────────────────────────────────────────────────────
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

    // ── SOC limiter ───────────────────────────────────────────────────────────
    JsonObject jLim  = doc.createNestedObject("socLimiter");
    jLim["enabled"]  = configGetSocLimitEnabled();
    jLim["limiting"] = socLimiterIsLimiting();
    jLim["state"]    = socLimiterStateStr();
    jLim["threshold"]= socLimiterGetThreshold();
    jLim["resumeAt"] = socLimiterGetResumeAt();

    // ── WiFi ──────────────────────────────────────────────────────────────────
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

    // ── MCU ───────────────────────────────────────────────────────────────────
    JsonObject jMcu    = doc.createNestedObject("mcu");
    jMcu["uptime"]     = uptimeString();
    jMcu["freeHeap"]   = ESP.getFreeHeap();
    jMcu["heapSize"]   = ESP.getHeapSize();
    jMcu["cpuFreqMHz"] = ESP.getCpuFreqMHz();
    jMcu["flashSize"]  = ESP.getFlashChipSize();
    jMcu["sdkVersion"] = ESP.getSdkVersion();

    String json;
    serializeJson(doc, json);
    s_server.send(200, "application/json", json);
}

// ═══════════════════════════════════════════════════════════════════════════════
// FET control  —  POST /api/fet
// ═══════════════════════════════════════════════════════════════════════════════

static void handleFetControl() {
    bool changed = false;

    if (s_server.hasArg("charge")) {
        bool on = s_server.arg("charge") == "1";
        Serial.printf("[WEB] FET charge -> %s\n", on ? "ON" : "OFF");
        socLimiterSetManualOverride();
        bmsSetChargeFet(on);
        changed = true;
    }
    if (s_server.hasArg("discharge")) {
        bool on = s_server.arg("discharge") == "1";
        Serial.printf("[WEB] FET discharge -> %s\n", on ? "ON" : "OFF");
        socLimiterSetManualOverride();
        bmsSetDischargeFet(on);
        changed = true;
    }

    if (!changed) {
        s_server.send(400, "text/plain", "Bad Request: supply charge= and/or discharge=");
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
    s_server.send(200, "application/json", json);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Config GET  —  GET /config
// ═══════════════════════════════════════════════════════════════════════════════

static void handleConfigGet() {
    const ConfigData& c = configGet();
    String page;
    page.reserve(4096);

    page += F("<!DOCTYPE html><html lang='en'><head>"
              "<meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
              "<title>BMS - Configuration</title>"
              "<style>"
              "body{font-family:sans-serif;background:#1a1a2e;color:#eee;margin:0;padding:20px}"
              "h1{color:#e94560;margin-bottom:4px}"
              "a{color:#0f3460;background:#e94560;padding:6px 14px;border-radius:4px;"
              "  text-decoration:none;display:inline-block;margin-bottom:20px}"
              "form{background:#16213e;padding:24px;border-radius:8px;max-width:520px}"
              "label{display:block;margin-top:14px;font-size:.85em;color:#aaa}"
              "input[type=text],input[type=password],input[type=number]{"
              "  width:100%;box-sizing:border-box;padding:8px;margin-top:4px;"
              "  background:#0f3460;border:1px solid #e94560;border-radius:4px;color:#eee}"
              ".row{display:flex;align-items:center;gap:12px;margin-top:14px}"
              ".row input[type=checkbox]{width:18px;height:18px;accent-color:#e94560}"
              ".row label{margin:0}"
              "button{margin-top:22px;padding:10px 28px;background:#e94560;color:#fff;"
              "       border:none;border-radius:4px;cursor:pointer;font-size:1em}"
              "button:hover{background:#c73652}"
              ".banner{padding:10px 16px;border-radius:4px;margin-bottom:16px;display:none}"
              ".ok{background:#1b5e20}.err{background:#7f0000}"
              "</style></head><body>"
              "<h1>Configuration</h1>"
              "<a href='/'>Back to Dashboard</a>"
              "<div id='banner' class='banner'></div>"
              "<form id='cfg'>");

    page += F("<label>WiFi SSID</label>"
              "<input type='text' name='wifiSsid' maxlength='63' value='");
    page += String(c.wifiSsid);
    page += F("'><label>WiFi Password</label>"
              "<input type='password' name='wifiPassword' maxlength='63' value='");
    page += String(c.wifiPassword);
    page += F("'><label>BMS Device Name (partial BLE name)</label>"
              "<input type='text' name='bmsDeviceName' maxlength='31' value='");
    page += String(c.bmsDeviceName);
    page += F("'><label>MQTT Server</label>"
              "<input type='text' name='mqttServer' maxlength='63' value='");
    page += String(c.mqttServer);
    page += F("'><label>MQTT Topic</label>"
              "<input type='text' name='mqttTopic' maxlength='63' value='");
    page += String(c.mqttTopic);
    page += F("'><label>Max Charge SOC (%)</label>"
              "<input type='number' name='maxChargeSoc' min='1' max='100' value='");
    page += String(c.maxChargeSoc);
    page += F("'><div class='row'>"
              "<input type='checkbox' name='socLimitEnabled' id='socLim'");
    if (c.socLimitEnabled) page += F(" checked");
    page += F("><label for='socLim'>Enable SOC charge limit</label></div>");
    
    page += F("<hr style='border-color:#334155;margin:18px 0'>");
    page += F("<label>WiFi AP mode</label>");
    page += F("<div class='row'><input type='checkbox' name='apEnabled' id='apEn'");
    if (c.apEnabled) page += F(" checked");
    page += F("><label for='apEn'>Enable soft-AP (disables STA)</label></div>");
    page += F("<label>AP SSID</label><input type='text' name='apSsid' maxlength='31' value='");
    page += String(c.apSsid);
    page += F("'>");
    page += F("<label>AP Password</label><input type='text' name='apPassword' maxlength='31' value='");
    page += String(c.apPassword);
    page += F("'>");

    page += F("<hr style='border-color:#334155;margin:18px 0'>");
    page += F("<label>Current filter time constant &tau; (seconds, 1–600)</label>"
              "<input type='number' name='estTau' min='1' max='600' step='1' value='");
    page += String((int)configGetEstTau());
    page += F("'><div style='font-size:.8em;color:#aaa;margin-top:4px'>"
              "Low values (5–15s): fast response. "
              "High values (60–120s): smooth time-remaining estimates. "
              "Current alpha at 1s poll: ");
    page += String(1.0f / (configGetEstTau() + 1.0f), 4);
    page += F("</div>");

    page += F("<button type='submit'>Save to EEPROM</button>"
              "</form>"
              "<script>"
              "document.getElementById('cfg').addEventListener('submit', async e => {"
              "  e.preventDefault();"
              "  const fd = new FormData(e.target);"
              "  const body = new URLSearchParams();"
              "  ['wifiSsid','wifiPassword','bmsDeviceName','mqttServer','mqttTopic','maxChargeSoc']"
              "    .forEach(k => body.append(k, fd.get(k) || ''));"
              "  body.append('socLimitEnabled', document.getElementById('socLim').checked ? '1' : '0');"
              "  body.append('apEnabled',  document.getElementById('apEn').checked ? '1' : '0');"
              "  ['apSsid','apPassword'].forEach(k => body.append(k, fd.get(k) || ''));"
              "  const r = await fetch('/config/save', {method:'POST',"
              "    headers:{'Content-Type':'application/x-www-form-urlencoded'},"
              "    body: body.toString()});"
              "  const b = document.getElementById('banner');"
              "  if (r.ok) { b.textContent='Saved!'; b.className='banner ok'; }"
              "  else      { b.textContent='Save failed'; b.className='banner err'; }"
              "  b.style.display='block';"
              "  setTimeout(()=>b.style.display='none', 3000);"
              "});"
              "</script></body></html>");

    s_server.send(200, "text/html", page);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Config POST  —  POST /config/save
// ═══════════════════════════════════════════════════════════════════════════════

static void handleConfigSave() {
    auto arg = [&](const char* n) -> String {
        return s_server.hasArg(n) ? s_server.arg(n) : String("");
    };

    // Snapshot before any changes
    String oldWifiSsid  = configGetWifiSsid();
    String oldWifiPass  = configGetWifiPassword();
    bool   oldApEnabled = configGetApEnabled();
    String oldApSsid    = configGetApSsid();
    String oldApPass    = configGetApPassword();

    String oldMqttServer  = configGetMqttServer();
    uint16_t oldMqttPort  = configGetMqttPort();
    bool     oldMqttEn    = configGetMqttEnabled();

    // WiFi
    configSetWifiSsid    (arg("wifiSsid").c_str());
    String wifiPass = arg("wifiPassword");
    if (wifiPass.length() > 0) configSetWifiPassword(wifiPass.c_str());
    configSetApEnabled   (arg("apEnabled") == "1");
    configSetApSsid      (arg("apSsid").c_str());
    String apPass = arg("apPassword");
    if (apPass.length() > 0) configSetApPassword(apPass.c_str());

    // BMS
    configSetBmsDeviceName(arg("bmsDeviceName").c_str());
    String pollStr = arg("bmsPollInterval");
    if (pollStr.length() > 0) configSetBmsPollInterval(pollStr.toInt());

    // MQTT
    configSetMqttEnabled(arg("mqttEnabled") == "1");
    configSetMqttServer (arg("mqttServer").c_str());
    configSetMqttTopic  (arg("mqttTopic").c_str());
    String mqttPort = arg("mqttPort");
    if (mqttPort.length() > 0) configSetMqttPort(mqttPort.toInt());
    String mqttInterval = arg("mqttInterval");
    if (mqttInterval.length() > 0) configSetMqttInterval(mqttInterval.toInt());

    // SOC limiter — HTML form uses "socLimitMax", keep consistent here
    configSetSocLimitEnabled(arg("socLimitEnabled") == "1");
    String soc = arg("socLimitMax");      // ← was "maxChargeSoc", fixed to match HTML
    if (soc.length() > 0) configSetMaxChargeSoc((uint8_t)soc.toInt());

    // Estimator
    String tauStr = arg("estTau");
    if (tauStr.length() > 0) {
        float tau = tauStr.toFloat();
        configSetEstTau(tau);
        batEstSetTau(tau);
    }

    configSave();
  
    // Only restart WiFi if WiFi/AP settings changed
    bool wifiChanged = (oldWifiSsid  != configGetWifiSsid())   ||
                       (oldWifiPass  != configGetWifiPassword()) ||
                       (oldApEnabled != configGetApEnabled())    ||
                       (oldApSsid    != configGetApSsid())       ||
                       (oldApPass    != configGetApPassword());

    // Only restart MQTT if MQTT settings changed
    bool mqttChanged = (oldMqttServer != configGetMqttServer()) ||
                       (oldMqttPort   != configGetMqttPort())    ||
                       (oldMqttEn     != configGetMqttEnabled());

    socLimiterApplyConfig();
    if (wifiChanged) wifiApplyConfig();
    if (mqttChanged) mqttApplyConfig();

    s_server.send(200, "text/plain", "OK");
    Serial.println("[WEB] Config saved via web UI");
}


static void handleApiNow() {
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"now\":%lu}", historyNow());
    s_server.send(200, "application/json", buf);
}


// ═══════════════════════════════════════════════════════════════════════════════
// History API  —  GET /api/history?from=<sec>&to=<sec>
//
// from / to are seconds-since-boot (same units as HistoryPoint.ts).
// If omitted, defaults to last 5 minutes.
// Server automatically selects the best tier for the requested window.
// Response is streamed in chunks to avoid large heap allocations.
// ═══════════════════════════════════════════════════════════════════════════════

static void handleApiHistory() {
    uint32_t nowSec  = historyNow();
    uint32_t toSec   = nowSec;
    uint32_t fromSec = (nowSec > 300) ? nowSec - 300 : 0;

    if (s_server.hasArg("from")) {
        int32_t v = (int32_t)s_server.arg("from").toInt();
        fromSec = (v < 0) ? 0 : (uint32_t)v;
    }
    if (s_server.hasArg("to")) {
        int32_t v = (int32_t)s_server.arg("to").toInt();
        toSec = (v < 0) ? 0 : (uint32_t)v;
    }
    if (toSec <= fromSec) toSec = fromSec + 1;

    // ── Tier selection ────────────────────────────────────────────────────────
    uint32_t window = toSec - fromSec;
    uint8_t  tier   = 2;
    if (window <= (uint32_t)(HISTORY_T0_CAPACITY * HISTORY_T0_INTERVAL_S)) tier = 0;
    else if (window <= (uint32_t)(HISTORY_T1_CAPACITY * HISTORY_T1_INTERVAL_S)) tier = 1;

    const RingBuf_t* r = historyGetRingBuf(tier);
    if (!r) { s_server.send(500, "text/plain", "bad tier"); return; }

    Serial.printf("[WEB] /api/history  from=%lu to=%lu window=%lus"
                  "  tier=%u  count=%u\n",
        fromSec, toSec, window, tier, r->count);

    // ── Streamed JSON response ─────────────────────────────────────────────────
    s_server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    s_server.send(200, "application/json", "");

    // JSON header
    {
        char hdr[160];
        snprintf(hdr, sizeof(hdr),
            "{\"tier\":%u,\"interval\":%lu,\"from\":%lu,"
            "\"to\":%lu,\"now\":%lu,\"points\":[",
            tier, historyGetInterval(tier), fromSec, toSec, nowSec);
        s_server.sendContent(hdr);
    }

    // Stream points — one small char buffer per point, no large heap alloc
    bool firstPoint = true;
    for (uint16_t i = 0; i < r->count; i++) {
        uint32_t raw  = (uint32_t)r->head + r->capacity - r->count + i;
        const HistoryPoint& pt = r->buf[raw % r->capacity];

        if (pt.ts < fromSec || pt.ts > toSec) continue;

        char buf[112];
        snprintf(buf, sizeof(buf),
          "%s{\"t\":%lu,\"s\":%u,\"c\":%d,\"v\":[%u,%u,%u,%u],\"u\":%u}",
          firstPoint ? "" : ",",
          pt.ts, pt.soc, (int)pt.current_cA,
          pt.cell_mV[0], pt.cell_mV[1],
          pt.cell_mV[2], pt.cell_mV[3],
          pt.voltage_mV);

        s_server.sendContent(buf);
        firstPoint = false;
    }

    s_server.sendContent("]}");
    s_server.sendContent("");   // end chunked transfer
}


// ═══════════════════════════════════════════════════════════════════════════════
// Static file server — serves any file from SD card /data/ directory.
// Registered as onNotFound so it only fires when no explicit route matches.
// ═══════════════════════════════════════════════════════════════════════════════

static const char* mimeType(const String& path) {
    if (path.endsWith(".html")) return "text/html; charset=utf-8";
    if (path.endsWith(".js"))   return "application/javascript";
    if (path.endsWith(".css"))  return "text/css";
    if (path.endsWith(".ico"))  return "image/x-icon";
    if (path.endsWith(".json")) return "application/json";
    if (path.endsWith(".png"))  return "image/png";
    return "text/plain";
}

static void handleStaticFile() {
    String uri = s_server.uri();
    if (uri == "/") uri = "/index.html";
    

    // All static assets live in /data/ on the SD card
    String sdPath = "/data" + uri;

    Serial.printf("[WEB] Static request: %s → SD:%s\n",
        uri.c_str(), sdPath.c_str());

    if (!historySDAvailable()) {
        s_server.send(503, "text/plain",
            "SD card not available — static files cannot be served");
        return;
    }

    if (!SD.exists(sdPath)) {
        s_server.send(404, "text/plain",
            "Not found: " + sdPath);
        Serial.printf("[WEB] 404: %s\n", sdPath.c_str());
        return;
    }

    File f = SD.open(sdPath, FILE_READ);
    if (!f) {
        s_server.send(500, "text/plain", "Failed to open file");
        return;
    }

    s_server.sendHeader("Cache-Control", "public, max-age=300"); // 5 min cache
    s_server.setContentLength(f.size());
    s_server.send(200, mimeType(uri), "");

    uint8_t buf[512];
    while (f.available()) {
        int n = f.read(buf, sizeof(buf));
        if (n > 0) s_server.sendContent(reinterpret_cast<const char*>(buf), n);
    }
    f.close();
}

static void handleApiConfigGet() {
    DynamicJsonDocument doc(1024);

    doc["wifi"]["ssid"]          = configGetWifiSsid();
    doc["wifi"]["apSsid"]        = configGetApSsid();
    doc["wifi"]["apPassword"]    = configGetApPassword();

    doc["bms"]["deviceName"]     = configGetBmsDeviceName();
    doc["bms"]["pollInterval"]   = configGetBmsPollInterval();

    doc["mqtt"]["server"]        = configGetMqttServer();
    doc["mqtt"]["port"]          = configGetMqttPort();
    doc["mqtt"]["topic"]         = configGetMqttTopic();
    doc["mqtt"]["interval"]      = configGetMqttInterval();
    doc["mqtt"]["enabled"]       = configGetMqttEnabled();
    

    doc["socLimit"]["enabled"]   = configGetSocLimitEnabled();
    doc["socLimit"]["socLimitMax"] = configGetMaxChargeSoc();

    doc["estimator"]["tau"]      = configGetEstTau();

    String out;
    serializeJson(doc, out);
    s_server.send(200, "application/json", out);
}


// ═══════════════════════════════════════════════════════════════════════════════
// Init / task
// ═══════════════════════════════════════════════════════════════════════════════

void webServerInit() {
    s_server.on("/api/data",     HTTP_GET,  handleApiData);
    s_server.on("/api/fet",      HTTP_POST, handleFetControl);
    s_server.on("/config/save",  HTTP_POST, handleConfigSave);
    s_server.on("/api/history",  HTTP_GET,  handleApiHistory);
    s_server.on("/api/now",      HTTP_GET,  handleApiNow);
    s_server.on("/api/config",   HTTP_GET,  handleApiConfigGet);
    s_server.on("/api/config/save", HTTP_POST, handleConfigSave);


    s_server.onNotFound(handleStaticFile);

    s_server.begin();
    Serial.println("[WEB] Server started on port 80");
}

void webServerTask() {
    s_server.handleClient();
}

bool webServerIsActive() { return s_active; }
