#include "leds.h"

#include <Adafruit_NeoPixel.h>
#include <math.h>

#include "Config.h"

/* ==========================================================================
 *  Motor de animación
 *
 *  - Todo se calcula por tiempo (millis), sin delay(): el WiFi, la web y MQTT
 *    nunca se bloquean.
 *  - Cada frame se calcula entero y solo se envía a los LEDs si ha cambiado.
 *  - Capas:  efecto/modo  ->  acciones (parpadeo, guiño, rojo)  ->  brillo
 *            del usuario  ->  fundido de encendido/apagado  ->  tope físico.
 * ========================================================================== */

struct RGB {
  uint8_t r, g, b;
};

static Adafruit_NeoPixel stripHorns(HORN_NUMBER, HORN_PIN, NEO_GRB + NEO_KHZ800);
static Adafruit_NeoPixel stripEyes(EYES_NUMBER, EYES_PIN, NEO_GRB + NEO_KHZ800);

static RGB prevHorns[HORN_NUMBER];
static RGB prevEyes[EYES_NUMBER];

/* ----------------------------- utilidades ------------------------------ */

static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static inline float smooth(float x) {
  x = clampf(x, 0, 1);
  return x * x * (3 - 2 * x);
}
static inline float frand() { return (float)random(0, 10000) / 10000.0f; }
static inline bool chance(float perSecond, float dt) { return frand() < perSecond * dt; }

