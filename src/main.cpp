/*
 * Xiaoxiang BMS to MQTT via WiFi with HTTP Interface
 * by Bas Vermulst - https://github.com/BeaverUI/ESP32-BluetoothBMS2MQTT
 * Enhanced with HTTP interface, periodic BLE polling, and watchdog timer
 * 
 * Based on original work from https://github.com/kolins-cz/Smart-BMS-Bluetooth-ESP32/blob/master/README.md
 * 
 
   === configuring ===
   Using the #define parameters in the CONFIGURATION section, do the following:
   1) configure WiFi via WIFI_SSID and WIFI_PASSWORD
   2) configure MQTT broker via MQTTSERVER
   3) set unique node name via NODE_NAME
   4) ensure the BMS settings are OK. You can verify the name and address using the "BLE Scanner" app on an Android phone.
   

   === compiling ===
   1) Add ESP-WROVER to the board manager:
   - File --> Preferences, add to board manager URLs: https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   - Then, Tools --> Board --> Board manager... --> install ESP32 package v2.0.3 or later.
   

   2) Install required libraries:
   - MQTT (by Joel Gaehwiler)
   Install via "Manage Libraries..." under Tools.

   3) Configure board:
   Select Tools --> Board --> "ESP32 Arduino" --> "ESP WRover module"

   4) Connect board via USB.
   
   5) Configure programming options:
   Select appropriate programming port under Tools --> Port
   Select correct partitioning: 1.9MB app (with OTA) or 2MB app with 2 MB SPIFFS - otherwise it won't fit

   6) Program and go!
 
 */
 
#include <Arduino.h>
#include "config.h"

// ==== MAIN CODE ====
#include "datatypes.h" // for brevity the BMS stuff is in this file
#include "BLE.h"
#include "BMS_process_data.h"
#include "EasyFunctions.h"
#include "MqttFunctions.h"
#include "HttpServer.h"
#include "Watchdog.h"

#include <WiFi.h> // for WiFi
#include <BLEDevice.h> // for BLE
#include <MQTT.h> // for MQTT
#include <WiFiClient.h> // for MQTT
#include <WebServer.h> // for HTTP server

#include <driver/adc.h> // to read ESP battery voltage
#include <rom/rtc.h> // to get reset reason

// Create global WebServer instance
WebServer server(80);

WiFiClient wificlient_mqtt;
MQTTClient mqttclient;

// Other stuff
float battery_voltage=0; // internal battery voltage

void getEspBatteryVoltage(void);
void handleMQTTreceive(String &topic, String &payload);
void handleMQTT(void);
String GetResetReason(int core);

void setup(){
  Serial.begin(115200);
  delay(500);
  Serial.println("\n\n=== BMS Interface Starting ===\n");
  
  // Initialize watchdog (30 second timeout)
  watchdogInit(30000);
  Serial.println("Watchdog initialized");
  
  // Start networking
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  int wifi_attempts = 0;
  while (WiFi.status() != WL_CONNECTED && wifi_attempts < 20) {
    Serial.print(".");
    delay(500);
    watchdogFeed();
    wifi_attempts++;
  }
  
  if(WiFi.status() == WL_CONNECTED) {
    Serial.println(" Connected!");
    Serial.println("IP address: " + IPAddressString(WiFi.localIP()));
  } else {
    Serial.println(" Failed to connect!");
  }
  
  getEspBatteryVoltage();

  // Start MQTT
  mqttclient.begin(MQTTSERVER, wificlient_mqtt);
  mqttclient.onMessage(handleMQTTreceive);
  MQTTconnect();
  
  // Start HTTP Server
  httpServerInit();
  
  // Do initial BLE gathering
  Serial.println("Performing initial BLE data gathering...");
  bleGatherPackets();
  
  Serial.println("Setup complete!");
  watchdogFeed();
}


// === Main stuff ====
void loop(){
  watchdogFeed();
  
  // Handle HTTP requests
  server.handleClient();
  
  // Periodic BLE polling every 2 seconds
  static unsigned long last_ble_poll = 0;
  if(millis() - last_ble_poll >= 2000) {
    last_ble_poll = millis();
    Serial.println("Polling BMS data...");
    // bleGatherPackets();
    handleBLE();
  }
  
  // Periodic MQTT updates and WiFi check every 10 seconds
  static unsigned long last_mqtt_update = 0;
  if(millis() - last_mqtt_update >= 10000) {
    last_mqtt_update = millis();
    
    // Check WiFi connection
    if(WiFi.status() != WL_CONNECTED){
      Serial.println("WiFi disconnected. Reconnecting...");
      WiFi.reconnect();
    } else {
      // Update battery voltage
      getEspBatteryVoltage();
      
      // MQTT connection and publish
      if(!mqttclient.connected()){
        MQTTconnect();
      }
      handleMQTT();
    }
  }
  
  // Keep MQTT connection alive
  mqttclient.loop();
  
  delay(10);  // Small delay to prevent watchdog timeout
}



