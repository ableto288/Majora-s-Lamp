#include "netwrk.h"

#include <DNSServer.h>

/* ==========================================================================
 *  WiFi no bloqueante con AP de rescate + portal cautivo (tipo OpenBeken)
 *
 *   CONNECTING --ok--> CONNECTED --pierde > 60 s--> AP
 *       |                                            |
 *       +--timeout--> AP --cada 3 min sin clientes--> CONNECTING (reintento)
 * ========================================================================== */

enum WState : uint8_t { W_IDLE, W_CONNECTING, W_CONNECTED, W_AP };

static WState st = W_IDLE;
static bool apOn = false;
static bool mdnsOn = false;
static unsigned long stateSince = 0;
static unsigned long lostSince = 0;
static DNSServer dns;

String hostName() { return String(DEVICE_NAME); }

static void startAP() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(SSID_AP, PASS_AP);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());  // portal cautivo
  apOn = true;
  Serial.printf("[WIFI] AP '%s' activo en http://%s\n", SSID_AP,
                WiFi.softAPIP().toString().c_str());
}

static void stopAP() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
  Serial.println("[WIFI] AP desactivado");
}

static void startSTA() {
  if (settings.wifiSsid.isEmpty()) return;
  Serial.printf("[WIFI] Conectando a '%s'...\n", settings.wifiSsid.c_str());
  WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPass.c_str());
  st = W_CONNECTING;
  stateSince = millis();
}

void wifiBegin() {
  WiFi.persistent(false);  // las credenciales las guardamos nosotros
  WiFi.setAutoReconnect(true);
  String hn = hostName();
#if defined(ESP32)
  WiFi.setHostname(hn.c_str());
  WiFi.mode(WIFI_STA);
#else
  WiFi.mode(WIFI_STA);
  WiFi.hostname(hn);
#endif

  if (settings.wifiSsid.isEmpty()) {
    Serial.println("[WIFI] Sin configurar -> AP");
    startAP();
    st = W_AP;
    stateSince = millis();
    return;
  }
  startSTA();
}

static void onConnected() {
  st = W_CONNECTED;
  stateSince = millis();
  lostSince = 0;
  Serial.printf("[WIFI] Conectado. IP: %s  RSSI: %d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  stopAP();
  if (!mdnsOn && MDNS.begin(hostName().c_str())) {
    MDNS.addService("http", "tcp", HTTP_PORT);
    mdnsOn = true;
    Serial.printf("[WIFI] mDNS: http://%s.local\n", hostName().c_str());
  }
}

void wifiLoop() {
  unsigned long now = millis();
  bool linked = WiFi.status() == WL_CONNECTED;

  if (apOn) dns.processNextRequest();
#if defined(ESP8266)
  if (mdnsOn) MDNS.update();
#endif

  switch (st) {
    case W_CONNECTING:
      if (linked) onConnected();
      else if (now - stateSince > WIFI_CONNECT_TIMEOUT_MS) {
        Serial.println("[WIFI] No conecta -> AP");
        startAP();
        st = W_AP;
        stateSince = now;
      }
      break;

    case W_CONNECTED:
      if (linked) {
        lostSince = 0;
      } else {
        if (!lostSince) {
          lostSince = now;
          Serial.println("[WIFI] Conexión perdida, reintentando...");
        }
        if (now - lostSince > 60000UL) {
          startAP();
          st = W_AP;
          stateSince = now;
        }
      }
      break;

    case W_AP:
      if (linked) {
        onConnected();
      } else if (!settings.wifiSsid.isEmpty() &&
                 now - stateSince > WIFI_RETRY_FROM_AP_MS &&
                 WiFi.softAPgetStationNum() == 0) {
        startSTA();  // el AP sigue activo mientras reintenta
      }
      break;

    default:
      break;
  }
}

bool wifiIsAP() { return apOn; }
bool wifiIsConnected() { return st == W_CONNECTED && WiFi.status() == WL_CONNECTED; }
String wifiIP() {
  if (wifiIsConnected()) return WiFi.localIP().toString();
  if (apOn) return WiFi.softAPIP().toString();
  return "0.0.0.0";
}