static inline RGB mix(RGB a, RGB b, float k) {
  k = clampf(k, 0, 1);
  return {(uint8_t)(a.r + (b.r - a.r) * k), (uint8_t)(a.g + (b.g - a.g) * k),
          (uint8_t)(a.b + (b.b - a.b) * k)};
}
static inline RGB scale(RGB c, float k) {
  k = clampf(k, 0, 1);
  return {(uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k)};
}
static inline RGB addc(RGB a, RGB b) {
  return {(uint8_t)min(255, a.r + b.r), (uint8_t)min(255, a.g + b.g),
          (uint8_t)min(255, a.b + b.b)};
}
static inline RGB hsv(float h, float s, float v) {
  h -= floorf(h);
  uint32_t c = Adafruit_NeoPixel::ColorHSV((uint16_t)(h * 65535), (uint8_t)(s * 255),
                                           (uint8_t)(v * 255));
  return {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
}
// Paleta circular: x en [0,1) recorre todos los colores y vuelve al primero
static RGB paletteWrap(const RGB* p, int n, float x) {
  x -= floorf(x);
  float f = x * n;
  int i = (int)f;
  return mix(p[i % n], p[(i + 1) % n], smooth(f - i));
}
// Keyframes no circulares: pos[] crecientes en [0,1]
static RGB keyframes(const float* pos, const RGB* col, int n, float x) {
  if (x <= pos[0]) return col[0];
  for (int i = 1; i < n; i++)
    if (x <= pos[i]) return mix(col[i - 1], col[i], smooth((x - pos[i - 1]) / (pos[i] - pos[i - 1])));
  return col[n - 1];
}

/* ------------------------- estado de animación ------------------------- */

static unsigned long lastFrameMs = 0;
static float hornT = 0;  // tiempo del efecto (escalado por velocidad)
static float eyeT = 0;   // tiempo real de los ojos

// Fundidos de encendido (0..1)
static float hornFade = 0, eyeFade = 0;
static unsigned long hornStartAfter = 0;  // retardo de los cuernos en el despertar
static bool prevAnyOn = false;

// Estado interno de algunos efectos
static float heat[HORN_NUMBER], heatTarget[HORN_NUMBER];
static float spark[HORN_NUMBER];
static RGB sparkColor[HORN_NUMBER];
static float sweepPos = -1;

// Ojos
enum LidType : uint8_t { LID_NONE, LID_BLINK, LID_DOUBLE, LID_WINK_L, LID_WINK_R };
static LidType lid = LID_NONE;
static unsigned long lidStart = 0;
static bool redActive = false;
static unsigned long redStart = 0;
static unsigned long nextAutoBlink = 0, nextAutoRed = 0;
static float furyNoise[2] = {1, 1};

/* ============================ CUERNOS ================================== */

static const RGB C_MAJORA[] = {{110, 0, 190}, {230, 0, 120}, {255, 70, 0}, {255, 180, 0}, {0, 210, 70}};
static const RGB C_GIANTS[] = {
    {0, 220, 40},     // Woodfall (pantano)
    {170, 210, 255},  // Snowhead (montaña)
    {0, 70, 255},     // Great Bay (océano)
    {255, 150, 0}};   // Ikana (cañón)

static void renderHorns(RGB* out, float t, float dt) {
  const int n = HORN_NUMBER;
  const RGB user = {mask.horns.r, mask.horns.g, mask.horns.b};
  const float center = (n - 1) / 2.0f;

  switch (mask.horns.effect) {
    case HE_SOLID:
      for (int i = 0; i < n; i++) out[i] = user;
      break;

    case HE_RAINBOW:  // el efecto original: ciclo completo en ~5 s
      for (int i = 0; i < n; i++) out[i] = hsv((float)i / n + t / 5.12f, 1, 1);
      break;

    case HE_MAJORA: {  // colores de la máscara fluyendo por los cuernos
      for (int i = 0; i < n; i++) {
        RGB c = paletteWrap(C_MAJORA, 5, (float)i / n * 0.6f + t / 9.0f);
        out[i] = scale(c, 0.8f + 0.2f * sinf(t * 2.7f + i * 1.3f));
      }
      break;
    }

    case HE_HEARTBEAT: {  // "Dawn of the Final Day": latido doble lub-dub
      const float period = 1.15f;
      for (int i = 0; i < n; i++) {
        float d = fabsf(i - center) / (center > 0 ? center : 1);
        float p = fmodf(t - d * 0.07f + 10 * period, period) / period;  // onda desde el centro
        float v = expf(-p * 16.0f);
        if (p > 0.24f) v = max(v, 0.65f * expf(-(p - 0.24f) * 16.0f));
        v = max(v, 0.05f);
        out[i] = scale(mix({150, 0, 0}, {255, 25, 0}, v), v);
      }
      break;
    }

    case HE_MOON: {  // fuego/brasas de la luna cayendo
      for (int i = 0; i < n; i++) {
        if (chance(7.0f, dt)) heatTarget[i] = 0.3f + 0.7f * frand();
        heat[i] += (heatTarget[i] - heat[i]) * clampf(dt * 10, 0, 1);
        static const float kp[] = {0, 0.45f, 0.8f, 1};
        static const RGB kc[] = {{30, 0, 0}, {220, 25, 0}, {255, 90, 0}, {255, 170, 30}};
        out[i] = scale(keyframes(kp, kc, 4, heat[i]), 0.8f + 0.2f * sinf(t * 0.6f));
      }
      break;
    }

    case HE_SONG_OF_TIME: {  // cometa azul que recorre los cuernos "hacia atrás"
      const float tail = 2.5f;
      float pos = (n - 1 + tail) - fmodf(t * 2.2f, n + tail * 2);
      for (int i = 0; i < n; i++) {
        float d = i - pos;  // la estela queda detrás (índices altos)
        RGB c = {0, 8, 45};
        if (d > -0.6f && d < tail) {
          float k = d < 0 ? 1 + d / 0.6f : 1 - d / tail;
          c = mix(c, {60, 200, 255}, k * k);
          if (fabsf(d) < 0.5f) c = mix(c, {255, 255, 255}, 0.5f * (1 - fabsf(d) * 2));
        }
        if (chance(0.25f, dt)) spark[i] = 1;
        spark[i] = max(0.0f, spark[i] - dt * 4);
        out[i] = mix(c, {200, 230, 255}, spark[i] * 0.8f);
      }
      break;
    }

    case HE_GIANTS: {  // cada cuerno es un gigante; rotan cada ~2,5 s
      float step = t / 2.5f;
      int base = (int)floorf(step);
      float k = smooth(((step - base) - 0.65f) / 0.35f);
      for (int i = 0; i < n; i++) {
        RGB c = mix(C_GIANTS[(i + base) % 4], C_GIANTS[(i + base + 1) % 4], k);
        out[i] = scale(c, 0.7f + 0.3f * sinf(t * 1.4f + i * 0.9f));
      }
      break;
    }

    case HE_POSSESSED: {  // aura morada de Skull Kid con chispas
      float breath = 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * 1.1f));
      for (int i = 0; i < n; i++) {
        if (chance(0.5f, dt)) spark[i] = 1;
        spark[i] = max(0.0f, spark[i] - dt * 2.5f);
        out[i] = mix(scale({80, 0, 120}, breath), {255, 40, 200}, spark[i]);
      }
      break;
    }

    case HE_WRATH: {  // destellos caóticos y latigazos
      if (chance(3.0f, dt)) {
        int i = random(0, n);
        spark[i] = 1;
        sparkColor[i] = random(0, 3) ? RGB{255, 0, 180} : RGB{255, 255, 255};
      }
      if (sweepPos < 0 && chance(0.35f, dt)) sweepPos = 0;
      if (chance(0.12f, dt))
        for (int i = 0; i < n; i++) spark[i] = 1, sparkColor[i] = {255, 200, 255};
      if (sweepPos >= 0) {
        int idx = (int)sweepPos;
        if (idx < n) spark[idx] = 1, sparkColor[idx] = {220, 0, 255};
        sweepPos += dt * n / 0.25f;
        if (sweepPos >= n) sweepPos = -1;
      }
      for (int i = 0; i < n; i++) {
        spark[i] = max(0.0f, spark[i] - dt * 9);
        RGB base = scale({45, 0, 70}, 0.6f + 0.4f * sinf(t * 5 + i * 2.1f));
        out[i] = mix(base, sparkColor[i], spark[i]);
      }
      break;
    }

    case HE_DAWN: {  // "Dawn of a New Day": de la noche al amanecer
      static const float kp[] = {0, 0.25f, 0.45f, 0.6f, 0.75f, 0.9f, 1};
      static const RGB kc[] = {{0, 0, 30},     {60, 0, 90},     {255, 50, 0},  {255, 140, 30},
                               {255, 200, 120}, {255, 200, 120}, {0, 0, 30}};
      float u = fmodf(t, 24.0f) / 24.0f;
      for (int i = 0; i < n; i++) out[i] = keyframes(kp, kc, 7, clampf(u - (float)i / n * 0.06f, 0, 1));
      break;
    }

    default:
      for (int i = 0; i < n; i++) out[i] = user;
  }
}

