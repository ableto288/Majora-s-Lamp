#ifndef CONFIG_H
#define CONFIG_H

/* ==========================================================================
 *  MAJORA GUIFI - Configuración de compilación
 *  Todo lo que lleva #ifndef se puede sobreescribir desde platformio.ini
 *  con build_flags = -DHORN_PIN=4 ...
 * ========================================================================== */

#define FW_VERSION "2.1.1"

/* ---------------------------- LEDs ------------------------------------- */

// Cuernos (tira WS2812 / NeoPixel)
#ifndef HORN_PIN
#define HORN_PIN 14  // D5 en Wemos D1 mini
#endif
#ifndef HORN_NUMBER
#define HORN_NUMBER 5
#endif
#ifndef HORN_MAX_BRIGHTNESS
#define HORN_MAX_BRIGHTNESS 255  // Tope físico (0-255) de los cuernos
#endif

// Ojos (2 LEDs WS2812: 0 = izquierdo, 1 = derecho)
#ifndef EYES_PIN
#define EYES_PIN 13  // D7 en Wemos D1 mini
#endif
#ifndef EYES_NUMBER
#define EYES_NUMBER 2
#endif
#ifndef MAX_EYE_BRIGHTNESS
#define MAX_EYE_BRIGHTNESS 40
#endif
#ifndef EYES_SWAP
#define EYES_SWAP 1
#endif

#define LED_FPS 50  // Refresco de animaciones

/* ---------------------------- WiFi ------------------------------------- */

#define SSID_AP "Majora's Mask"
#define PASS_AP "majorasmask"            // mínimo 8 caracteres
#define WIFI_CONNECT_TIMEOUT_MS 30000UL  // tiempo antes de abrir el AP
#define WIFI_RETRY_FROM_AP_MS 180000UL   // reintento STA estando en AP

/* ---------------------------- Servicios -------------------------------- */

#define DEVICE_NAME "mascara"  // hostname / mDNS -> http://mascara.local
#define HTTP_PORT 80

#define MQTT_DEFAULT_PORT 1883
#define HA_DISCOVERY_PREFIX "homeassistant"
// Acceso a la web (cámbialo desde Configuración tras el primer login)
#define WEB_DEFAULT_USER "admin"
#define WEB_DEFAULT_PASS "majora"
#define WEB_MAX_SESSIONS 4

#define SAVE_DEBOUNCE_MS \
  3000UL  // guarda el estado en flash tras 3 s sin cambios

#endif
