#ifndef HTTP_SERVER_H_
#define HTTP_SERVER_H_

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>

extern WebServer server;

// HTTP Server initialization
void httpServerInit();

// HTTP request handlers
void handleHttpRoot();
void handleHttpNotFound();
void handleHttpApiData();

// HTML content generation
String getHtmlContent();

#endif /* HTTP_SERVER_H_ */
