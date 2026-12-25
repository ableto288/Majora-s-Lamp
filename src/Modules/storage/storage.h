#ifndef STORAGE_H
#define STORAGE_H

#include <Arduino.h>

/* ==========================================================================
 *  Estado de la máscara (en RAM) + persistencia en flash.
 *
 *  Antes se leía la flash en cada vuelta de loop(); ahora el estado vive en
 *  RAM y solo se escribe en flash cuando cambia (con debounce), lo que evita
 *  bloqueos y desgaste de la memoria.
 * ========================================================================== */

enum HornEffect : uint8_t {
  HE_SOLID = 0,
  HE_RAINBOW,
  HE_MAJORA,
  HE_HEARTBEAT,
  HE_MOON,
  HE_SONG_OF_TIME,
  HE_GIANTS,
  HE_POSSESSED,
  HE_WRATH,
  HE_DAWN,
  HE_COUNT
};

enum EyeMode : uint8_t {
  EM_AUTO = 0,
  EM_SOLID,
  EM_BREATH,
  EM_LOOK,
  EM_FURY,
  EM_RED,
  EM_COUNT
};

enum EyeAction : uint8_t {
  EA_BLINK = 0,
  EA_DOUBLE_BLINK,
  EA_WINK_L,
  EA_WINK_R,
  EA_RED,
  EA_WAKE,  // repite la secuencia de despertar
  EA_COUNT
};

struct PartState {
  bool on;
  uint8_t bri;  // 0-255 (relativo al tope físico)
  uint8_t r, g, b;
  uint8_t effect;  // HornEffect o EyeMode
};

struct MaskState {
  uint8_t magic;
  uint8_t version;
  PartState horns;
  PartState eyes;
  uint8_t speed;  // 1-10 (5 = normal)
};

struct Settings {
  String wifiSsid, wifiPass;
  String devName;  // nombre visible / hostname
  bool mqttEnabled;
  String mqttHost;
  uint16_t mqttPort;
  String mqttUser, mqttPass;
  String mqttTopic;  // base de topics, p.ej. majora_a1b2c3
  String webUser, webPass;  // login de la interfaz web
};

extern MaskState mask;
extern Settings settings;

extern const char* const HORN_EFFECT_NAMES[HE_COUNT];
extern const char* const EYE_MODE_NAMES[EM_COUNT];
extern const char* const EYE_ACTION_IDS[EA_COUNT];

void storageBegin();
void storageLoop();  // guarda en flash si hay cambios pendientes

// Llamar cada vez que se modifique `mask` (web, MQTT...)
void markStateChanged();
uint32_t stateRevision();

void saveSettings();

int hornEffectFromName(const char* name);
int eyeModeFromName(const char* name);
int eyeActionFromId(const char* id);

String chipIdHex();  // 6 hex, últimos bytes de la MAC

#endif