/* ============================== OJOS =================================== */

// Apertura del párpado (1 = abierto, 0 = cerrado) para una acción en curso
static float lidCurve(unsigned long el, int closeMs, int holdMs, int openMs) {
  if (el < (unsigned long)closeMs) return 1 - smooth((float)el / closeMs);
  el -= closeMs;
  if (el < (unsigned long)holdMs) return 0;
  el -= holdMs;
  if (el < (unsigned long)openMs) return smooth((float)el / openMs);
  return 1;
}

static void lidOpenness(unsigned long now, float& L, float& R) {
  L = R = 1;
  if (lid == LID_NONE) return;
  unsigned long el = now - lidStart;
  float v = 1;
  bool done = false;
  switch (lid) {
    case LID_BLINK:
      v = lidCurve(el, 70, 60, 120);
      done = el > 250;
      break;
    case LID_DOUBLE:
      v = el < 250 ? lidCurve(el, 70, 60, 120) : lidCurve(el - 370, 70, 60, 120);
      if (el >= 250 && el < 370) v = 1;
      done = el > 620;
      break;
    case LID_WINK_L:
    case LID_WINK_R:
      v = lidCurve(el, 120, 300, 180);
      done = el > 600;
      break;
    default:
      break;
  }
  if (lid == LID_WINK_L) L = v;
  else if (lid == LID_WINK_R) R = v;
  else L = R = v;
  if (done) lid = LID_NONE;
}

