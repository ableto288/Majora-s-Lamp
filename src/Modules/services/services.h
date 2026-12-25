#ifndef SERVICES_H
#define SERVICES_H

#include <Arduino.h>

#include "Config.h"

// Web (UI + API REST + OTA)
void webBegin();

// MQTT + Home Assistant discovery
void mqttBegin();
void mqttLoop();
bool mqttConnected();

// Utilidades comunes
void servicesLoop();                     // reinicio diferido, etc.
void requestRestart(uint32_t delayMs);  // nunca reiniciar desde un callback async
bool otaInProgress();

#endif
