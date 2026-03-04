#ifndef MQTT_FUNCTIONS_H_
#define MQTT_FUNCTIONS_H_

#include <Arduino.h>
#include <MQTT.h>

extern MQTTClient mqttclient;

// Function declarations
int MQTTconnect();
void MqttDebug(const char* msg);
void MqttDebug(String msg);
void MqttPublishDebug();
String GetTopic(String topic);

#endif /* MQTT_FUNCTIONS_H_ */
