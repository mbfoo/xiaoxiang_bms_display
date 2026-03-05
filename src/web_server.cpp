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
    uint32_t days = sec  / 86400; sec  %= 86400;
    uint32_t h    = sec  / 3600;  sec  %= 3600;
    uint32_t m    = sec  / 60;    sec  %= 60;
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
        case WifiState::IDLE:           return "Idle";
        case WifiState::STA_CONNECTING: return "Connecting";
        case WifiState::STA_CONNECTED:  return "Connected";
        case WifiState::AP_STARTING:    return "AP Starting";
        case WifiState::AP_ACTIVE:      return "AP Active";
        case WifiState::AP_SCANNING:    return "Scanning";
        case WifiState::AP_STA_FOUND:   return "Network Found";
        default:                        return "Unknown";
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// JSON data API  —  GET /api/data
// ═══════════════════════════════════════════════════════════════════════════════

static void handleApiData() {
    StaticJsonDocument<1024> doc;

    // ── BMS basic ─────────────────────────────────────────────────────────────
    const BmsData& bms = bmsGetData();
    JsonObject jBms    = doc.createNestedObject("bms");
    jBms["connected"]  = (bmsGetState() == BmsState::CONNECTED);
    jBms["dataValid"]  = bmsIsDataValid();

    if (bmsIsDataValid()) {
        const BmsBasicInfo& b = bms.basic;
        jBms["voltage"]       = serialized(String(b.totalVoltage_V,    2));
        jBms["current"]       = serialized(String(b.current_A,         2));
        jBms["soc"]           = b.stateOfCharge_pct;
        jBms["remainCap"]     = serialized(String(b.remainCapacity_Ah, 2));
        jBms["nominalCap"]    = serialized(String(b.nominalCapacity_Ah,2));
        jBms["cycles"]        = b.cycleCount;
        jBms["chargeFet"]     = (bool)(b.fetStatus & 0x01);
        jBms["dischargeFet"]  = (bool)(b.fetStatus & 0x02);
        jBms["protection"]    = b.protectionStatus;

        JsonArray jTemps      = jBms.createNestedArray("temps");
        for (uint8_t i = 0; i < b.numNTC && i < 8; i++)
            jTemps.add(serialized(String(b.temperature_C[i], 1)));

        JsonArray jCells      = jBms.createNestedArray("cells");
        if (bms.cells.valid)
            for (uint8_t i = 0; i < bms.cells.cellCount; i++)
                jCells.add(bms.cells.cellVoltage_mV[i]);
    }

    // ── Estimator ─────────────────────────────────────────────────────────────
    JsonObject jEst         = doc.createNestedObject("estimator");
    jEst["valid"]           = batEstIsValid();
    if (batEstIsValid()) {
        const BatEstimate& e  = batEstGet();
        jEst["filteredCurrent"] = serialized(String(e.filteredCurrent_A, 3));
        jEst["power"]           = serialized(String(e.power_W,           1));
        jEst["remainEnergy"]    = serialized(String(e.remainingEnergy_Wh,1));
        jEst["energyToFull"]    = serialized(String(e.energyToFull_Wh,   1));

        jEst["dischargeTimeValid"] = e.dischargeTimeValid;
        jEst["dischargeTimeSec"]   = e.remainingDischargeTime_s;
        jEst["dischargeTimeStr"]   = formatTime(e.remainingDischargeTime_s);

        jEst["chargeTimeValid"]    = e.chargeTimeValid;
        jEst["chargeTimeSec"]      = e.remainingChargeTime_s;
        jEst["chargeTimeStr"]      = formatTime(e.remainingChargeTime_s);
    }

    // ── SOC limiter ───────────────────────────────────────────────────────────
    JsonObject jLim          = doc.createNestedObject("socLimiter");
    jLim["enabled"]          = configGetSocLimitEnabled();
    jLim["limiting"]         = socLimiterIsLimiting();
    jLim["state"]            = socLimiterStateStr();
    jLim["threshold"]        = socLimiterGetThreshold();
    jLim["resumeAt"]         = socLimiterGetResumeAt();

    // ── WiFi ──────────────────────────────────────────────────────────────────
    JsonObject jWifi         = doc.createNestedObject("wifi");
    jWifi["state"]           = wifiStateStr();
    jWifi["staConnected"]    = wifiIsStaConnected();
    jWifi["staIp"]           = wifiGetStaIp();
    jWifi["ssid"]            = wifiGetSsid();
    jWifi["rssi"]            = wifiGetRssi();
    jWifi["apActive"]        = wifiIsApActive();
    jWifi["apClients"]       = wifiApClientCount();

    // ── MCU ───────────────────────────────────────────────────────────────────
    JsonObject jMcu          = doc.createNestedObject("mcu");
    jMcu["uptime"]           = uptimeString();
    jMcu["freeHeap"]         = ESP.getFreeHeap();
    jMcu["heapSize"]         = ESP.getHeapSize();
    jMcu["cpuFreqMHz"]       = ESP.getCpuFreqMHz();
    jMcu["flashSize"]        = ESP.getFlashChipSize();
    jMcu["sdkVersion"]       = ESP.getSdkVersion();

    String json;
    serializeJson(doc, json);
    s_server.send(200, "application/json", json);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Config GET  —  GET /config
// ═══════════════════════════════════════════════════════════════════════════════

static void handleConfigGet() {
    // Config page is a straightforward HTML form
    // Values are injected server-side on load; saves go to POST /config/save
    const ConfigData& c = configGet();
    String page;
    page.reserve(4096);

    page += F(R"(<!DOCTYPE html><html lang="en"><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>BMS – Configuration</title>
<style>
  body{font-family:sans-serif;background:#1a1a2e;color:#eee;margin:0;padding:20px}
  h1{color:#e94560;margin-bottom:4px}
  a{color:#0f3460;background:#e94560;padding:6px 14px;border-radius:4px;
    text-decoration:none;display:inline-block;margin-bottom:20px}
  form{background:#16213e;padding:24px;border-radius:8px;max-width:520px}
  label{display:block;margin-top:14px;font-size:.85em;color:#aaa}
  input[type=text],input[type=password],input[type=number]{
    width:100%;box-sizing:border-box;padding:8px;margin-top:4px;
    background:#0f3460;border:1px solid #e94560;border-radius:4px;color:#eee}
  .row{display:flex;align-items:center;gap:12px;margin-top:14px}
  .row input[type=checkbox]{width:18px;height:18px;accent-color:#e94560}
  .row label{margin:0}
  button{margin-top:22px;padding:10px 28px;background:#e94560;color:#fff;
         border:none;border-radius:4px;cursor:pointer;font-size:1em}
  button:hover{background:#c73652}
  .banner{padding:10px 16px;border-radius:4px;margin-bottom:16px;display:none}
  .ok{background:#1b5e20}.err{background:#7f0000}
</style></head><body>
<h1>⚙️ Configuration</h1>
<a href="/">← Dashboard</a>
<div id="banner" class="banner"></div>
<form id="cfg">
  <label>WiFi SSID</label>
  <input type="text" name="wifiSsid" maxlength="63" value=")");
    page += String(c.wifiSsid);
    page += F(R"(">
  <label>WiFi Password</label>
  <input type="password" name="wifiPassword" maxlength="63" value=")");
    page += String(c.wifiPassword);
    page += F(R"(">
  <label>BMS Device Name (partial BLE name)</label>
  <input type="text" name="bmsDeviceName" maxlength="31" value=")");
    page += String(c.bmsDeviceName);
    page += F(R"(">
  <label>MQTT Server</label>
  <input type="text" name="mqttServer" maxlength="63" value=")");
    page += String(c.mqttServer);
    page += F(R"(">
  <label>MQTT Topic</label>
  <input type="text" name="mqttTopic" maxlength="63" value=")");
    page += String(c.mqttTopic);
    page += F(R"(">
  <label>Max Charge SOC (%)</label>
  <input type="number" name="maxChargeSoc" min="1" max="100" value=")");
    page += String(c.maxChargeSoc);
    page += F(R"(">
  <div class="row">
    <input type="checkbox" name="socLimitEnabled" id="socLim")");
    if (c.socLimitEnabled) page += F(" checked");
    page += F(R"(>
    <label for="socLim">Enable SOC charge limit</label>
  </div>
  <button type="submit">💾 Save to EEPROM</button>
</form>
<script>
document.getElementById('cfg').addEventListener('submit', async e => {
  e.preventDefault();
  const fd = new FormData(e.target);
  const body = new URLSearchParams();
  ['wifiSsid','wifiPassword','bmsDeviceName','mqttServer','mqttTopic','maxChargeSoc']
    .forEach(k => body.append(k, fd.get(k) || ''));
  body.append('socLimitEnabled', document.getElementById('socLim').checked ? '1' : '0');
  const r = await fetch('/config/save', {method:'POST',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body: body.toString()});
  const b = document.getElementById('banner');
  if (r.ok) { b.textContent='✅ Saved!'; b.className='banner ok'; }
  else       { b.textContent='❌ Save failed'; b.className='banner err'; }
  b.style.display='block';
  setTimeout(()=>b.style.display='none', 3000);
});
</script></body></html>)");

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
    configSave();
    socLimiterApplyConfig();   // reflect new limit immediately

    Serial.println("[WEB] Config saved via web UI");
    s_server.send(200, "text/plain", "OK");
}

// ═══════════════════════════════════════════════════════════════════════════════
// Dashboard  —  GET /
// ═══════════════════════════════════════════════════════════════════════════════

static void handleRoot() {
    // The dashboard shell is sent once. JavaScript polls /api/data every 5 s.
    static const char DASH[] PROGMEM = R"(<!DOCTYPE html>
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
</style>
</head><body>
<h1>⚡ BMS Monitor</h1>
<div class="subtitle">Auto-refreshes every 5 s &nbsp;|&nbsp;
  <a class="btn" href="/config">⚙️ Configuration</a></div>

<!-- Hero row -->
<div class="grid" id="hero">
  <div class="card" id="card-soc">
    <h2>State of Charge</h2>
    <div class="highlight" id="soc">--</div>
    <div class="sub" id="soc-bar-wrap">
      <div style="background:#0f3460;border-radius:4px;height:8px;margin-top:6px">
        <div id="soc-bar" style="background:#e94560;height:8px;border-radius:4px;width:0%;transition:width .5s"></div>
      </div>
    </div>
  </div>
  <div class="card">
    <h2>Current &amp; Power</h2>
    <div class="highlight" id="current">--</div>
    <div class="sub" id="power">--</div>
    <div class="sub" id="current-filtered" style="margin-top:4px">--</div>
  </div>
  <div class="card">
    <h2>⏱ Remaining Time</h2>
    <div id="time-discharge" class="kv"><span class="k">Discharge</span><span class="v" id="td">--</span></div>
    <div id="time-charge"    class="kv"><span class="k">Charge</span>   <span class="v" id="tc">--</span></div>
    <div class="kv"><span class="k">Energy left</span><span class="v" id="e-remain">--</span></div>
    <div class="kv"><span class="k">To full</span>    <span class="v" id="e-full">--</span></div>
  </div>
</div>

<!-- Detail cards -->
<div class="grid" style="margin-top:12px">
  <div class="card">
    <h2>🔋 Pack</h2>
    <div class="kv"><span class="k">Voltage</span>      <span class="v" id="voltage">--</span></div>
    <div class="kv"><span class="k">Remain cap</span>   <span class="v" id="rem-cap">--</span></div>
    <div class="kv"><span class="k">Nominal cap</span>  <span class="v" id="nom-cap">--</span></div>
    <div class="kv"><span class="k">Cycles</span>       <span class="v" id="cycles">--</span></div>
    <div class="kv"><span class="k">Protection</span>   <span class="v" id="protect">--</span></div>
    <div class="kv"><span class="k">Charge FET</span>   <span class="v" id="cfet">--</span></div>
    <div class="kv"><span class="k">Discharge FET</span><span class="v" id="dfet">--</span></div>
  </div>
  <div class="card">
    <h2>🌡 Temperature</h2>
    <div id="temps"></div>
  </div>
  <div class="card">
    <h2>🛡 SOC Limiter</h2>
    <div class="kv"><span class="k">State</span>     <span class="v" id="lim-state">--</span></div>
    <div class="kv"><span class="k">Threshold</span> <span class="v" id="lim-thr">--</span></div>
    <div class="kv"><span class="k">Resume at</span> <span class="v" id="lim-res">--</span></div>
  </div>
  <div class="card">
    <h2>📶 WiFi</h2>
    <div class="kv"><span class="k">State</span>      <span class="v" id="wifi-state">--</span></div>
    <div class="kv"><span class="k">SSID</span>       <span class="v" id="wifi-ssid">--</span></div>
    <div class="kv"><span class="k">IP</span>         <span class="v" id="wifi-ip">--</span></div>
    <div class="kv"><span class="k">RSSI</span>       <span class="v" id="wifi-rssi">--</span></div>
    <div class="kv"><span class="k">AP active</span> <span class="v" id="wifi-ap">--</span></div>
    <div class="kv"><span class="k">AP clients</span><span class="v" id="wifi-apc">--</span></div>
  </div>
  <div class="card">
    <h2>🖥 Microcontroller</h2>
    <div class="kv"><span class="k">Uptime</span>     <span class="v" id="uptime">--</span></div>
    <div class="kv"><span class="k">Free heap</span>  <span class="v" id="heap">--</span></div>
    <div class="kv"><span class="k">CPU</span>        <span class="v" id="cpu">--</span></div>
    <div class="kv"><span class="k">Flash</span>      <span class="v" id="flash">--</span></div>
    <div class="kv"><span class="k">SDK</span>        <span class="v" id="sdk">--</span></div>
  </div>
  <div class="card" id="card-cells">
    <h2>🔲 Cell Voltages</h2>
    <div class="cells" id="cells"></div>
  </div>
</div>

<div id="ticker">Waiting for first update...</div>

<script>
const $ = id => document.getElementById(id);
const badge = (on, onTxt='ON', offTxt='OFF') =>
  `<span class="badge ${on?'on':'off'}">${on?onTxt:offTxt}</span>`;
const fmt = (v, unit) => v !== undefined ? `${v} ${unit}` : '--';

async function refresh() {
  let d;
  try {
    const r = await fetch('/api/data');
    if (!r.ok) throw new Error(r.status);
    d = await r.json();
  } catch(e) {
    $('ticker').textContent = '⚠ Fetch error: ' + e;
    return;
  }

  const bms = d.bms || {};
  const est = d.estimator || {};
  const lim = d.socLimiter || {};
  const wifi = d.wifi || {};
  const mcu = d.mcu || {};

  // SOC hero
  const soc = bms.soc ?? '--';
  $('soc').textContent = soc !== '--' ? soc + ' %' : '--';
  $('soc-bar').style.width = (soc !== '--' ? soc : 0) + '%';

  // Current / power
  if (bms.dataValid) {
    const cur = parseFloat(bms.current);
    $('current').textContent = bms.current + ' A';
    $('current').className = 'highlight ' + (cur < -0.5 ? 'err' : cur > 0.5 ? 'ok' : '');
    $('power').textContent = est.power ? est.power + ' W' : '--';
    $('current-filtered').textContent = est.filteredCurrent
      ? 'Filtered: ' + est.filteredCurrent + ' A' : '';
  }

  // Time estimates
  $('td').textContent = est.dischargeTimeValid ? est.dischargeTimeStr : 'N/A';
  $('tc').textContent = est.chargeTimeValid    ? est.chargeTimeStr    : 'N/A';
  $('e-remain').textContent = est.remainEnergy  ? est.remainEnergy  + ' Wh' : '--';
  $('e-full').textContent   = est.energyToFull  ? est.energyToFull  + ' Wh' : '--';

  // Pack
  $('voltage').textContent  = bms.voltage  ? bms.voltage  + ' V'  : '--';
  $('rem-cap').textContent  = bms.remainCap ? bms.remainCap + ' Ah' : '--';
  $('nom-cap').textContent  = bms.nominalCap? bms.nominalCap+ ' Ah' : '--';
  $('cycles').textContent   = bms.cycles  ?? '--';
  $('protect').textContent  = bms.protection !== undefined
    ? (bms.protection === 0 ? '✅ None' : '⚠ 0x' + bms.protection.toString(16).toUpperCase()) : '--';
  $('cfet').innerHTML  = bms.dataValid ? badge(bms.chargeFet)    : '--';
  $('dfet').innerHTML  = bms.dataValid ? badge(bms.dischargeFet) : '--';

  // Temperatures
  const tb = $('temps');
  tb.innerHTML = '';
  (bms.temps || []).forEach((t, i) => {
    const d = document.createElement('div');
    d.className = 'kv';
    d.innerHTML = `<span class="k">Sensor ${i}</span><span class="v">${t} °C</span>`;
    tb.appendChild(d);
  });
  if (!bms.temps || bms.temps.length === 0)
    tb.innerHTML = '<span style="color:#555">No data</span>';

  // Cells
  const cb = $('cells');
  cb.innerHTML = '';
  let minV = Infinity, maxV = 0;
  (bms.cells || []).forEach(v => { if(v<minV) minV=v; if(v>maxV) maxV=v; });
  (bms.cells || []).forEach((v, i) => {
    const el = document.createElement('div');
    el.className = 'cell';
    const cls = v === minV && minV !== maxV ? 'err' : v === maxV && minV !== maxV ? 'ok' : '';
    el.innerHTML = `<div style="font-size:.7em;color:#aaa">C${i+1}</div>
                    <div class="cv ${cls}">${v}</div>
                    <div style="font-size:.7em;color:#aaa">mV</div>`;
    cb.appendChild(el);
  });
  if (!bms.cells || bms.cells.length === 0)
    cb.innerHTML = '<span style="color:#555">No data</span>';

  // SOC limiter
  $('lim-state').innerHTML = lim.limiting
    ? '<span class="badge warn">' + (lim.state||'--') + '</span>'
    : (lim.state || '--');
  $('lim-thr').textContent = lim.threshold !== undefined ? lim.threshold + ' %' : '--';
  $('lim-res').textContent = lim.resumeAt  !== undefined ? lim.resumeAt  + ' %' : '--';

  // WiFi
  $('wifi-state').textContent = wifi.state || '--';
  $('wifi-ssid').textContent  = wifi.ssid  || '--';
  $('wifi-ip').textContent    = wifi.staIp || '--';
  $('wifi-rssi').textContent  = wifi.rssi  !== undefined ? wifi.rssi + ' dBm' : '--';
  $('wifi-ap').innerHTML      = badge(wifi.apActive, 'Yes', 'No');
  $('wifi-apc').textContent   = wifi.apClients ?? '--';

  // MCU
  $('uptime').textContent = mcu.uptime || '--';
  $('heap').textContent   = mcu.freeHeap
    ? Math.round(mcu.freeHeap/1024) + ' KB / ' + Math.round(mcu.heapSize/1024) + ' KB' : '--';
  $('cpu').textContent    = mcu.cpuFreqMHz ? mcu.cpuFreqMHz + ' MHz' : '--';
  $('flash').textContent  = mcu.flashSize  ? Math.round(mcu.flashSize/1048576) + ' MB' : '--';
  $('sdk').textContent    = mcu.sdkVersion || '--';

  $('ticker').textContent = '🔄 Last update: ' + new Date().toLocaleTimeString();
}

refresh();
setInterval(refresh, 5000);
</script>
</body></html>)";

    s_server.send_P(200, "text/html", DASH);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Init / task
// ═══════════════════════════════════════════════════════════════════════════════

void webServerInit() {
    s_server.on("/",            HTTP_GET,  handleRoot);
    s_server.on("/api/data",    HTTP_GET,  handleApiData);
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
