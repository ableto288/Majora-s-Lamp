#include <ArduinoJson.h>
#include <PubSubClient.h>

#include "Modules/leds/leds.h"
#include "Modules/network/netwrk.h"
#include "services.h"

/* ==========================================================================
 *  Home Assistant vía MQTT (autodescubrimiento, igual que OpenBeken/Tasmota)
 *
 *  Entidades que aparecen solas en HA:
 *    light   Cuernos          (on/off, brillo, color RGB, efectos)
 *    light   Ojos             (on/off, brillo, color RGB, modos)
 *    switch  Máscara          (todo encendido / apagado)
 *    number  Velocidad        (1-10)
 *    button  Parpadear, Doble parpadeo, Guiño izq./der., Ojos rojos, Despertar
 *    sensor  Señal WiFi, Tiempo activo, IP (diagnóstico)
 *
 *  Topics (base = majora_xxxxxx por defecto):
 *    <base>/status                 online / offline  (LWT)
 *    <base>/horns/set | /state     JSON de HA
 *    <base>/eyes/set  | /state     JSON de HA
 *    <base>/power/set | /state     ON / OFF
 *    <base>/speed/set | /state     1-10
 *    <base>/action/set             blink | double_blink | wink_l | wink_r | red
 * | wake <base>/diag                   {"rssi":..,"uptime":..,"ip":".."}
 * ========================================================================== */

static WiFiClient net;
static PubSubClient mq(net);

static bool enabled = false;
static String base, uid;
static String tHornsSet, tEyesSet, tPowerSet, tSpeedSet, tActionSet, tHaStatus;
static unsigned long nextTry = 0, backoff = 2000, lastDiag = 0, lastPub = 0;
static uint32_t publishedRev = 0;
static bool wantDiscovery = false;

static const char* const ACTION_LABELS[EA_COUNT] = {
    "Parpadear",     "Doble parpadeo", "Guiño izquierdo",
    "Guiño derecho", "Ojos rojos",     "Despertar"};
static const char* const ACTION_ICONS[EA_COUNT] = {
    "mdi:eye-refresh",     "mdi:eye-refresh-outline", "mdi:eye-arrow-left",
    "mdi:eye-arrow-right", "mdi:eye-circle",          "mdi:weather-sunset-up"};

bool mqttConnected() { return enabled && mq.connected(); }

static void pub(const String& topic, const char* payload, bool retain = true) {
  mq.publish(topic.c_str(), (const uint8_t*)payload, strlen(payload), retain);
}

static void pubJson(const String& topic, JsonDocument& doc,
                    bool retain = true) {
  String out;
  serializeJson(doc, out);
  if (!mq.publish(topic.c_str(), (const uint8_t*)out.c_str(), out.length(),
                  retain))
    Serial.printf("[MQTT] Fallo al publicar %s (%u bytes)\n", topic.c_str(),
                  out.length());
}

/* ----------------------------- discovery ------------------------------- */

static void addCommon(JsonDocument& d, const char* name, const char* id) {
  d["~"] = base;
  d["name"] = name;
  d["uniq_id"] = uid + "_" + id;
  d["avty_t"] = "~/status";
  JsonObject dev = d["dev"].to<JsonObject>();
  dev["ids"].to<JsonArray>().add(uid);
  dev["name"] = settings.devName;
  dev["mf"] = "CYX";
  dev["mdl"] = "Majora's Mask (" BOARD_TYPE ")";
  dev["sw"] = FW_VERSION;
  dev["cu"] = "http://" + wifiIP() + "/";
}

static String cfgTopic(const char* comp, const char* id) {
  return String(HA_DISCOVERY_PREFIX) + "/" + comp + "/" + uid + "_" + id +
         "/config";
}

static void publishLight(const char* name, const char* id, const char* icon,
                         const char* const* fx, int nfx) {
  JsonDocument d;
  addCommon(d, name, id);
  d["schema"] = "json";
  d["cmd_t"] = String("~/") + id + "/set";
  d["stat_t"] = String("~/") + id + "/state";
  d["brightness"] = true;
  d["sup_clrm"].to<JsonArray>().add("rgb");
  d["effect"] = true;
  JsonArray l = d["fx_list"].to<JsonArray>();
  for (int i = 0; i < nfx; i++) l.add(fx[i]);
  d["icon"] = icon;
  pubJson(cfgTopic("light", id), d);
}