// Mezcla hacia rojo (0..1). Tiempos del firmware original: 2 s, 1,5 s, 2 s
static float redAmount(unsigned long now) {
  if (!redActive) return 0;
  unsigned long el = now - redStart;
  if (el < 2000) return smooth(el / 2000.0f);
  if (el < 3500) return 1;
  if (el < 5500) return 1 - smooth((el - 3500) / 2000.0f);
  redActive = false;
  return 0;
}

static void scheduleAuto(unsigned long now) {
  nextAutoBlink = now + random(3000, 9000);
  nextAutoRed = now + 60000UL * random(5, 16);  // cada 5-15 min, como antes
}

static void autoEyes(unsigned long now) {
  if ((long)(now - nextAutoBlink) >= 0) {
    nextAutoBlink = now + random(3000, 9000);
    int r = random(0, 100);
    if (r < 72) ledsTriggerAction(EA_BLINK);
    else if (r < 88) ledsTriggerAction(EA_DOUBLE_BLINK);
    else ledsTriggerAction(random(0, 2) ? EA_WINK_L : EA_WINK_R);
  }
  if ((long)(now - nextAutoRed) >= 0) {
    nextAutoRed = now + 60000UL * random(5, 16);
    ledsTriggerAction(EA_RED);
  }
}

static void renderEyes(RGB* out2, unsigned long now, float t, float dt) {
  RGB base = {mask.eyes.r, mask.eyes.g, mask.eyes.b};
  const RGB RED = {255, 0, 0};
  float lvl[2] = {1, 1};

  switch (mask.eyes.effect) {
    case EM_AUTO:
      autoEyes(now);
      break;
    case EM_BREATH:
      lvl[0] = lvl[1] = 0.2f + 0.8f * (0.5f - 0.5f * cosf(t * 2 * PI / 4.0f));
      break;
    case EM_LOOK: {  // mira a un lado y a otro con pausas
      float x = clampf(1.8f * sinf(t * 2 * PI / 6.0f), -1, 1);
      lvl[0] = 1 - 0.85f * max(0.0f, x);
      lvl[1] = 1 - 0.85f * max(0.0f, -x);
      break;
    }
    case EM_FURY:
      base = RED;
      for (int e = 0; e < 2; e++) {
        float target = 0.45f + 0.55f * frand();
        furyNoise[e] += (target - furyNoise[e]) * clampf(dt * 25, 0, 1);
        lvl[e] = furyNoise[e];
      }
      break;
    case EM_RED:
      base = RED;
      break;
    default:
      break;
  }

  base = mix(base, RED, redAmount(now));
  float L, R;
  lidOpenness(now, L, R);
  out2[0] = scale(base, lvl[0] * L);
  out2[1] = scale(base, lvl[1] * R);
}

/* ============================ API / bucle ============================== */

void ledsTriggerAction(EyeAction a) {
  unsigned long now = millis();
  switch (a) {
    case EA_BLINK: lid = LID_BLINK; lidStart = now; break;
    case EA_DOUBLE_BLINK: lid = LID_DOUBLE; lidStart = now; break;
    case EA_WINK_L: lid = LID_WINK_L; lidStart = now; break;
    case EA_WINK_R: lid = LID_WINK_R; lidStart = now; break;
    case EA_RED:
      if (!redActive) { redActive = true; redStart = now; }
      break;
    case EA_WAKE:  // apaga y repite la secuencia ojos -> cuernos
      hornFade = eyeFade = 0;
      hornStartAfter = now + 900;
      break;
    default: break;
  }
}

