# Majora GUIFI v2.1

Firmware para la Máscara de Majora con LEDs WS2812: cuernos animados, ojos que parpadean y guiñan, interfaz web sencilla al estilo OpenBeken y una integración con Home Assistant que se configura sola por MQTT.

## Cableado (Wemos D1 mini)

| Parte   | Pin            | LEDs |
|---------|----------------|------|
| Cuernos | D5 (GPIO14)    | 5    |
| Ojos    | D7 (GPIO13)    | 2 (0 = izquierdo, 1 = derecho) |

Todo se cambia en `src/Config.h` o con `build_flags` en `platformio.ini`. Si el guiño izquierdo sale por el ojo derecho, pon `-DEYES_SWAP=1`.
En el **ESP32-C3** los GPIO 12-17 son de la flash, así que ese entorno usa GPIO4 (cuernos) y GPIO5 (ojos).

## Primer arranque

1. Flashea con PlatformIO (`pio run -t upload`), o sube `firmware/majora_d1_mini_v2.1.0.bin` desde la web (OTA) si ya tienes la v2.
2. Si no hay WiFi configurada, la máscara crea el AP **Majora's Mask** (contraseña `majorasmask`). Al conectarte se abre sola la página de configuración (portal cautivo); si no, entra en http://192.168.4.1
3. Pon tu WiFi y, si quieres, los datos de MQTT. Guarda y la máscara se reinicia.
4. Después la tienes en **http://mascara.local** o en su IP.

## Login (v2.1)

- Usuario por defecto **admin**, contraseña **majora**. Mientras no la cambies, la web muestra un aviso; se cambia en *Configuración → Acceso web*.
- La sesión va por cookie y dura hasta que pulses *Cerrar sesión* o se reinicie la máscara (caben 4 sesiones a la vez).
- Tras 3 intentos fallidos, el login se bloquea 10 s.
- Para scripts o `rest_command` de HA también vale HTTP Basic Auth: `curl -u admin:clave http://mascara.local/api/act?a=blink`
- Si dejas la contraseña vacía (casilla *Quitar el login*), el login se desactiva.
- Si olvidas la contraseña, borra la flash y vuelve a flashear: `pio run -t erase` y después `pio run -t upload`. Se pierde también la configuración WiFi y MQTT.

Si se cae la WiFi durante más de 1 minuto, vuelve a abrir el AP y reintenta conectar cada 3 minutos.
Las credenciales del firmware 1.x se importan solas.

## Efectos de los cuernos

| Efecto | Qué hace |
|---|---|
| Color fijo | El color que elijas |
| Arcoíris | El efecto original |
| Máscara de Majora | Morado, magenta, naranja, amarillo y verde de la máscara fluyendo |
| Horas finales | Latido doble rojo (lub-dub) que nace en el centro, como el último día |
| Luna cayendo | Brasas naranjas y rojas parpadeando como fuego |
| Canción del Tiempo | Cometa azul que recorre los cuernos *hacia atrás* con destellos |
| Cuatro Gigantes | Verde (Woodfall), hielo (Snowhead), azul (Great Bay) y ámbar (Ikana) rotando |
| Poseída | Aura morada de Skull Kid respirando con chispas rosas |
| Ira de Majora | Destellos caóticos, latigazos y relámpagos |
| Amanecer | "Dawn of a New Day": de la noche al amanecer, en bucle de 24 s |

La **velocidad** (1-10) se aplica a todos los efectos.

## Ojos

**Modos:** Automático (parpadea cada 3-9 s, a veces doble o guiño, y se pone rojo cada 5-15 min como antes), Fijo, Respiración, Mirada (izquierda y derecha), Furia (rojo temblando) y Ojos rojos.

**Acciones puntuales:** Parpadear, Doble parpadeo, Guiño izquierdo, Guiño derecho, Ojos rojos (transición, 1,5 s en rojo y vuelta) y Despertar (repite el encendido: primero los ojos, luego los cuernos).