// read voltage of onboard battery
void getEspBatteryVoltage(void){
  adc1_config_width(ADC_WIDTH_BIT_12);
  adc1_config_channel_atten(ADC1_CHANNEL_7,ADC_ATTEN_DB_11);

  battery_voltage = ((float) 2*adc1_get_raw(ADC1_CHANNEL_7)*(3.3*1.06/4095));
}


// ===== Handles for MQTT =====
// handle connection and send messages at intervals
void handleMQTT(void){
  // Send MQTT message
  Serial.println("Publishing MQTT updates");

  mqttclient.publish(GetTopic("ip"), IPAddressString(WiFi.localIP()));
  mqttclient.publish(GetTopic("free-heap"), String(ESP.getFreeHeap()));
  mqttclient.publish(GetTopic("maxalloc-heap"), String(xPortGetMinimumEverFreeHeapSize()));
  mqttclient.publish(GetTopic("ssid"), WiFi.SSID());
  mqttclient.publish(GetTopic("rssi"), String(WiFi.RSSI()));
  
  mqttclient.publish(GetTopic("reset-reason"), String(GetResetReason(0)) + String(" | ") + String(GetResetReason(1)));
  
  mqttclient.publish(GetTopic("runtime"), String(millis()/1000));
  mqttclient.publish(GetTopic("battery-voltage"), String(battery_voltage,2));

  mqttclient.publish(GetTopic("bms-status"), String(bms_status));
  mqttclient.publish(GetTopic("bms-status-age"), String( (millis()-bms_last_update_time)/1000 ));

  if(bms_status){
    mqttclient.publish(GetTopic("number-of-cells"), String(packCellInfo.NumOfCells));
    mqttclient.publish(GetTopic("current"), String((float)packBasicInfo.Amps / 1000,2));
    mqttclient.publish(GetTopic("voltage"), String((float)packBasicInfo.Volts / 1000,2));
    if(packCellInfo.NumOfCells != 0){
      mqttclient.publish(GetTopic("cell-voltage"), String((float)packBasicInfo.Volts /(1000*packCellInfo.NumOfCells), 2));
    }
    mqttclient.publish(GetTopic("cell-diff"), String((float)packCellInfo.CellDiff, 0));
    mqttclient.publish(GetTopic("soc"), String((float)packBasicInfo.CapacityRemainPercent,1));

    mqttclient.publish(GetTopic("temperature-1"), String((float)packBasicInfo.Temp1 / 10,1));
    mqttclient.publish(GetTopic("temperature-2"), String((float)packBasicInfo.Temp2 / 10,1));
  }

  MqttPublishDebug();
  
  mqttclient.loop();
}


// HTTP API endpoint for JSON data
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
}


// handler for incoming messages
void handleMQTTreceive(String &topic, String &payload) {
}


// ===== Helper functions =====
String GetResetReason(int core)
{
  RESET_REASON reason=rtc_get_reset_reason(core);
  switch (reason)
  {
    case 1 : return String("POWERON_RESET");break;          /**<1, Vbat power on reset*/
    case 3 : return String("SW_RESET");break;               /**<3, Software reset digital core*/
    case 4 : return String("OWDT_RESET");break;             /**<4, Legacy watch dog reset digital core*/
    case 5 : return String("DEEPSLEEP_RESET");break;        /**<5, Deep Sleep reset digital core*/
    case 6 : return String("SDIO_RESET");break;             /**<6, Reset by SLC module, reset digital core*/
    case 7 : return String("TG0WDT_SYS_RESET");break;       /**<7, Timer Group0 Watch dog reset digital core*/
    case 8 : return String("TG1WDT_SYS_RESET");break;       /**<8, Timer Group1 Watch dog reset digital core*/
    case 9 : return String("RTCWDT_SYS_RESET");break;       /**<9, RTC Watch dog Reset digital core*/
    case 10 : return String("INTRUSION_RESET");break;       /**<10, Instrusion tested to reset CPU*/
    case 11 : return String("TGWDT_CPU_RESET");break;       /**<11, Time Group reset CPU*/
    case 12 : return String("SW_CPU_RESET");break;          /**<12, Software reset CPU*/
    case 13 : return String("RTCWDT_CPU_RESET");break;      /**<13, RTC Watch dog Reset CPU*/
    case 14 : return String("EXT_CPU_RESET");break;         /**<14, for APP CPU, reseted by PRO CPU*/
    case 15 : return String("RTCWDT_BROWN_OUT_RESET");break;/**<15, Reset when the vdd voltage is not stable*/
    case 16 : return String("RTCWDT_RTC_RESET");break;      /**<16, RTC Watch dog reset digital core and rtc module*/
    default : return String("NO_MEAN");
  }
}
