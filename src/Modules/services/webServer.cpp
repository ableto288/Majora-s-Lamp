#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

#if defined(ESP32)
#include <Update.h>
#else
#include <Updater.h>
#endif

#include "Modules/leds/leds.h"
#include "Modules/network/netwrk.h"
#include "services.h"
#include "webui.h"

/* ==========================================================================
 *  Servidor web
 *    GET  /                      interfaz
 *    GET  /api/state             estado completo (JSON)
 *    GET  /api/set?p=h|e&on=0|1&bri=1-255&rgb=RRGGBB&fx=N
 *    GET  /api/set?all=0|1       todo encendido / apagado
 *    GET  /api/set?speed=1-10
 *    GET  /api/act?a=blink|double_blink|wink_l|wink_r|red|wake
 *    GET  /api/cfg  POST /api/cfg   configuración WiFi / MQTT
 *    GET  /api/reboot
 *    POST /update                OTA (.bin)
 *    GET  /toggle?state=0|1      compatibilidad con el firmware 1.x
 *    GET  /login  POST /login  GET /logout
 *
 *  Login: sesión por cookie (HttpOnly) tras el formulario de /login.
 *  Para scripts también vale HTTP Basic Auth con el mismo usuario/contraseña.
 *  Con la contraseña vacía el login queda desactivado.
 * ========================================================================== */

static AsyncWebServer server(HTTP_PORT);

/* ------------------------------- login --------------------------------- */

static String sessions[WEB_MAX_SESSIONS];
static uint8_t nextSession = 0;
static uint8_t failCount = 0;
static unsigned long lockUntil = 0;

static bool loginEnabled() { return settings.webPass.length() > 0; }

static uint32_t rnd32() {
#if defined(ESP32)
  return esp_random();
#else
  return ESP.random();
#endif
}

static String newSession() {
  char buf[33];
  for (int i = 0; i < 4; i++) snprintf(buf + i * 8, 9, "%08x", (unsigned)rnd32());
  sessions[nextSession] = buf;
  nextSession = (nextSession + 1) % WEB_MAX_SESSIONS;
  return String(buf);
}

static String cookieSid(AsyncWebServerRequest* r) {
  if (!r->hasHeader("Cookie")) return String();
  String c = r->getHeader("Cookie")->value();
  int i = c.indexOf("sid=");
  if (i < 0) return String();
  int e = c.indexOf(';', i);
  return c.substring(i + 4, e < 0 ? c.length() : e);
}

static bool authed(AsyncWebServerRequest* r) {
  if (!loginEnabled()) return true;
  String sid = cookieSid(r);
  if (sid.length() == 32)
    for (auto& s : sessions)
      if (s == sid) return true;
  // Basic Auth para scripts / curl / rest_command de HA
  return r->hasHeader("Authorization") &&
         r->authenticate(settings.webUser.c_str(), settings.webPass.c_str());
}

// Envuelve un handler: si no hay sesión, 401 (API) o redirección a /login
static ArRequestHandlerFunction guard(ArRequestHandlerFunction fn) {
  return [fn](AsyncWebServerRequest* r) {
    if (authed(r)) return fn(r);
    if (r->url().startsWith("/api") || r->url() == "/update")
      r->send(401, "application/json", "{\"error\":\"login\"}");
    else
      r->redirect("/login");
  };
}

static void handleLoginPost(AsyncWebServerRequest* r) {
  if ((long)(millis() - lockUntil) < 0) return r->redirect("/login?e=2");
  String u = r->hasParam("user", true) ? r->getParam("user", true)->value() : String();
  String p = r->hasParam("pass", true) ? r->getParam("pass", true)->value() : String();
  if (u != settings.webUser || p != settings.webPass) {
    if (++failCount >= 3) {
      failCount = 0;
      lockUntil = millis() + 10000;  // 10 s de bloqueo tras 3 fallos
    }
    Serial.println("[WEB] Login fallido");
    return r->redirect("/login?e=1");
  }
  failCount = 0;
  AsyncWebServerResponse* res = r->beginResponse(302, "text/plain", "");
  res->addHeader("Location", "/");
  res->addHeader("Set-Cookie", "sid=" + newSession() + "; Path=/; HttpOnly; SameSite=Strict");
  r->send(res);
}

static void handleLogout(AsyncWebServerRequest* r) {
  String sid = cookieSid(r);
  for (auto& s : sessions)
    if (s.length() && s == sid) s = "";
  AsyncWebServerResponse* res = r->beginResponse(302, "text/plain", "");
  res->addHeader("Location", "/login");
  res->addHeader("Set-Cookie", "sid=; Path=/; Max-Age=0");
  r->send(res);
}
static unsigned long restartAt = 0;
static bool otaRunning = false;