## Home Assistant

1. Instala un broker MQTT (complemento **Mosquitto broker**) y la integración **MQTT** en HA.
2. En la web de la máscara: Configuración → activa MQTT, pon la IP del broker, el usuario y la contraseña.
3. El dispositivo aparece solo en *Ajustes → Dispositivos → MQTT* con:
   - `light` **Cuernos** y **Ojos** (encender/apagar, brillo, color y efectos/modos)
   - `switch` **Máscara** (todo encendido o apagado)
   - `number` **Velocidad efectos**
   - `button` Parpadear, Doble parpadeo, Guiño izquierdo, Guiño derecho, Ojos rojos, Despertar
   - `sensor` de diagnóstico: Señal WiFi, Tiempo activo, IP

Si HA se reinicia, la máscara vuelve a anunciarse sola.

Ejemplo de automatización: a las 3:00 ojos rojos y latido.

```yaml
automation:
  - alias: "Majora - Horas finales"
    trigger:
      - platform: time
        at: "03:00:00"
    action:
      - service: light.turn_on
        target: { entity_id: light.mascara_de_majora_cuernos }
        data: { effect: "Horas finales" }
      - service: button.press
        target: { entity_id: button.mascara_de_majora_ojos_rojos }
```

(Los `entity_id` dependen del nombre del dispositivo; búscalos en HA.)

### Topics MQTT (por si los quieres usar a mano)

Base por defecto: `majora_<últimos 6 hex de la MAC>`.

| Topic | Payload |
|---|---|
| `<base>/status` | `online` / `offline` (LWT) |
| `<base>/horns/set`, `/horns/state` | JSON de HA: `{"state":"ON","brightness":200,"color":{"r":255,"g":0,"b":0},"effect":"Arcoíris"}` |
| `<base>/eyes/set`, `/eyes/state` | Igual, con los modos de los ojos como `effect` |
| `<base>/power/set`, `/power/state` | `ON` / `OFF` |
| `<base>/speed/set`, `/speed/state` | `1`…`10` |
| `<base>/action/set` | `blink`, `double_blink`, `wink_l`, `wink_r`, `red`, `wake` |
| `<base>/diag` | `{"rssi":-60,"uptime":1234,"ip":"…"}` |

## API HTTP

```
GET  /api/state
GET  /api/set?p=h&on=1&bri=200&rgb=ff00aa&fx=3     (p=h cuernos, p=e ojos)
GET  /api/set?all=0|1
GET  /api/set?speed=1..10
GET  /api/act?a=blink|double_blink|wink_l|wink_r|red|wake
GET  /api/cfg     POST /api/cfg
GET  /api/reboot
POST /update      (firmware .bin)
GET  /toggle?state=0|1   (compatible con la v1)
```

## Qué se ha optimizado respecto a la v1

- **Antes se leía la flash en cada vuelta de `loop()`** (`getLastState()`); ahora el estado vive en RAM y se guarda en flash 3 s después del último cambio, así los sliders de HA no desgastan la memoria.
- Se ha quitado el `delay(2000)` dentro del handler asíncrono (en el ESP8266 podía colgar el chip) y se ha sustituido por un reinicio diferido.
- Motor de animación por tiempo a 50 FPS con fundidos suaves; solo se envía a los LEDs cuando un píxel cambia.
- Arreglados `setWifiSettings` (usaba `&&` en lugar de `||`) y el mensaje invertido de `setLastState`.
- La contraseña WiFi ya no sale por el puerto serie.
- WiFi no bloqueante con AP de rescate, portal cautivo, mDNS y reintentos.
- `platformio.ini`: se ha quitado `huge_app.csv` (en el ESP8266 no hacía nada y en el ESP32 impedía la OTA), se han quitado FauxmoESP (no se usaba) y `Preferences` del ESP32 (allí ya viene en el core), y se han corregido los pines del C3.
- Se ha quitado `data/index.html`, que era una página de prueba sin usar; la web va dentro del firmware.