static void publishDiscovery() {
  publishLight("Cuernos", "horns", "mdi:crown", HORN_EFFECT_NAMES, HE_COUNT);
  publishLight("Ojos", "eyes", "mdi:eye", EYE_MODE_NAMES, EM_COUNT);

  {
    JsonDocument d;
    addCommon(d, "Máscara", "power");
    d["cmd_t"] = "~/power/set";
    d["stat_t"] = "~/power/state";
    d["icon"] = "mdi:drama-masks";
    pubJson(cfgTopic("switch", "power"), d);
  }
  {
    JsonDocument d;
    addCommon(d, "Velocidad efectos", "speed");
    d["cmd_t"] = "~/speed/set";
    d["stat_t"] = "~/speed/state";
    d["min"] = 1;
    d["max"] = 10;
    d["step"] = 1;
    d["mode"] = "slider";
    d["icon"] = "mdi:speedometer";
    pubJson(cfgTopic("number", "speed"), d);
  }
  for (int a = 0; a < EA_COUNT; a++) {
    JsonDocument d;
    addCommon(d, ACTION_LABELS[a], EYE_ACTION_IDS[a]);
    d["cmd_t"] = "~/action/set";
    d["pl_prs"] = EYE_ACTION_IDS[a];
    d["icon"] = ACTION_ICONS[a];
    pubJson(cfgTopic("button", EYE_ACTION_IDS[a]), d);
  }
  struct Diag {
    const char *name, *id, *tpl, *unit, *cls, *icon;
  };
  static const Diag diags[] = {
      {"Señal WiFi", "rssi", "{{ value_json.rssi }}", "dBm", "signal_strength",
       nullptr},
      {"Tiempo activo", "uptime", "{{ value_json.uptime }}", "s", "duration",
       nullptr},
      {"IP", "ip", "{{ value_json.ip }}", nullptr, nullptr, "mdi:ip-network"}};
  for (const Diag& g : diags) {
    JsonDocument d;
    addCommon(d, g.name, g.id);
    d["stat_t"] = "~/diag";
    d["val_tpl"] = g.tpl;
    d["ent_cat"] = "diagnostic";
    if (g.unit) d["unit_of_meas"] = g.unit, d["stat_cla"] = "measurement";
    if (g.cls) d["dev_cla"] = g.cls;
    if (g.icon) d["icon"] = g.icon;
    pubJson(cfgTopic("sensor", g.id), d);
  }
  Serial.println("[MQTT] Discovery de Home Assistant publicado");
}

/* ------------------------------- estado -------------------------------- */

static void publishPart(const char* id, const PartState& p,
                        const char* fxName) {
  JsonDocument d;
  d["state"] = p.on ? "ON" : "OFF";
  d["brightness"] = p.bri;
  d["color_mode"] = "rgb";
  JsonObject c = d["color"].to<JsonObject>();
  c["r"] = p.r;
  c["g"] = p.g;
  c["b"] = p.b;
  d["effect"] = fxName;
  pubJson(base + "/" + id + "/state", d);
}

static void publishState() {
  publishPart("horns", mask.horns, HORN_EFFECT_NAMES[mask.horns.effect]);
  publishPart("eyes", mask.eyes, EYE_MODE_NAMES[mask.eyes.effect]);
  pub(base + "/power/state", (mask.horns.on || mask.eyes.on) ? "ON" : "OFF");
  char sp[4];
  snprintf(sp, sizeof(sp), "%u", mask.speed);
  pub(base + "/speed/state", sp);
  publishedRev = stateRevision();
}

static void publishDiag() {
  JsonDocument d;
  d["rssi"] = WiFi.RSSI();
  d["uptime"] = millis() / 1000;
  d["ip"] = wifiIP();
  pubJson(base + "/diag", d, false);
}

/* ------------------------------ comandos ------------------------------- */

static void applyLight(PartState& p, JsonDocument& d, bool horns) {
  if (d["state"].is<const char*>()) p.on = strcmp(d["state"], "ON") == 0;
  if (d["brightness"].is<int>()) {
    int b = d["brightness"];
    if (b <= 0)
      p.on = false;
    else
      p.bri = (uint8_t)min(b, 255);
  }
  bool fxGiven = false;
  if (d["effect"].is<const char*>()) {
    int i =
        horns ? hornEffectFromName(d["effect"]) : eyeModeFromName(d["effect"]);
    if (i >= 0) p.effect = (uint8_t)i, fxGiven = true;
  }
  if (d["color"].is<JsonObject>()) {
    JsonObject c = d["color"];
    p.r = c["r"] | p.r;
    p.g = c["g"] | p.g;
    p.b = c["b"] | p.b;
    // Elegir un color en HA = querer verlo
    if (!fxGiven) {
      if (horns)
        p.effect = HE_SOLID;
      else if (p.effect == EM_FURY || p.effect == EM_RED)
        p.effect = EM_AUTO;
    }
  }
  markStateChanged();
}

