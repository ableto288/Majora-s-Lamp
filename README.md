# Majoras Lamp (V1)

Arduino firmware for addressable NeoPixel/WS2812B LEDs driving **horns** and **eyes** with non-blocking `millis()` timing.

## Hardware

| Component | Pin | Notes |
| :--- | :--- | :--- |
| Horns LED strip | `10` | 5 LEDs, `NEO_GRB + NEO_KHZ800` |
| Eyes LED strip | `A3` | 2 LEDs, `NEO_GRB + NEO_KHZ800`, max brightness `40` |

## Dependencies

- `Adafruit_NeoPixel`
- `Arduino`

## Behavior

1. **Startup**: Clears both strips, waits 2 s, seeds RNG from `TCNT1`.
2. **Eyes fade-in**: Ramps green brightness up to `MAX_EYE_BRIGHTNESS` (100 ms step), then enables `opening`.
3. **Horns rainbow**: Fades HSV brightness up to 255 and cycles hue (20 ms step).
4. **Eye effects**: After a random 5–15 min delay, picks an effect:
   - `1` (Blink): Toggles green/off for a random count.
   - `2` (Fade): Transitions green to red (1.5 s hold at max red), then back to green.
   - `3` (Spotlight): Placeholder timer branch (no LED output yet).

## Serial Output

- `9600` baud: logs startup brightness steps, `EYES EXIT`, effect triggers, and blink counts.
