# Majoras Lamp

Firmware for Majora's Mask with WS2812 LEDs: animated horns, blinking/winking eyes, an OpenBeken-style web UI, and MQTT auto-discovery for Home Assistant.

## Wiring (Wemos D1 mini)

| Part | Pin | LEDs |
|---|---|---|
| Horns | D5 (GPIO14) | 5 |
| Eyes | D7 (GPIO13) | 2 (0 = left, 1 = right) |

Override pins and counts in `src/Config.h` or via `build_flags` in `platformio.ini` (e.g., `-DEYES_SWAP=1` if left/right eyes are swapped). On **ESP32-C3**, GPIO12-17 are reserved for flash, so that target uses GPIO4 (horns) and GPIO5 (eyes).

## First boot

1. Flash with PlatformIO (`pio run -t upload`), or upload `firmware/majora_d1_mini_v2.1.0.bin` via OTA if already on v2.
2. On first boot (or if Wi-Fi is unconfigured), the mask opens AP **Majora's Mask** (password: `majorasmask`) with captive portal; if it does not open automatically, browse to `http://192.168.4.1`.
3. Enter Wi-Fi (and optional MQTT) settings, save, and reboot.
4. Access the UI at **http://mascara.local** or the assigned IP.

If Wi-Fi drops for over 1 minute, the AP re-opens and retries connection every 3 minutes. Firmware 1.x credentials are imported automatically.

## Web login

- Default credentials: **admin** / **majora** (change under *Settings -> Web access*; a warning is shown until changed).
- Cookie sessions last until logout or reboot (up to 4 concurrent sessions). 3 failed attempts lock login for 10 s.
- HTTP Basic Auth is supported for scripts and Home Assistant `rest_command`:
  ```bash
  curl -u admin:password [http://mascara.local/api/act?a=blink](http://mascara.local/api/act?a=blink)