void requestRestart(uint32_t delayMs) { restartAt = millis() + delayMs; if (!restartAt) restartAt = 1; }
bool otaInProgress() { return otaRunning; }

void servicesLoop() {
  if (restartAt && (long)(millis() - restartAt) >= 0) {
    Serial.println("[SYS] Reiniciando...");
    delay(100);
    ESP.restart();
  }
}

static void sendJson(AsyncWebServerRequest* r, JsonDocument& d) {
  String out;
  serializeJson(d, out);
  r->send(200, "application/json", out);
}

static void addPart(JsonObject o, const PartState& p) {
  o["on"] = p.on;
  o["bri"] = p.bri;
  o["fx"] = p.effect;
  JsonArray c = o["c"].to<JsonArray>();
  c.add(p.r);
  c.add(p.g);
  c.add(p.b);
}

static void sendState(AsyncWebServerRequest* r) {
  JsonDocument d;
  addPart(d["h"].to<JsonObject>(), mask.horns);
  addPart(d["e"].to<JsonObject>(), mask.eyes);
  d["speed"] = mask.speed;
  JsonArray fh = d["fxH"].to<JsonArray>();
  for (int i = 0; i < HE_COUNT; i++) fh.add(HORN_EFFECT_NAMES[i]);
  JsonArray fe = d["fxE"].to<JsonArray>();
  for (int i = 0; i < EM_COUNT; i++) fe.add(EYE_MODE_NAMES[i]);
  JsonObject i = d["i"].to<JsonObject>();
  i["name"] = settings.devName;
  i["ver"] = FW_VERSION;
  i["chip"] = BOARD_TYPE;
  i["ip"] = wifiIP();
  i["ap"] = wifiIsAP();
  i["ssid"] = settings.wifiSsid;
  i["rssi"] = wifiIsConnected() ? WiFi.RSSI() : 0;
  i["up"] = millis() / 1000;
  i["heap"] = ESP.getFreeHeap();
  i["mq_en"] = settings.mqttEnabled;
  i["mq"] = mqttConnected();
  i["defpw"] = loginEnabled() && settings.webPass == WEB_DEFAULT_PASS;
  sendJson(r, d);
}

static void handleSet(AsyncWebServerRequest* r) {
  if (r->hasParam("all")) {
    bool on = r->getParam("all")->value() == "1";
    mask.horns.on = mask.eyes.on = on;
  }
  if (r->hasParam("speed")) {
    int s = r->getParam("speed")->value().toInt();
    if (s >= 1 && s <= 10) mask.speed = s;
  }
  if (r->hasParam("p")) {
    bool horns = r->getParam("p")->value() == "h";
    PartState& p = horns ? mask.horns : mask.eyes;
    if (r->hasParam("on")) p.on = r->getParam("on")->value() == "1";
    if (r->hasParam("bri")) p.bri = constrain(r->getParam("bri")->value().toInt(), 1, 255);
    if (r->hasParam("fx")) {
      int fx = r->getParam("fx")->value().toInt();
      if (fx >= 0 && fx < (horns ? (int)HE_COUNT : (int)EM_COUNT)) p.effect = fx;
    }
    if (r->hasParam("rgb")) {
      uint32_t c = strtoul(r->getParam("rgb")->value().c_str(), nullptr, 16);
      p.r = c >> 16;
      p.g = c >> 8;
      p.b = c;
      if (horns && !r->hasParam("fx")) p.effect = HE_SOLID;
    }
  }
  markStateChanged();
  sendState(r);
}

static String param(AsyncWebServerRequest* r, const char* k) {
  return r->hasParam(k, true) ? r->getParam(k, true)->value() : String();
}

static void handleCfgPost(AsyncWebServerRequest* r) {
  String v;
  if ((v = param(r, "name")).length()) settings.devName = v;
  if (r->hasParam("ssid", true)) settings.wifiSsid = param(r, "ssid");
  if ((v = param(r, "pass")).length()) settings.wifiPass = v;
  settings.mqttEnabled = param(r, "mq_en") == "1";
  if (r->hasParam("mq_host", true)) settings.mqttHost = param(r, "mq_host");
  if ((v = param(r, "mq_port")).length()) settings.mqttPort = v.toInt() > 0 ? v.toInt() : MQTT_DEFAULT_PORT;
  if (r->hasParam("mq_user", true)) settings.mqttUser = param(r, "mq_user");
  if ((v = param(r, "mq_pass")).length()) settings.mqttPass = v;
  if ((v = param(r, "mq_topic")).length()) settings.mqttTopic = v;
  if ((v = param(r, "web_user")).length()) settings.webUser = v;
  if (param(r, "web_off") == "1") settings.webPass = "";
  else if ((v = param(r, "web_pass")).length()) settings.webPass = v;
  saveSettings();
  r->send(200, "application/json", "{\"ok\":true}");
  requestRestart(1500);
}

