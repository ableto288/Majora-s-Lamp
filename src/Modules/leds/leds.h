#ifndef LEDS_H
#define LEDS_H

#include <Arduino.h>

#include "Modules/storage/storage.h"

void ledsBegin();
void ledsLoop();                       // no bloqueante, refresca a LED_FPS
void ledsTriggerAction(EyeAction a);   // parpadeo, guiño, ojos rojos...

#endif
