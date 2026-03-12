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

    configSetWifiSsid     (arg("wifiSsid").c_str());
    configSetWifiPassword (arg("wifiPassword").c_str());
    configSetBmsDeviceName(arg("bmsDeviceName").c_str());
    configSetMqttServer   (arg("mqttServer").c_str());
    configSetMqttTopic    (arg("mqttTopic").c_str());

    String soc = arg("maxChargeSoc");
    if (soc.length() > 0)
        configSetMaxChargeSoc((uint8_t)soc.toInt());

    configSetSocLimitEnabled(arg("socLimitEnabled") == "1");
    configSetApEnabled(arg("apEnabled") == "1");
    configSetApSsid(arg("apSsid").c_str());
    configSetApPassword(arg("apPassword").c_str());

    String tauStr = arg("estTau");
    if (tauStr.length() > 0) {
        float tau = tauStr.toFloat();
        configSetEstTau(tau);
        batEstSetTau(tau);   // apply immediately without reboot
    }

    configSave();
    socLimiterApplyConfig();
    wifiApplyConfig();   // apply new WiFi mode immediately
    s_server.send(200, "text/plain", "OK");
    
    Serial.println("[WEB] Config saved via web UI");
}

static void handleApiNow() {
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"now\":%lu}", historyNow());
    s_server.send(200, "application/json", buf);
}


// ═══════════════════════════════════════════════════════════════════════════════
// Dashboard  —  GET /
// ═══════════════════════════════════════════════════════════════════════════════