void ledsBegin() {
  stripHorns.begin();
  stripEyes.begin();
  stripHorns.clear();
  stripEyes.clear();
  stripHorns.show();
  stripEyes.show();
  for (int i = 0; i < HORN_NUMBER; i++) heat[i] = heatTarget[i] = 0.5f;
  randomSeed(micros() ^ ESP.getCycleCount());
  unsigned long now = millis();
  scheduleAuto(now);
  hornStartAfter = now + 900;  // despertar: primero ojos, luego cuernos
  lastFrameMs = now;
}

static float approach(float cur, float target, float upPerSec, float downPerSec, float dt) {
  if (cur < target) return min(target, cur + upPerSec * dt);
  return max(target, cur - downPerSec * dt);
}

void ledsLoop() {
  unsigned long now = millis();
  if (now - lastFrameMs < 1000 / LED_FPS) return;
  float dt = (now - lastFrameMs) / 1000.0f;
  if (dt > 0.2f) dt = 0.2f;
  lastFrameMs = now;

  // Velocidad 1..10 -> x0,33 .. x4 (5 = x1)
  float speed = powf(2.0f, (mask.speed - 5) / 2.5f);
  hornT += dt * speed;
  eyeT += dt;
  if (hornT > 100000) hornT = 0;
  if (eyeT > 100000) eyeT = 0;

  // Si se enciende algo estando todo apagado -> secuencia de despertar
  bool anyOn = mask.horns.on || mask.eyes.on;
  if (anyOn && !prevAnyOn) {
    hornStartAfter = mask.eyes.on ? now + 900 : now;
    scheduleAuto(now);
  }
  prevAnyOn = anyOn;

  float hornTarget = (mask.horns.on && (long)(now - hornStartAfter) >= 0) ? 1 : 0;
  eyeFade = approach(eyeFade, mask.eyes.on ? 1 : 0, 1 / 0.8f, 1 / 0.5f, dt);
  hornFade = approach(hornFade, hornTarget, 1 / 1.0f, 1 / 0.5f, dt);

  // ---- Cuernos ----
  RGB h[HORN_NUMBER];
  bool changed = false;
  if (hornFade > 0) renderHorns(h, hornT, dt * speed);
  float hk = hornFade * hornFade * (mask.horns.bri / 255.0f) * (HORN_MAX_BRIGHTNESS / 255.0f);
  for (int i = 0; i < HORN_NUMBER; i++) {
    RGB c = hornFade > 0 ? scale(h[i], hk) : RGB{0, 0, 0};
    if (memcmp(&c, &prevHorns[i], sizeof(RGB))) {
      prevHorns[i] = c;
      stripHorns.setPixelColor(i, c.r, c.g, c.b);
      changed = true;
    }
  }
  if (changed) stripHorns.show();

  // ---- Ojos ----
  RGB e2[2] = {{0, 0, 0}, {0, 0, 0}};
  if (eyeFade > 0) renderEyes(e2, now, eyeT, dt);
  float ek = eyeFade * eyeFade * (mask.eyes.bri / 255.0f) * (MAX_EYE_BRIGHTNESS / 255.0f);
  changed = false;
  for (int j = 0; j < EYES_NUMBER; j++) {
    int side = (j < (EYES_NUMBER + 1) / 2) ? 0 : 1;  // mitad izquierda / derecha
    if (EYES_SWAP) side ^= 1;
    RGB c = scale(e2[side], ek);
    // Que no se apague del todo por redondeo si el usuario pide brillo bajo
    if (c.r == 0 && c.g == 0 && c.b == 0 && ek > 0 && eyeFade >= 1) {
      RGB s = e2[side];
      if (s.r > 128) c.r = 1;
      if (s.g > 128) c.g = 1;
      if (s.b > 128) c.b = 1;
    }
    if (memcmp(&c, &prevEyes[j], sizeof(RGB))) {
      prevEyes[j] = c;
      stripEyes.setPixelColor(j, c.r, c.g, c.b);
      changed = true;
    }
  }
  if (changed) stripEyes.show();
}
