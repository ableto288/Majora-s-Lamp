#ifndef NETWRK_H
#define NETWRK_H

#if defined(ESP32)
#include <ESPmDNS.h>
#include <WiFi.h>
#define BOARD_TYPE "ESP32"
#elif defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#define BOARD_TYPE "ESP8266"
#else
#error "Placa no soportada. Selecciona ESP32 o ESP8266."
#endif

#include "Config.h"
#include "Modules/storage/storage.h"

void wifiBegin();
void wifiLoop();
bool wifiIsAP();          // AP de configuración activo
bool wifiIsConnected();   // conectado como cliente a tu router
String wifiIP();
String hostName();

#endif