void webBegin() {
  server.on("/login", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (authed(r)) return r->redirect("/");
    r->send(200, "text/html", (const uint8_t*)LOGIN_HTML, strlen_P(LOGIN_HTML));
  });
  server.on("/login", HTTP_POST, handleLoginPost);
  server.on("/logout", HTTP_GET, handleLogout);

  server.on("/", HTTP_GET, guard([](AsyncWebServerRequest* r) {
    r->send(200, "text/html", (const uint8_t*)INDEX_HTML, strlen_P(INDEX_HTML));
  }));

  server.on("/api/state", HTTP_GET, guard(sendState));
  server.on("/api/set", HTTP_GET, guard(handleSet));

  server.on("/api/act", HTTP_GET, guard([](AsyncWebServerRequest* r) {
    int a = r->hasParam("a") ? eyeActionFromId(r->getParam("a")->value().c_str()) : -1;
    if (a >= 0) ledsTriggerAction((EyeAction)a);
    r->send(a >= 0 ? 200 : 400, "application/json", a >= 0 ? "{\"ok\":true}" : "{\"ok\":false}");
  }));

  server.on("/api/cfg", HTTP_GET, guard([](AsyncWebServerRequest* r) {
    JsonDocument d;
    d["name"] = settings.devName;
    d["ssid"] = settings.wifiSsid;
    d["mq_en"] = settings.mqttEnabled;
    d["mq_host"] = settings.mqttHost;
    d["mq_port"] = settings.mqttPort;
    d["mq_user"] = settings.mqttUser;
    d["mq_topic"] = settings.mqttTopic;
    d["web_user"] = settings.webUser;
    sendJson(r, d);  // las contraseñas nunca salen del dispositivo
  }));
  server.on("/api/cfg", HTTP_POST, guard(handleCfgPost));

  server.on("/api/reboot", HTTP_GET, guard([](AsyncWebServerRequest* r) {
    r->send(200, "application/json", "{\"ok\":true}");
    requestRestart(500);
  }));

  // Compatibilidad con el firmware anterior
  server.on("/toggle", HTTP_GET, guard([](AsyncWebServerRequest* r) {
    if (r->hasParam("state")) {
      mask.horns.on = mask.eyes.on = r->getParam("state")->value() == "1";
      markStateChanged();
    }
    r->redirect("/");
  }));

  // OTA (el login se comprueba antes de escribir nada en la flash)
  server.on(
      "/update", HTTP_POST,
      [](AsyncWebServerRequest* r) {
        if (!authed(r)) return r->send(401, "text/plain", "Login requerido");
        bool ok = !Update.hasError();
        r->send(200, "text/plain", ok ? "OK. Reiniciando..." : "ERROR al actualizar");
        otaRunning = false;
        if (ok) requestRestart(1000);
      },
      [](AsyncWebServerRequest* r, const String& filename, size_t index, uint8_t* data,
         size_t len, bool final) {
        if (!authed(r)) return;
        if (!index) {
          otaRunning = true;
          Serial.printf("[OTA] Recibiendo %s\n", filename.c_str());
#if defined(ESP8266)
          Update.runAsync(true);
          uint32_t space = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
          if (!Update.begin(space, U_FLASH)) Update.printError(Serial);
#else
          if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
#endif
        }
        if (!Update.hasError() && Update.write(data, len) != len) Update.printError(Serial);
        if (final) {
          if (Update.end(true)) Serial.printf("[OTA] OK, %u bytes\n", index + len);
          else Update.printError(Serial);
        }
      });

  // Portal cautivo: en modo AP cualquier URL lleva a la configuración
  server.onNotFound([](AsyncWebServerRequest* r) {
    if (wifiIsAP()) r->redirect("http://" + WiFi.softAPIP().toString() + "/#cfg");
    else r->send(404, "text/plain", "No encontrado");
  });

  server.begin();
  Serial.printf("[WEB] Servidor HTTP en puerto %d\n", HTTP_PORT);
}
