#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include "HttpServer.h"
#include "config.h"
#include "BMS_process_data.h"
#include "MqttFunctions.h"
#include "EasyFunctions.h"

extern WebServer server;
extern float battery_voltage;
extern bool bms_status;
extern unsigned long bms_last_update_time;

void httpServerInit() {
  server.on("/", handleHttpRoot);
  server.on("/api/data.json", handleHttpApiData);
  server.onNotFound(handleHttpNotFound);
  server.begin();
  Serial.println("HTTP server started on port 80");
}

void handleHttpRoot() {
  server.send(200, "text/html; charset=utf-8", getHtmlContent());
}

void handleHttpNotFound() {
  server.send(404, "text/plain", "Not found");
}


/*
void handleHttpApiData() {
  String json = "{";
  
  // System status
  json += "\"bms_status\":" + String(bms_status ? "true" : "false") + ",";
  json += "\"battery_voltage\":" + String(battery_voltage, 2) + ",";
  json += "\"free_heap\":" + String(ESP.getFreeHeap()) + ",";
  json += "\"max_heap\":" + String(xPortGetMinimumEverFreeHeapSize()) + ",";
  
  // Network info
  json += "\"ip_address\":\"" + IPAddressString(WiFi.localIP()) + "\",";
  json += "\"ssid\":\"" + WiFi.SSID() + "\",";
  json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  
  // Timing
  json += "\"runtime\":" + String(millis()/1000) + ",";
  json += "\"last_update\":" + String(bms_last_update_time/1000) + ",";
  
  if(bms_status) {
    // Pack info
    json += "\"voltage\":" + String(packBasicInfo.Volts) + ",";
    json += "\"current\":" + String(packBasicInfo.Amps) + ",";
    json += "\"power\":" + String(packBasicInfo.Watts) + ",";
    json += "\"num_cells\":" + String(packCellInfo.NumOfCells) + ",";
    json += "\"soc\":" + String(packBasicInfo.CapacityRemainPercent) + ",";
    json += "\"temp1\":" + String(packBasicInfo.Temp1) + ",";
    json += "\"temp2\":" + String(packBasicInfo.Temp2) + ",";
    
    // Cell info
    json += "\"cell_min\":" + String(packCellInfo.CellMin) + ",";
    json += "\"cell_max\":" + String(packCellInfo.CellMax) + ",";
    json += "\"cell_diff\":" + String(packCellInfo.CellDiff) + ",";
    json += "\"cell_avg\":" + String(packCellInfo.CellAvg) + ",";
    json += "\"cell_voltages\":[";
    for(int i = 0; i < packCellInfo.NumOfCells; i++) {
      json += String(packCellInfo.CellVolt[i]);
      if(i < packCellInfo.NumOfCells - 1) json += ",";
    }
    json += "],";
    
    // Balance info
    json += "\"balance_code_low\":" + String(packBasicInfo.BalanceCodeLow) + ",";
    json += "\"balance_code_high\":" + String(packBasicInfo.BalanceCodeHigh) + ",";
    json += "\"mosfet_status\":" + String(packBasicInfo.MosfetStatus);
  } else {
    json += "\"voltage\":0,\"current\":0,\"power\":0,\"num_cells\":0,\"soc\":0,\"temp1\":0,\"temp2\":0,\"cell_min\":0,\"cell_max\":0,\"cell_diff\":0,\"cell_avg\":0,\"cell_voltages\":[],\"balance_code_low\":0,\"balance_code_high\":0,\"mosfet_status\":0";
  }
  
  json += "}";
  
  server.send(200, "application/json", json);
} */