static void onMessage(char* topic, byte* payload, unsigned int len) {
  String t(topic);
  char msg[24];
  size_t n = min((size_t)len, sizeof(msg) - 1);
  memcpy(msg, payload, n);
  msg[n] = 0;

  if (t == tHornsSet || t == tEyesSet) {
    JsonDocument d;
    if (deserializeJson(d, payload, len)) return;
    applyLight(t == tHornsSet ? mask.horns : mask.eyes, d, t == tHornsSet);
  } else if (t == tPowerSet) {
    bool on = strcasecmp(msg, "ON") == 0;
    mask.horns.on = mask.eyes.on = on;
    markStateChanged();
  } else if (t == tSpeedSet) {
    int s = atoi(msg);
    if (s >= 1 && s <= 10) mask.speed = s, markStateChanged();
  } else if (t == tActionSet) {
    int a = eyeActionFromId(msg);
    if (a >= 0) ledsTriggerAction((EyeAction)a);
  } else if (t == tHaStatus) {
    if (strcmp(msg, "online") == 0)
      wantDiscovery = true;  // HA se ha reiniciado
  }
}

/* ------------------------------ conexión ------------------------------- */

void mqttBegin() {
  enabled = settings.mqttEnabled && settings.mqttHost.length();
  if (!enabled) {
    Serial.println("[MQTT] Desactivado (configúralo en la web)");
    return;
  }
  base = settings.mqttTopic;
  uid = "majora_" + chipIdHex();
  tHornsSet = base + "/horns/set";
  tEyesSet = base + "/eyes/set";
  tPowerSet = base + "/power/set";
  tSpeedSet = base + "/speed/set";
  tActionSet = base + "/action/set";
  tHaStatus = String(HA_DISCOVERY_PREFIX) + "/status";

  mq.setServer(settings.mqttHost.c_str(), settings.mqttPort);
  mq.setBufferSize(1280);
  mq.setKeepAlive(30);
  mq.setSocketTimeout(3);
  mq.setCallback(onMessage);
#if defined(ESP8266)
  net.setTimeout(2000);  // que un broker caído no congele las animaciones (ms)
#endif
}

static bool connectNow() {
  String cid = "majora-" + chipIdHex();
  String will = base + "/status";
  const char* user =
      settings.mqttUser.length() ? settings.mqttUser.c_str() : nullptr;
  const char* pass =
      settings.mqttUser.length() ? settings.mqttPass.c_str() : nullptr;
  if (!mq.connect(cid.c_str(), user, pass, will.c_str(), 0, true, "offline"))
    return false;

  pub(will, "online");
  mq.subscribe(tHornsSet.c_str());
  mq.subscribe(tEyesSet.c_str());
  mq.subscribe(tPowerSet.c_str());
  mq.subscribe(tSpeedSet.c_str());
  mq.subscribe(tActionSet.c_str());
  mq.subscribe(tHaStatus.c_str());
  publishDiscovery();
  publishState();
  publishDiag();
  return true;
}

void mqttLoop() {
  if (!enabled || !wifiIsConnected()) return;
  unsigned long now = millis();

  if (!mq.connected()) {
    if ((long)(now - nextTry) < 0) return;
    Serial.printf("[MQTT] Conectando a %s:%u...\n", settings.mqttHost.c_str(),
                  settings.mqttPort);
    if (connectNow()) {
      Serial.println("[MQTT] Conectado");
      backoff = 2000;
    } else {
      Serial.printf("[MQTT] Error rc=%d, reintento en %lus\n", mq.state(),
                    backoff / 1000);
      nextTry = now + backoff;
      backoff = min(backoff * 2, 60000UL);
    }
    return;
  }

  mq.loop();

  if (wantDiscovery) {
    wantDiscovery = false;
    publishDiscovery();
    publishState();
  }
  // Publica cambios (web o MQTT) agrupando ráfagas de sliders
  if (publishedRev != stateRevision() && now - lastPub > 150) {
    lastPub = now;
    publishState();
  }
  if (now - lastDiag > 60000UL) {
    lastDiag = now;
    publishDiag();
  }
}