static const char DASH[] PROGMEM = R"HTMLEOF(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>BMS Monitor</title>
<style>
  *{box-sizing:border-box;margin:0;padding:0}
  body{font-family:'Segoe UI',sans-serif;background:#1a1a2e;color:#eee;padding:16px}
  h1{color:#e94560;font-size:1.5em;margin-bottom:4px}
  .subtitle{color:#aaa;font-size:.85em;margin-bottom:16px}
  a.btn{background:#e94560;color:#fff;padding:6px 14px;border-radius:4px;
        text-decoration:none;font-size:.85em}
  .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(280px,1fr));gap:12px;
        margin-top:16px}
  .card{background:#16213e;border-radius:8px;padding:16px}
  .card h2{font-size:.9em;color:#e94560;margin-bottom:10px;text-transform:uppercase;
           letter-spacing:.05em}
  .kv{display:flex;justify-content:space-between;padding:4px 0;
      border-bottom:1px solid #0f3460;font-size:.9em}
  .kv:last-child{border:none}
  .kv .k{color:#aaa}
  .kv .v{font-weight:600;text-align:right}
  .highlight{font-size:2em;font-weight:700;color:#e94560;margin:4px 0}
  .sub{font-size:.8em;color:#aaa}
  .ok{color:#4caf50}.warn{color:#ff9800}.err{color:#f44336}
  .cells{display:flex;flex-wrap:wrap;gap:6px;margin-top:6px}
  .cell{background:#0f3460;border-radius:4px;padding:4px 8px;font-size:.82em;
        text-align:center;min-width:64px}
  .cell .cv{font-weight:700}
  #ticker{font-size:.78em;color:#555;margin-top:14px;text-align:right}
  .badge{display:inline-block;padding:2px 8px;border-radius:10px;font-size:.78em;
         font-weight:600}
  .badge.on{background:#1b5e20;color:#a5d6a7}
  .badge.off{background:#7f0000;color:#ef9a9a}
  .badge.warn{background:#e65100;color:#ffe0b2}
  .fet-btn{padding:5px 14px;border:none;border-radius:4px;cursor:pointer;
           font-weight:600;font-size:.85em;margin-left:4px;transition:opacity .2s}
  .fet-btn:hover{opacity:.8}
  .fet-btn.active-on{background:#1b5e20;color:#a5d6a7}
  .fet-btn.active-off{background:#7f0000;color:#ef9a9a}
  .fet-btn.inactive{background:#0f3460;color:#aaa}
  .ind{display:inline-block;padding:3px 10px;border-radius:10px;font-size:.82em;font-weight:600;transition:background .4s}
  .ind-unknown   {background:#333;        color:#aaa}
  .ind-connected {background:#1b5e20;     color:#a5d6a7}
  .ind-disconnected{background:#7f0000;   color:#ef9a9a}
</style>
</head><body>
<h1>BMS Monitor</h1>
<div class="subtitle">
  Auto-refreshes every 5s &nbsp;|&nbsp;
  <a class="btn" href="/config">Configuration</a>
  &nbsp;&nbsp;
  <span id="bms-indicator" class="ind ind-unknown">⬤ BMS: unknown</span>
</div>

<div class="grid">
  <div class="card">
    <h2>State of Charge</h2>
    <div class="highlight" id="soc">--</div>
    <div style="background:#0f3460;border-radius:4px;height:8px;margin-top:8px">
      <div id="soc-bar" style="background:#e94560;height:8px;border-radius:4px;width:0%;transition:width .5s"></div>
    </div>
  </div>
  <div class="card">
    <h2>Current &amp; Power</h2>
    <div class="highlight" id="current">--</div>
    <div class="sub" id="power">--</div>
    <div class="sub" id="current-filtered" style="margin-top:4px"></div>
  </div>
  <div class="card">
    <h2>Remaining Time</h2>
    <div class="kv"><span class="k">Discharge</span><span class="v" id="td">--</span></div>
    <div class="kv"><span class="k">Charge</span>   <span class="v" id="tc">--</span></div>
    <div class="kv"><span class="k">Energy left</span><span class="v" id="e-remain">--</span></div>
    <div class="kv"><span class="k">To full</span>   <span class="v" id="e-full">--</span></div>
  </div>
</div>

<div class="grid" style="margin-top:12px">
  <div class="card">
    <h2>Pack</h2>
    <div class="kv"><span class="k">Voltage</span>      <span class="v" id="voltage">--</span></div>
    <div class="kv"><span class="k">Remain cap</span>   <span class="v" id="rem-cap">--</span></div>
    <div class="kv"><span class="k">Nominal cap</span>  <span class="v" id="nom-cap">--</span></div>
    <div class="kv"><span class="k">Cycles</span>       <span class="v" id="cycles">--</span></div>
    <div class="kv"><span class="k">Protection</span>   <span class="v" id="protect">--</span></div>
    <div class="kv"><span class="k">Charge FET</span>   <span class="v" id="cfet">--</span></div>
    <div class="kv"><span class="k">Discharge FET</span><span class="v" id="dfet">--</span></div>
  </div>
  <div class="card">
    <h2>Temperature</h2>
    <div id="temps"><span style="color:#555">No data</span></div>
  </div>
  <div class="card">
    <h2>SOC Limiter</h2>
    <div class="kv"><span class="k">State</span>    <span class="v" id="lim-state">--</span></div>
    <div class="kv"><span class="k">Threshold</span><span class="v" id="lim-thr">--</span></div>
    <div class="kv"><span class="k">Resume at</span><span class="v" id="lim-res">--</span></div>
  </div>
  <div class="card">
    <h2>FET Control</h2>
    <div class="kv">
      <span class="k">Charge FET</span>
      <span class="v">
        <button class="fet-btn inactive" id="btn-charge-on"  onclick="setFet('charge',1)">ON</button>
        <button class="fet-btn inactive" id="btn-charge-off" onclick="setFet('charge',0)">OFF</button>
      </span>
    </div>
    <div class="kv" style="margin-top:6px">
      <span class="k">Discharge FET</span>
      <span class="v">
        <button class="fet-btn inactive" id="btn-dis-on"  onclick="setFet('discharge',1)">ON</button>
        <button class="fet-btn inactive" id="btn-dis-off" onclick="setFet('discharge',0)">OFF</button>
      </span>
    </div>
    <div id="fet-msg" style="font-size:.78em;margin-top:8px;color:#aaa"></div>
  </div>
  <div class="card">
    <h2>WiFi</h2>
    <div class="kv"><span class="k">State</span> <span class="v" id="wifi-state">--</span></div>
    <div class="kv"><span class="k">SSID</span>  <span class="v" id="wifi-ssid">--</span></div>
    <div class="kv"><span class="k">IP</span>    <span class="v" id="wifi-ip">--</span></div>
    <div class="kv"><span class="k">RSSI</span>  <span class="v" id="wifi-rssi">--</span></div>
    <div class="kv"><span class="k">Uptime</span><span class="v" id="wifi-up">--</span></div>
  </div>
  <div class="card">
    <h2>Microcontroller</h2>
    <div class="kv"><span class="k">Uptime</span>    <span class="v" id="uptime">--</span></div>
    <div class="kv"><span class="k">Free heap</span> <span class="v" id="heap">--</span></div>
    <div class="kv"><span class="k">CPU</span>       <span class="v" id="cpu">--</span></div>
    <div class="kv"><span class="k">Flash</span>     <span class="v" id="flash">--</span></div>
    <div class="kv"><span class="k">SDK</span>       <span class="v" id="sdk">--</span></div>
  </div>
  <div class="card">
    <h2>Cell Voltages</h2>
    <div class="cells" id="cells"><span style="color:#555">No data</span></div>
  </div>
</div>

<div id="ticker">Waiting for first update...</div>

<script>
const $ = id => document.getElementById(id);
const badge = (on, onTxt, offTxt) => {
  onTxt  = onTxt  || 'ON';
  offTxt = offTxt || 'OFF';
  return '<span class="badge ' + (on ? 'on' : 'off') + '">' + (on ? onTxt : offTxt) + '</span>';
};

function updateFetButtons(chargeOn, dischargeOn) {
  function applyPair(onId, offId, isOn) {
    var onEl  = $(onId);
    var offEl = $(offId);
    if (isOn === undefined || isOn === null) {
      onEl.className  = 'fet-btn inactive';
      offEl.className = 'fet-btn inactive';
      return;
    }
    onEl.className  = 'fet-btn ' + (isOn  ? 'active-on'  : 'inactive');
    offEl.className = 'fet-btn ' + (!isOn ? 'active-off' : 'inactive');
  }
  applyPair('btn-charge-on', 'btn-charge-off', chargeOn);
  applyPair('btn-dis-on',    'btn-dis-off',    dischargeOn);
}

async function setFet(which, state) {
  var msg = $('fet-msg');
  msg.textContent = 'Sending...';
  try {
    var body = which + '=' + state;
    var r = await fetch('/api/fet', {
      method: 'POST',
      headers: {'Content-Type': 'application/x-www-form-urlencoded'},
      body: body
    });
    var data = await r.json();
    msg.textContent = 'Command sent';
    updateFetButtons(data.chargeFet, data.dischargeFet);
    $('cfet').innerHTML = badge(data.chargeFet);
    $('dfet').innerHTML = badge(data.dischargeFet);
  } catch(e) {
    msg.textContent = 'Error: ' + e;
  }
  setTimeout(function(){ msg.textContent = ''; }, 3000);
}

async function refresh() {
  var d;
  try {
    var r = await fetch('/api/data');
    if (!r.ok) throw new Error(r.status);
    d = await r.json();
  } catch(e) {
    $('ticker').textContent = 'Fetch error: ' + e;
    return;
  }

  var bms  = d.bms        || {};
  // BMS connection indicator
  var ind = $('bms-indicator');
  if (bms.connected) {
    ind.className   = 'ind ind-connected';
    ind.textContent = 'BMS: connected';
  } else {
    ind.className   = 'ind ind-disconnected';
    ind.textContent = 'BMS: disconnected';
  }
  var est  = d.estimator  || {};
  var lim  = d.socLimiter || {};
  var wifi = d.wifi       || {};
  var mcu  = d.mcu        || {};

  // SOC
  var soc = bms.soc !== undefined ? bms.soc : '--';
  $('soc').textContent = soc !== '--' ? soc + ' %' : '--';
  $('soc-bar').style.width = (soc !== '--' ? soc : 0) + '%';

  // Current / power
  if (bms.dataValid) {
    var cur = parseFloat(bms.current);
    $('current').textContent = bms.current + ' A';
    $('current').className   = 'highlight' + (cur < -0.5 ? ' err' : cur > 0.5 ? ' ok' : '');
    $('power').textContent   = est.power ? est.power + ' W' : '--';
    $('current-filtered').textContent = est.filteredCurrent ? 'Filtered: ' + est.filteredCurrent + ' A' : '';
  }

  // Time estimates
  $('td').textContent = (est.dischargeTimeValid && est.dischargeTimeStr) ? est.dischargeTimeStr : 'N/A';
  $('tc').textContent = (est.chargeTimeValid    && est.chargeTimeStr)    ? est.chargeTimeStr    : 'N/A';
  $('e-remain').textContent = est.remainEnergy ? est.remainEnergy + ' Wh' : '--';
  $('e-full').textContent   = est.energyToFull ? est.energyToFull + ' Wh' : '--';

  // Pack
  $('voltage').textContent = bms.voltage   ? bms.voltage   + ' V'  : '--';
  $('rem-cap').textContent = bms.remainCap ? bms.remainCap + ' Ah' : '--';
  $('nom-cap').textContent = bms.nominalCap? bms.nominalCap+ ' Ah' : '--';
  $('cycles').textContent  = bms.cycles  !== undefined ? bms.cycles : '--';
  $('protect').textContent = bms.protection !== undefined
    ? (bms.protection === 0 ? 'None' : '0x' + bms.protection.toString(16).toUpperCase()) : '--';

  // fix: update pack card FET badges AND control card buttons together
  $('cfet').innerHTML = bms.dataValid ? badge(bms.chargeFet)    : '--';
  $('dfet').innerHTML = bms.dataValid ? badge(bms.dischargeFet) : '--';
  updateFetButtons(bms.chargeFet, bms.dischargeFet);

  // Temperatures
  var tb = $('temps');
  tb.innerHTML = '';
  if (bms.temps && bms.temps.length > 0) {
    bms.temps.forEach(function(t, i) {
      var row = document.createElement('div');
      row.className = 'kv';
      row.innerHTML = '<span class="k">Sensor ' + i + '</span><span class="v">' + t + ' C</span>';
      tb.appendChild(row);
    });
  } else {
    tb.innerHTML = '<span style="color:#555">No data</span>';
  }

  // Cells
  var cb = $('cells');
  cb.innerHTML = '';
  if (bms.cells && bms.cells.length > 0) {
    var minV = Infinity, maxV = 0;
    bms.cells.forEach(function(v) { if(v < minV) minV = v; if(v > maxV) maxV = v; });
    bms.cells.forEach(function(v, i) {
      var el = document.createElement('div');
      el.className = 'cell';
      var cls = (v === minV && minV !== maxV) ? 'err' : (v === maxV && minV !== maxV) ? 'ok' : '';
      el.innerHTML = '<div style="font-size:.7em;color:#aaa">C' + (i+1) + '</div>'
                   + '<div class="cv ' + cls + '">' + v + '</div>'
                   + '<div style="font-size:.7em;color:#aaa">mV</div>';
      cb.appendChild(el);
    });
  } else {
    cb.innerHTML = '<span style="color:#555">No data</span>';
  }

  // SOC limiter
  $('lim-state').innerHTML = lim.limiting
    ? '<span class="badge warn">' + (lim.state || '--') + '</span>'
    : (lim.state || '--');
  $('lim-thr').textContent = lim.threshold !== undefined ? lim.threshold + ' %' : '--';
  $('lim-res').textContent = lim.resumeAt  !== undefined ? lim.resumeAt  + ' %' : '--';

  // WiFi
  $('wifi-state').textContent = wifi.state  || '--';
  $('wifi-ssid').textContent  = wifi.ssid   || '--';
  $('wifi-ip').textContent    = wifi.ip     || '--';
  $('wifi-rssi').textContent  = wifi.rssi   !== undefined ? wifi.rssi   + ' dBm' : '--';
  $('wifi-up').textContent    = wifi.uptime !== undefined ? wifi.uptime + ' s'   : '--';

  // MCU
  $('uptime').textContent = mcu.uptime || '--';
  $('heap').textContent   = mcu.freeHeap
    ? Math.round(mcu.freeHeap/1024) + ' KB / ' + Math.round(mcu.heapSize/1024) + ' KB' : '--';
  $('cpu').textContent    = mcu.cpuFreqMHz ? mcu.cpuFreqMHz + ' MHz' : '--';
  $('flash').textContent  = mcu.flashSize  ? Math.round(mcu.flashSize/1048576) + ' MB' : '--';
  $('sdk').textContent    = mcu.sdkVersion || '--';

  $('ticker').textContent = 'Last update: ' + new Date().toLocaleTimeString();
}

refresh();
setInterval(refresh, 5000);
</script>
<p style='margin-top:24px;text-align:center'>
          <a href='/history' style='color:#38BDF8;font-size:15px'>
          &#128200; Open History Graph</a></p>
</body></html>)HTMLEOF";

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
// /history  —  full-page Chart.js history viewer
// Chart.js, Hammer.js and chartjs-plugin-zoom are loaded from CDN.
// Requires the phone to have internet access (STA mode).
// ═══════════════════════════════════════════════════════════════════════════════

static const char HISTORY_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>BMS History</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0F172A;color:#F1F5F9;font-family:system-ui,-apple-system,sans-serif;
     height:100dvh;display:flex;flex-direction:column;overflow:hidden}
#hdr{padding:10px 16px;background:#1E293B;border-bottom:1px solid #334155;
     display:flex;align-items:center;gap:10px;flex-shrink:0}
#hdr h1{font-size:15px;font-weight:600;flex:1}
#live{background:#22C55E;color:#0F172A;font-size:11px;font-weight:700;
      padding:3px 8px;border-radius:12px;display:none;animation:pulse 1.5s infinite}
@keyframes pulse{0%,100%{opacity:1}50%{opacity:.4}}
#btns{padding:8px 12px;display:flex;gap:6px;background:#1E293B;
      border-bottom:1px solid #334155;flex-shrink:0}
.btn{flex:1;padding:9px 2px;background:#334155;color:#CBD5E1;border:none;
     border-radius:6px;font-size:13px;font-weight:600;cursor:pointer;
     touch-action:manipulation;-webkit-tap-highlight-color:transparent}
.btn.act{background:#38BDF8;color:#0F172A}
.btn:active{opacity:.7}
#wrap{flex:1;padding:8px 4px 4px;min-height:0;position:relative}
#wrap canvas{display:block}
#info{position:absolute;bottom:6px;right:10px;font-size:10px;color:#475569}
#overlay{display:none;position:absolute;inset:0;background:#0F172A;
         align-items:center;justify-content:center;flex-direction:column;
         gap:14px;text-align:center;padding:24px}
#overlay.show{display:flex}
#overlay .ico{font-size:36px}
#overlay .msg{color:#CBD5E1;font-size:13px;line-height:1.6;white-space:pre-line}
</style>
</head>
<body>
<div id="hdr">
  <h1>BMS History</h1>
  <span id="live">● LIVE</span>
</div>
<div id="btns">
  <button class="btn" data-s="300"    onclick="setWin(300)">5m</button>
  <button class="btn" data-s="600"    onclick="setWin(600)">10m</button>
  <button class="btn" data-s="3600"   onclick="setWin(3600)">1h</button>
  <button class="btn" data-s="86400"  onclick="setWin(86400)">24h</button>
  <button class="btn" data-s="604800" onclick="setWin(604800)">7d</button>
  <button class="btn"                 onclick="resetZoom()">&#8635;</button>
</div>
<div id="wrap">
  <canvas id="c"></canvas>
  <div id="info"></div>
  <div id="overlay">
    <div class="ico" id="oico">&#9203;</div>
    <div class="msg" id="omsg">Loading...</div>
    <button class="btn" style="max-width:110px;display:none" id="obtn"
            onclick="retryLoad()">Retry</button>
  </div>
</div>

<script>
// ── CDN sources ────────────────────────────────────────────────────────────────
const SRCS_LOCAL = [
  '/js/chart.js',
  '/js/hammer.js',
  '/js/zoom.js'
];
const SRCS_CDN = [
  'https://cdn.jsdelivr.net/npm/chart.js@4.4.0/dist/chart.umd.min.js',
  'https://cdn.jsdelivr.net/npm/hammerjs@2.0.8/hammer.min.js',
  'https://cdn.jsdelivr.net/npm/chartjs-plugin-zoom@2.0.1/dist/chartjs-plugin-zoom.min.js'
];

// ── State ──────────────────────────────────────────────────────────────────────
let chart = null, nowSec = 0, lastTs = 0;
let liveTimer = null, axisTimer = null, debounce = null;
let lastWinSec = 300, rafPending = false;

// ── Script loader ──────────────────────────────────────────────────────────────
function loadScript(src) {
  return new Promise((ok, fail) => {
    const s = document.createElement('script');
    s.src = src;
    s.onload = ok;
    s.onerror = () => fail(new Error('Failed: ' + src));
    document.head.appendChild(s);
  });
}

// ── Overlay helpers ────────────────────────────────────────────────────────────
function showOverlay(ico, msg, showBtn) {
  document.getElementById('oico').textContent = ico;
  document.getElementById('omsg').textContent = msg;
  document.getElementById('obtn').style.display = showBtn ? 'block' : 'none';
  document.getElementById('overlay').classList.add('show');
}
function hideOverlay() {
  document.getElementById('overlay').classList.remove('show');
}

// ── Time label ─────────────────────────────────────────────────────────────────
function tsLabel(ts) {
  const ago = Math.max(0, Math.round(nowSec - ts));
  if (ago <    60) return `-${ago}s`;
  if (ago <  3600) return `-${Math.floor(ago/60)}m`;
  if (ago < 86400) return `-${Math.floor(ago/3600)}h${String(Math.floor((ago%3600)/60)).padStart(2,'0')}m`;
  return `-${Math.floor(ago/86400)}d${String(Math.floor((ago%86400)/3600)).padStart(2,'0')}h`;
}

// ── LIVE badge ─────────────────────────────────────────────────────────────────
function startLive() {
  if (liveTimer) return;
  document.getElementById('live').style.display = 'inline';
  liveTimer = setInterval(doLiveUpdate, 10000);
  // Redraw axis labels every second so relative times ("−5s") count down smoothly
  axisTimer = setInterval(() => {
    if (chart) chart.update('none');
  }, 1000);
}
function stopLive() {
  clearInterval(liveTimer); liveTimer = null;
  clearInterval(axisTimer); axisTimer = null;
  document.getElementById('live').style.display = 'none';
}

// ── Preset button highlight ────────────────────────────────────────────────────
function markBtn(sec) {
  document.querySelectorAll('.btn[data-s]').forEach(b =>
    b.classList.toggle('act', +b.dataset.s === sec));
}

// ── Fetch ──────────────────────────────────────────────────────────────────────
async function apiFetch(from, to) {
  const r = await fetch(`/api/history?from=${Math.floor(from)}&to=${Math.floor(to)}`);
  if (!r.ok) throw new Error('HTTP ' + r.status);
  return r.json();
}

// ── Map API points to Chart.js {x,y} arrays ───────────────────────────────────
function mapPoints(pts) {
  return {
    soc: pts.map(p => ({x: p.t, y: p.s})),
    cur: pts.map(p => ({x: p.t, y: p.c / 100})),
    c:   [0,1,2,3].map(i => pts.map(p => ({x: p.t, y: p.v[i] || null}))),
    u:   pts.map(p => ({x: p.t, y: p.u ? p.u / 1000 : null}))
  };
}

// ── Info bar ───────────────────────────────────────────────────────────────────
function updateInfo(data) {
  const p = data.points;
  if (!p.length) { document.getElementById('info').textContent = 'no data'; return; }
  const lp = p[p.length-1];
  document.getElementById('info').textContent =
    `tier ${data.tier} · ${p.length} pts · ${lp.s}% SOC · ${(lp.c/100).toFixed(2)}A`;
}

// ── Load a time range ──────────────────────────────────────────────────────────
async function loadRange(from, to, winSec) {
  try {
    const data = await apiFetch(from, to);
    nowSec = data.now;
    const pts = data.points;
    if (pts.length) lastTs = pts[pts.length-1].t;

    const m = mapPoints(pts);

    // Always use the REQUESTED window for the axes, not the data extent
    const xmin = from;
    const xmax = to;

    if (!chart) {
      buildChart(m, xmin, xmax);
    } else {
      chart.data.datasets[0].data = m.soc;
      chart.data.datasets[1].data = m.cur;
      chart.data.datasets[2].data = m.u;
      [0,1,2,3].forEach(i => chart.data.datasets[3+i].data = m.c[i]);
      chart.options.scales.x.min = xmin;
      chart.options.scales.x.max = xmax;
      chart.update('none');
    }

    updateInfo(data);
    hideOverlay();
    if (winSec) markBtn(winSec);

    // Live when right edge is within 30s of now
    if (to >= nowSec - 30) startLive(); else stopLive();

  } catch(e) {
    showOverlay('⚠️', 'Failed to load history data.\n' + e.message, true);
  }
}


// ── Live append ────────────────────────────────────────────────────────────────
async function doLiveUpdate() {
  try {
    const data = await apiFetch(lastTs + 1, nowSec + 120);
    nowSec = data.now;
    if (!data.points.length) return;
    const pts = data.points;
    lastTs = pts[pts.length-1].t;
    const m = mapPoints(pts);
    chart.data.datasets[0].data.push(...m.soc);
    chart.data.datasets[1].data.push(...m.cur);
    chart.data.datasets[2].data.push(...m.u);
    [0,1,2,3].forEach(i => chart.data.datasets[3+i].data.push(...m.c[i]));
    chart.options.scales.x.max = nowSec;
    chart.update('none');
    updateInfo(data);
  } catch(e) { console.warn('live update error', e); }
}

// ── Build chart (called once) ──────────────────────────────────────────────────
function buildChart(m, xmin, xmax) {
  const ctx = document.getElementById('c').getContext('2d');
  const base = { type:'line', pointRadius:0, borderWidth:1.5,
                 tension:0.2, spanGaps:false, parsing:false };
  const CELL_COLORS = ['#F59E0B','#FB923C','#A78BFA','#34D399'];

  chart = new Chart(ctx, {
    type: 'line',
    data: { datasets: [
      {...base, label:'SOC %',     data:m.soc, yAxisID:'yS',
                borderColor:'#22C55E', fill:true, backgroundColor:'#22C55E15'},
      {...base, label:'Current A', data:m.cur, yAxisID:'yC',
                borderColor:'#38BDF8', fill:false},
      {...base, label:'Voltage V', data:m.u,   yAxisID:'yU',
                borderColor:'#E879F9', fill:false, borderWidth:1.5,
                hidden: true},
      ...[0,1,2,3].map(i => ({
        ...base, label:`Cell ${i+1}`, data:m.c[i], yAxisID:'yV',
        borderColor:CELL_COLORS[i], borderWidth:1,
        hidden: true
      }))
    ]},
    options: {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      interaction: { mode:'index', intersect:false, axis:'x' },
      scales: {
        x: {
          type: 'linear', min: xmin, max: xmax,
          ticks: { color:'#64748B', maxTicksLimit:6,
                   callback: v => tsLabel(v) },
          grid:  { color:'#1E293B' }
        },
        yS: {
          type:'linear', position:'left', min:0, max:100,
          title:{ display:true, text:'SOC %', color:'#22C55E', font:{size:10} },
          ticks:{ color:'#22C55E', maxTicksLimit:5, callback:v=>v+'%' },
          grid: { color:'#1E293B' }
        },
        yC: {
          type:'linear', position:'right',
          title:{ display:true, text:'A', color:'#38BDF8', font:{size:10} },
          ticks:{ color:'#38BDF8', maxTicksLimit:5,
                  callback:v=>v.toFixed(1) },
          grid: { drawOnChartArea:false }
        },
        yU: {
          type:'linear', position:'right',
          display: 'auto',
          title:{ display:true, text:'V', color:'#E879F9', font:{size:10} },
          ticks:{ color:'#E879F9', maxTicksLimit:5,
                  callback: v => v.toFixed(2) },
          grid: { drawOnChartArea:false }
        },
        yV: {
          type:'linear', position:'right',
          display: 'auto',
          title:{ display:true, text:'mV', color:'#F59E0B', font:{size:10} },
          ticks:{ color:'#94A3B8', maxTicksLimit:5 },
          grid: { drawOnChartArea:false }
        }
      },
      plugins: {
        legend: {
          labels:{ color:'#CBD5E1', boxWidth:10, font:{size:11},
                   padding:8 }
        },
        tooltip: {
          backgroundColor:'#1E293B', borderColor:'#334155',
          borderWidth:1, titleColor:'#94A3B8',
          bodyColor:'#F1F5F9', padding:10,
          callbacks: {
            title: items => 'T ' + tsLabel(items[0].parsed.x),
            label: item => {
              const v = item.parsed.y;
              if (v === null) return null;
              switch(item.datasetIndex) {
                case 1: return ` Current: ${v.toFixed(2)} A`;
                case 2: return ` Voltage: ${v.toFixed(3)} V`;
                default:return ` ${item.dataset.label}: ${v} mV`;
              }
            }
          }
        },
        zoom: {
          zoom: {
            wheel:{ enabled:true }, pinch:{ enabled:true }, mode:'x',
            onZoomComplete: onViewChange
          },
          pan: {
            enabled:true, mode:'x',
            onPanComplete: onViewChange
          }
        }
      }
    }
  });
}

function onViewChange({chart: c}) {
  // Use rAF for smooth 60fps visual update during gesture
  if (!rafPending) {
    rafPending = true;
    requestAnimationFrame(() => {
      rafPending = false;
      if (chart) chart.update('none');
    });
  }
  // Debounced re-fetch 600ms after gesture ends
  clearTimeout(debounce);
  debounce = setTimeout(() => {
    stopLive();
    const {min, max} = c.scales.x;
    loadRange(Math.floor(min), Math.floor(max), null);
  }, 600);
}

// ── Public controls ────────────────────────────────────────────────────────────
async function setWin(sec) {
  lastWinSec = sec;
  markBtn(sec);
  // Always refresh server time so the window is anchored correctly
  try {
    const r = await fetch('/api/now');
    nowSec = (await r.json()).now;
  } catch(e) { /* keep existing nowSec if fetch fails */ }
  const to   = nowSec;
  const from = Math.max(0, to - sec);
  loadRange(from, to, sec);
}

function resetZoom() {
  if (chart) chart.resetZoom();
  setWin(lastWinSec);
}

function retryLoad() { setWin(lastWinSec); }

// ── Bootstrap: load CDN scripts then render ────────────────────────────────────

async function tryLoadSrcs(srcs) {
  for (const src of srcs)
    await loadScript(src);
}

showOverlay('⏳', 'Loading chart library...', false);

tryLoadSrcs(SRCS_LOCAL)
  .catch(() => {
    showOverlay('⏳', 'Local JS not on SD card.\nTrying CDN...', false);
    return tryLoadSrcs(SRCS_CDN);
  })
  .then(async () => {
    Chart.register(window.ChartZoom);
    try {
      showOverlay('⏳', 'Fetching server time...', false);
      const r = await fetch('/api/now');
      nowSec = (await r.json()).now;
    } catch(e) {
      showOverlay('⚠️', 'Could not reach /api/now\n' + e.message, true);
      return;
    }
    setWin(300);
  })
  .catch(e => {
    showOverlay('⚠️',
      'Could not load chart library.\n\nFor AP mode: copy chart.js, hammer.js,\nzoom.js to the SD card root.\n\n' + e.message,
      true);
  });
</script>
</body>
</html>
)rawliteral";


static void handleRoot() {
    s_server.send_P(200, "text/html", DASH);
}

static void handleHistory() {
    s_server.send_P(200, "text/html", HISTORY_PAGE);
}

// ─── Serve a file from SD card ────────────────────────────────────────────────
static void serveSDFile(const char* sdPath, const char* contentType) {
    if (!historySDAvailable()) {
        s_server.send(503, "text/plain", "SD not available");
        return;
    }
    File f = SD.open(sdPath, FILE_READ);
    if (!f) {
        s_server.send(404, "text/plain", "File not found on SD");
        Serial.printf("[WEB] SD file not found: %s\n", sdPath);
        return;
    }
    // One-week cache — browser won't re-fetch until cache expires
    s_server.sendHeader("Cache-Control", "public, max-age=604800");
    s_server.setContentLength(f.size());
    s_server.send(200, contentType, "");

    uint8_t buf[512];
    while (f.available()) {
        int n = f.read(buf, sizeof(buf));
        if (n > 0) s_server.sendContent(reinterpret_cast<const char*>(buf), n);
    }
    f.close();
    Serial.printf("[WEB] Served SD file: %s\n", sdPath);
}

static void handleJsChart()  { serveSDFile("/chart.js",  "application/javascript"); }
static void handleJsHammer() { serveSDFile("/hammer.js", "application/javascript"); }
static void handleJsZoom()   { serveSDFile("/zoom.js",   "application/javascript"); }


// ═══════════════════════════════════════════════════════════════════════════════
// Init / task
// ═══════════════════════════════════════════════════════════════════════════════

void webServerInit() {
    s_server.on("/",            HTTP_GET,  handleRoot);
    s_server.on("/api/data",    HTTP_GET,  handleApiData);
    s_server.on("/api/fet",     HTTP_POST, handleFetControl);
    s_server.on("/config",      HTTP_GET,  handleConfigGet);
    s_server.on("/config/save", HTTP_POST, handleConfigSave);
    s_server.on("/api/history", HTTP_GET,  handleApiHistory);
    s_server.on("/history",     HTTP_GET,  handleHistory);
    s_server.on("/api/now",     HTTP_GET,  handleApiNow);
    s_server.on("/js/chart.js", HTTP_GET,  handleJsChart);
    s_server.on("/js/hammer.js",HTTP_GET,  handleJsHammer);
    s_server.on("/js/zoom.js",  HTTP_GET,  handleJsZoom);



    s_server.onNotFound([]() {
        s_server.send(404, "text/plain", "Not found");
    });
    s_server.begin();
    Serial.println("[WEB] Server started on port 80");
}

void webServerTask() {
    s_server.handleClient();
}

bool webServerIsActive() { return s_active; }