String getHtmlContent() {
  String html = R"EOF(
<!DOCTYPE html>
<html>
<head>
  <title>BMS Monitor - )EOF";
  html += String(NODE_NAME);
  html += R"EOF(</title>
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <style>
    * {
      margin: 0;
      padding: 0;
      box-sizing: border-box;
    }
    body {
      font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif;
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      min-height: 100vh;
      padding: 20px;
    }
    .container {
      max-width: 1000px;
      margin: 0 auto;
    }
    .header {
      text-align: center;
      color: white;
      margin-bottom: 30px;
    }
    .header h1 {
      font-size: 2.5em;
      margin-bottom: 10px;
    }
    .header p {
      font-size: 1.1em;
      opacity: 0.9;
    }
    .grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
      gap: 20px;
      margin-bottom: 30px;
    }
    .card {
      background: white;
      border-radius: 10px;
      padding: 20px;
      box-shadow: 0 4px 6px rgba(0, 0, 0, 0.1);
      transition: transform 0.2s;
    }
    .card:hover {
      transform: translateY(-5px);
      box-shadow: 0 8px 12px rgba(0, 0, 0, 0.2);
    }
    .card h3 {
      color: #333;
      margin-bottom: 15px;
      font-size: 1em;
      text-transform: uppercase;
      letter-spacing: 1px;
      border-bottom: 2px solid #667eea;
      padding-bottom: 10px;
    }
    .card-value {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin: 12px 0;
      padding: 8px 0;
      border-bottom: 1px solid #eee;
    }
    .card-value:last-child {
      border-bottom: none;
      margin-bottom: 0;
    }
    .card-label {
      color: #666;
      font-weight: 600;
      font-size: 0.9em;
    }
    .card-data {
      color: #333;
      font-weight: 700;
      font-size: 1.1em;
    }
    .status-online {
      color: #22c55e;
    }
    .status-offline {
      color: #ef4444;
    }
    .cell-voltages {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(60px, 1fr));
      gap: 8px;
      margin-top: 10px;
    }
    .cell-bar {
      display: flex;
      flex-direction: column;
      align-items: center;
      padding: 8px;
      background: #f5f5f5;
      border-radius: 5px;
      font-size: 0.85em;
    }
    .cell-bar-value {
      font-weight: 700;
      color: #333;
      margin-bottom: 5px;
    }
    .cell-bar-name {
      color: #999;
      font-size: 0.8em;
    }
    .full-width {
      grid-column: 1 / -1;
    }
    .progress-bar {
      width: 100%;
      height: 30px;
      background: #e5e7eb;
      border-radius: 15px;
      overflow: hidden;
      margin-top: 5px;
    }
    .progress-fill {
      height: 100%;
      background: linear-gradient(90deg, #667eea, #764ba2);
      display: flex;
      align-items: center;
      justify-content: center;
      color: white;
      font-weight: 700;
      font-size: 0.9em;
      transition: width 0.3s;
    }
    .footer {
      text-align: center;
      color: white;
      margin-top: 30px;
      font-size: 0.9em;
      opacity: 0.8;
    }
    .refresh-info {
      text-align: center;
      color: white;
      margin-bottom: 20px;
      font-size: 0.95em;
    }
    .status-badge {
      display: inline-block;
      padding: 4px 12px;
      border-radius: 20px;
      font-size: 0.85em;
      font-weight: 600;
    }
    .status-badge.online {
      background: #dcfce7;
      color: #166534;
    }
    .status-badge.offline {
      background: #fee2e2;
      color: #991b1b;
    }
  </style>
</head>
<body>
  <div class="container">
    <div class="header">
      <h1>🔋 BMS Monitor</h1>
      <p>)EOF";
  html += String(NODE_NAME);
  html += R"EOF(</p>
    </div>

    <div class="refresh-info">
      <span>Device Uptime: <span id="uptime">Loading...</span></span>
      <span> | Auto-refresh every 5 seconds</span>
    </div>

    <div class="grid">
      <!-- System Status -->
      <div class="card">
        <h3>System Status</h3>
        <div class="card-value">
          <span class="card-label">BMS Status</span>
          <span class="card-data" id="bmsStatus"></span>
        </div>
        <div class="card-value">
          <span class="card-label">Battery Voltage</span>
          <span class="card-data" id="batteryVoltage">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Free Heap</span>
          <span class="card-data" id="freeHeap">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Max Heap</span>
          <span class="card-data" id="maxHeap">-</span>
        </div>
      </div>

      <!-- Network Info -->
      <div class="card">
        <h3>Network</h3>
        <div class="card-value">
          <span class="card-label">IP Address</span>
          <span class="card-data" id="ipAddress">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">SSID</span>
          <span class="card-data" id="ssid">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">RSSI</span>
          <span class="card-data" id="rssi">-</span>
        </div>
      </div>

      <!-- Pack Info -->
      <div class="card">
        <h3>Pack Info</h3>
        <div class="card-value">
          <span class="card-label">Voltage</span>
          <span class="card-data" id="voltage">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Current</span>
          <span class="card-data" id="current">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Power</span>
          <span class="card-data" id="power">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Cell Count</span>
          <span class="card-data" id="cellCount">-</span>
        </div>
      </div>

      <!-- Battery Stats -->
      <div class="card">
        <h3>Battery Stats</h3>
        <div class="card-value">
          <span class="card-label">State of Charge</span>
          <span class="card-data" id="soc">-</span>
        </div>
        <div class="progress-bar">
          <div class="progress-fill" id="socBar" style="width: 0%;">0%</div>
        </div>
        <div class="card-value">
          <span class="card-label">Temperature 1</span>
          <span class="card-data" id="temp1">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Temperature 2</span>
          <span class="card-data" id="temp2">-</span>
        </div>
      </div>

      <!-- Cell Info -->
      <div class="card">
        <h3>Cell Voltages</h3>
        <div class="card-value">
          <span class="card-label">Min</span>
          <span class="card-data" id="cellMin">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Max</span>
          <span class="card-data" id="cellMax">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Difference</span>
          <span class="card-data" id="cellDiff">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Average</span>
          <span class="card-data" id="cellAvg">-</span>
        </div>
        <div class="cell-voltages" id="cellBars"></div>
      </div>

      <!-- Balance Info -->
      <div class="card">
        <h3>Balance Status</h3>
        <div class="card-value">
          <span class="card-label">Balance Code Low</span>
          <span class="card-data" id="balanceCodeLow">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Balance Code High</span>
          <span class="card-data" id="balanceCodeHigh">-</span>
        </div>
        <div class="card-value">
          <span class="card-label">Mosfet Status</span>
          <span class="card-data" id="mosfetStatus">-</span>
        </div>
      </div>
    </div>

    <div class="footer">
      <p>Dumbo BMS Interface | Last updated: <span id="updateTime">-</span></p>
    </div>
  </div>

  <script>
    async function updateData() {
      try {
        const response = await fetch('/api/data.json');
        const data = await response.json();
        
        // System Status
        document.getElementById('bmsStatus').innerHTML = 
          `<span class="status-badge ${data.bms_status ? 'online' : 'offline'}">
            ${data.bms_status ? '🟢 Online' : '🔴 Offline'}
          </span>`;
        document.getElementById('batteryVoltage').textContent = data.battery_voltage.toFixed(2) + 'V';
        document.getElementById('freeHeap').textContent = (data.free_heap / 1024).toFixed(1) + 'KB';
        document.getElementById('maxHeap').textContent = (data.max_heap / 1024).toFixed(1) + 'KB';
        
        // Network
        document.getElementById('ipAddress').textContent = data.ip_address;
        document.getElementById('ssid').textContent = data.ssid;
        document.getElementById('rssi').textContent = data.rssi + ' dBm';
        
        // Pack Info
        if (data.bms_status) {
          document.getElementById('voltage').textContent = (data.voltage / 1000).toFixed(2) + 'V';
          document.getElementById('current').textContent = (data.current / 1000).toFixed(2) + 'A';
          document.getElementById('power').textContent = data.power + 'W';
          document.getElementById('cellCount').textContent = data.num_cells;
          
          // Battery Stats
          document.getElementById('soc').textContent = data.soc.toFixed(0) + '%';
          document.getElementById('socBar').style.width = data.soc + '%';
          document.getElementById('socBar').textContent = data.soc.toFixed(0) + '%';
          document.getElementById('temp1').textContent = (data.temp1 / 10).toFixed(1) + '°C';
          document.getElementById('temp2').textContent = (data.temp2 / 10).toFixed(1) + '°C';
          
          // Cell Info
          document.getElementById('cellMin').textContent = (data.cell_min / 1000).toFixed(3) + 'V';
          document.getElementById('cellMax').textContent = (data.cell_max / 1000).toFixed(3) + 'V';
          document.getElementById('cellDiff').textContent = (data.cell_diff).toFixed(0) + 'mV';
          document.getElementById('cellAvg').textContent = (data.cell_avg / 1000).toFixed(3) + 'V';
          
          // Cell Bars
          let cellBarsHtml = '';
          for (let i = 0; i < data.num_cells; i++) {
            const voltage = data.cell_voltages[i];
            cellBarsHtml += `<div class="cell-bar">
              <div class="cell-bar-value">${(voltage / 1000).toFixed(2)}</div>
              <div class="cell-bar-name">C${i + 1}</div>
            </div>`;
          }
          document.getElementById('cellBars').innerHTML = cellBarsHtml;
          
          // Balance Info
          document.getElementById('balanceCodeLow').textContent = '0x' + data.balance_code_low.toString(16).toUpperCase();
          document.getElementById('balanceCodeHigh').textContent = '0x' + data.balance_code_high.toString(16).toUpperCase();
          document.getElementById('mosfetStatus').textContent = '0x' + data.mosfet_status.toString(16).toUpperCase();
        }
        
        // Update time and uptime
        const now = new Date();
        document.getElementById('updateTime').textContent = now.toLocaleTimeString();
        
        // Calculate and display uptime
        const uptimeSeconds = data.runtime;
        const days = Math.floor(uptimeSeconds / 86400);
        const hours = Math.floor((uptimeSeconds % 86400) / 3600);
        const minutes = Math.floor((uptimeSeconds % 3600) / 60);
        const seconds = uptimeSeconds % 60;
        
        let uptimeStr = '';
        if (days > 0) uptimeStr += days + 'd ';
        if (hours > 0 || days > 0) uptimeStr += hours + 'h ';
        if (minutes > 0 || hours > 0 || days > 0) uptimeStr += minutes + 'm ';
        uptimeStr += seconds + 's';
        
        document.getElementById('uptime').textContent = uptimeStr;
        
      } catch (error) {
        console.error('Error fetching data:', error);
      }
    }
    
    // Update on load and every 5 seconds
    updateData();
    setInterval(updateData, 5000);
  </script>
</body>
</html>
)EOF";
  
  return html;
}
