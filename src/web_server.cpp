#include "web_server.h"
#include "config_store.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "soc_limiter.h"
#include "wifi_manager.h"
#include <WebServer.h>
#include <ArduinoJson.h>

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
        bmsSetChargeFet(on);
        changed = true;
    }
    if (s_server.hasArg("discharge")) {
        bool on = s_server.arg("discharge") == "1";
        Serial.printf("[WEB] FET discharge -> %s\n", on ? "ON" : "OFF");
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
    page += F("<label>AP Password</label><input type='password' name='apPassword' maxlength='31' value='");
    page += String(c.apPassword);
    page += F("'>");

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
    configSave();
    socLimiterApplyConfig();
    wifiApplyConfig();   // apply new WiFi mode immediately
    s_server.send(200, "text/plain", "OK");
    
    Serial.println("[WEB] Config saved via web UI");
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
</body></html>)HTMLEOF";

static void handleRoot() {
    s_server.send_P(200, "text/html", DASH);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Init / task
// ═══════════════════════════════════════════════════════════════════════════════

void webServerInit() {
    s_server.on("/",            HTTP_GET,  handleRoot);
    s_server.on("/api/data",    HTTP_GET,  handleApiData);
    s_server.on("/api/fet",     HTTP_POST, handleFetControl);
    s_server.on("/config",      HTTP_GET,  handleConfigGet);
    s_server.on("/config/save", HTTP_POST, handleConfigSave);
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
