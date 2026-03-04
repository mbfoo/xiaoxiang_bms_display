/*
 * Xiaoxiang BMS to MQTT via WiFi
 * by Bas Vermulst - https://github.com/BeaverUI/ESP32-BluetoothBMS2MQTT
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

#include <WiFi.h> // for WiFi
#include <BLEDevice.h> // for BLE
#include <MQTT.h> // for MQTT
#include <WiFiClient.h> // for MQTT

#include <driver/adc.h> // to read ESP battery voltage
#include <rom/rtc.h> // to get reset reason


WiFiClient wificlient_mqtt;
MQTTClient mqttclient;


// Other stuff
float battery_voltage=0; // internal battery voltage
hw_timer_t * wd_timer = NULL;

void enableWatchdogTimer();
void getEspBatteryVoltage(void);
void handleMQTTreceive(String &topic, String &payload);
void handleMQTT(void);
String GetResetReason(int core);

void setup(){
  // use a watchdog to set the sleep timer, this avoids issues with the crashing BLE stack
  // at some point we should smash this bug, but for now this workaround ensures reliable operation
  enableWatchdogTimer();
  
  Serial.begin(115200);
  
  // connect BLE, gather data from BMS, then disconnect and unload BLE
  bleGatherPackets();
  
  
  // Start networking
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  // optional: fixed IP address, it is recommended to assign a fixed IP via the DHCP server instead
  // IPAddress ip(192,168,1,31); IPAddress gateway(192,168,1,1); IPAddress subnet(255,255,0,0); WiFi.config(ip, gateway, subnet);
  Serial.print("Attempting to connect to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {Serial.print("."); delay(1000);} Serial.println("");
  Serial.println("Connected");
  Serial.println("IP address: " + IPAddressString(WiFi.localIP()));

  
  getEspBatteryVoltage();


  // Start MQTT
  mqttclient.begin(MQTTSERVER, wificlient_mqtt);
  mqttclient.onMessage(handleMQTTreceive);
  MQTTconnect();
  handleMQTT();
  
  MqttDebug("All done, disconnecting.");

  Serial.println("All done, disconnecting.");

  // reset error handling
  bool unexpected_error=false;
  if((GetResetReason(0) == String("SW_RESET")) || (GetResetReason(0) == String("SW_CPU_RESET"))) {
    MqttDebug("ERROR: Software-reset of CPU! Something messed up.");
  }

  MqttPublishDebug();

  delay(1000); // give it 1 second to flush everything
  
  mqttclient.disconnect();
  WiFi.disconnect();
  Serial.flush();

  // done, now we wait for the wdt timer interrupt that puts us in deep sleep
}


// === Main stuff ====
void loop(){

}


// enable watchdog timer -- a very ugly hack to overcome crashes of the BLE stack
// (desperate times ask for desperate measures)
void enableWatchdogTimer(){
//   wd_timer = timerBegin(0, 80, true);  
//   timerAttachInterrupt(wd_timer, &WatchDogTimeoutHandler, true);
//   timerAlarmWrite(wd_timer, WATCHDOG_TIMEOUT*1e3, false);
//   timerAlarmEnable(wd_timer);
}


// WDT handler to put ESP in deep sleep after data has been obtained
void ARDUINO_ISR_ATTR WatchDogTimeoutHandler()
{ 
  esp_sleep_enable_timer_wakeup((BMS_POLLING_INTERVAL - WATCHDOG_TIMEOUT) * 1e3); // standby period is in ms, function accepts us
  esp_deep_sleep_start(); // sweet dreams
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
  if(WiFi.status() != WL_CONNECTED){
    Serial.println("WiFi disconnected. Reconnecting.");
  }
  while(WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(1000);
  }
  
  if (!mqttclient.connected()){
    MQTTconnect();
  }

  // Send MQTT message
  Serial.println("Sending MQTT update");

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
