#include <Arduino.h>

#include "Config.h"
#include "Modules/leds/leds.h"
#include "Modules/network/netwrk.h"
#include "Modules/services/services.h"
#include "Modules/storage/storage.h"

/* ==========================================================================
 *  MAJORA GUIFI v2
 *  Todo el bucle es no bloqueante: cada módulo hace su trabajo y vuelve.
 * ========================================================================== */

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n\n[SYS] Majora GUIFI %s (%s)\n", FW_VERSION, BOARD_TYPE);

  storageBegin();  // estado + configuración desde flash
  ledsBegin();     // la máscara despierta: ojos -> cuernos
  wifiBegin();
  webBegin();
  mqttBegin();
}

void loop() {
  if (!otaInProgress()) ledsLoop();
  wifiLoop();
  mqttLoop();
  storageLoop();
  servicesLoop();
  yield();
}
