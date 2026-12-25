#include "storage.h"

#include <Preferences.h>

#include "Config.h"

#if defined(ESP32)
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#endif

#define STATE_MAGIC 0xA5
#define STATE_VERSION 1

const char* const HORN_EFFECT_NAMES[HE_COUNT] = {
    "Color fijo",       "Arcoíris",        "Máscara de Majora",
    "Horas finales",    "Luna cayendo",    "Canción del Tiempo",
    "Cuatro Gigantes",  "Poseída",         "Ira de Majora",
    "Amanecer"};

const char* const EYE_MODE_NAMES[EM_COUNT] = {
    "Automático", "Fijo", "Respiración", "Mirada", "Furia", "Ojos rojos"};

const char* const EYE_ACTION_IDS[EA_COUNT] = {
    "blink", "double_blink", "wink_l", "wink_r", "red", "wake"};

MaskState mask;
Settings settings;

static Preferences prefs;
static volatile uint32_t revision = 1;
static uint32_t savedRevision = 1;
static unsigned long lastChangeMs = 0;

static void defaultState() {
  mask.magic = STATE_MAGIC;
  mask.version = STATE_VERSION;
  mask.horns = {true, 255, 255, 0, 160, HE_MAJORA};
  mask.eyes = {true, 255, 0, 255, 0, EM_AUTO};  // verde original
  mask.speed = 5;
}

String chipIdHex() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[7];
  snprintf(buf, sizeof(buf), "%02x%02x%02x", mac[3], mac[4], mac[5]);
  return String(buf);
}

void storageBegin() {
  defaultState();

  prefs.begin("mask", true);
  size_t len = prefs.getBytesLength("state");
  if (len == sizeof(MaskState)) {
    MaskState tmp;
    prefs.getBytes("state", &tmp, sizeof(tmp));
    if (tmp.magic == STATE_MAGIC && tmp.version == STATE_VERSION) {
      mask = tmp;
    }
  }
  prefs.end();

  // Clamp por si la flash trae basura
  if (mask.horns.effect >= HE_COUNT) mask.horns.effect = HE_MAJORA;
  if (mask.eyes.effect >= EM_COUNT) mask.eyes.effect = EM_AUTO;
  if (mask.speed < 1 || mask.speed > 10) mask.speed = 5;

  // Migración desde el firmware 1.x (namespace "lastState")
  if (len == 0) {
    prefs.begin("lastState", true);
    if (prefs.isKey("lastState")) {
      bool on = prefs.getBool("lastState", false);
      mask.horns.on = mask.eyes.on = on;
      mask.horns.effect = HE_RAINBOW;  // el efecto que tenía antes
    }
    prefs.end();
  }

  prefs.begin("cfg", true);
  settings.wifiSsid = prefs.getString("ssid", "");
  settings.wifiPass = prefs.getString("pass", "");
  settings.devName = prefs.getString("name", "Máscara de Majora");
  settings.mqttEnabled = prefs.getBool("mq_en", false);
  settings.mqttHost = prefs.getString("mq_host", "");
  settings.mqttPort = prefs.getUShort("mq_port", MQTT_DEFAULT_PORT);
  settings.mqttUser = prefs.getString("mq_user", "");
  settings.mqttPass = prefs.getString("mq_pass", "");
  settings.mqttTopic = prefs.getString("mq_topic", "");
  settings.webUser = prefs.getString("web_user", WEB_DEFAULT_USER);
  settings.webPass = prefs.getString("web_pass", WEB_DEFAULT_PASS);
  prefs.end();

  // Credenciales del firmware 1.x
  if (settings.wifiSsid.isEmpty()) {
    prefs.begin("wifi", true);
    String s = prefs.getString("wifi_ssid", "");
    if (s.length() && s != "NOT_CONFIGURED") {
      settings.wifiSsid = s;
      settings.wifiPass = prefs.getString("wifi_pss", "");
    }
    prefs.end();
  }

  if (settings.mqttTopic.isEmpty()) settings.mqttTopic = "majora_" + chipIdHex();

  Serial.printf("[STORE] Cuernos:%s fx=%u | Ojos:%s modo=%u | WiFi:'%s' | MQTT:%s\n",
                mask.horns.on ? "ON" : "OFF", mask.horns.effect,
                mask.eyes.on ? "ON" : "OFF", mask.eyes.effect,
                settings.wifiSsid.c_str(),
                settings.mqttEnabled ? settings.mqttHost.c_str() : "off");
}

void markStateChanged() {
  revision++;
  lastChangeMs = millis();
}

uint32_t stateRevision() { return revision; }

void storageLoop() {
  if (savedRevision == revision) return;
  if (millis() - lastChangeMs < SAVE_DEBOUNCE_MS) return;
  savedRevision = revision;
  prefs.begin("mask", false);
  prefs.putBytes("state", &mask, sizeof(mask));
  prefs.end();
  Serial.println("[STORE] Estado guardado");
}

void saveSettings() {
  prefs.begin("cfg", false);
  prefs.putString("ssid", settings.wifiSsid);
  prefs.putString("pass", settings.wifiPass);
  prefs.putString("name", settings.devName);
  prefs.putBool("mq_en", settings.mqttEnabled);
  prefs.putString("mq_host", settings.mqttHost);
  prefs.putUShort("mq_port", settings.mqttPort);
  prefs.putString("mq_user", settings.mqttUser);
  prefs.putString("mq_pass", settings.mqttPass);
  prefs.putString("mq_topic", settings.mqttTopic);
  prefs.putString("web_user", settings.webUser);
  prefs.putString("web_pass", settings.webPass);
  prefs.end();
  Serial.println("[STORE] Configuración guardada");
}

static int findName(const char* const* list, int n, const char* name) {
  if (!name) return -1;
  for (int i = 0; i < n; i++)
    if (strcmp(list[i], name) == 0) return i;
  return -1;
}

int hornEffectFromName(const char* n) { return findName(HORN_EFFECT_NAMES, HE_COUNT, n); }
int eyeModeFromName(const char* n) { return findName(EYE_MODE_NAMES, EM_COUNT, n); }
int eyeActionFromId(const char* n) { return findName(EYE_ACTION_IDS, EA_COUNT, n); }
