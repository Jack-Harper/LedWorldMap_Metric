// ============================================================================
//  Animations - a collection of ambient effects in one display.
//
//  Rainbow, plus effects inspired by the look of WLED's effects, written from
//  scratch for this map (no WLED code). Pick an effect, then tune Speed,
//  Intensity and the color palette. Every effect works on the map's grid (LED_POS col/row).
//
//  Adding an effect: add an id to the Fx enum, a row to fxTable() (same
//  order), a case in render(), and write the function.
// ============================================================================
#pragma once
#include "../core/module.h"

namespace AnimPal {
DEFINE_GRADIENT_PALETTE(sunset_gp){0,   120, 0,   0,   22,  179, 22,  0,   51,  255, 104, 0,   85,  167, 22, 18,
                                   135, 100, 0,   103, 198, 16,  0,   130, 255, 0,   0,   160};
DEFINE_GRADIENT_PALETTE(aurora_gp){0,   0,  30,  15,  70,  0,  200, 60,  140, 0,
                                   220, 150, 200, 90,  0,   190, 255, 170, 0,  120};
DEFINE_GRADIENT_PALETTE(ice_gp){0, 0, 0, 40, 90, 0, 50, 170, 180, 60, 170, 255, 255, 255, 255, 255};
DEFINE_GRADIENT_PALETTE(matrix_gp){0, 0, 0, 0, 120, 0, 90, 0, 220, 40, 255, 40, 255, 200, 255, 200};
}  // namespace AnimPal

class AnimationsModule : public Module {
 public:
  enum Fx : uint8_t {
    RAINBOW, PLASMA, NOISE, COLORWAVES, AURORA, TWINKLE, FIRE, MATRIX, RAIN, METEOR,
    RIPPLE, FIREWORKS, LIGHTNING, LIFE, OCEAN, SCANNER, JUGGLE, CONFETTI, SWIRL,
    FX_COUNT
  };
  enum Pal : uint8_t {
    P_AUTO, P_RAINBOW, P_PARTY, P_OCEAN, P_LAVA, P_FOREST, P_CLOUD, P_HEAT,
    P_SUNSET, P_AURORA, P_ICE, P_MATRIX, P_CUSTOM, PAL_COUNT
  };

  const char* id() const override { return "animations"; }
  const char* name() const override { return "Animations"; }
  const char* description() const override {
    return "Ambient effects: rainbow, fire, aurora, fireworks and more.";
  }

  void begin() override {
    for (int y = 0; y < GRID_H; y++)
      for (int x = 0; x < GRID_W; x++) grid[y][x] = -1;
    for (int x = 0; x < GRID_W; x++) { colTop[x] = -1; colBottom[x] = -1; }
    const float cx = (GRID_W - 1) / 2.0f, cy = (GRID_H - 1) / 2.0f;
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      grid[y][x] = i;
      if (colTop[x] < 0 || y < colTop[x]) colTop[x] = y;
      if (y > colBottom[x]) colBottom[x] = y;
      float dx = x - cx, dy = y - cy;
      angle8[i] = (uint8_t)((atan2f(dy, dx) + PI) * (255.0f / (2 * PI)));
      dist8[i] = (uint8_t)(sqrtf(dx * dx + dy * dy) * 8);
    }
    updatePalette();
  }

  void activate() override { restart = true; }

  void render(CRGB* leds, uint32_t ms) override {
    uint32_t dt = lastMs ? ms - lastMs : 0;
    if (dt > 100) dt = 100;
    lastMs = ms;
    // Effect time runs at real time when Speed = 50, twice as fast at 100.
    effT64 += (uint64_t)dt * speed;
    T = (uint32_t)(effT64 / 50);
    edt = dt * speed / 50;

    if (restart) {
      fill_solid(leds, NUM_LEDS, CRGB::Black);
      resetState();
      restart = false;
    }
    switch (fx) {
      case RAINBOW:    rainbow(leds); break;
      case PLASMA:     plasma(leds); break;
      case NOISE:      noise(leds); break;
      case COLORWAVES: colorWaves(leds); break;
      case AURORA:     aurora(leds); break;
      case TWINKLE:    twinkle(leds); break;
      case FIRE:       fire(leds); break;
      case MATRIX:     drops(leds, true); break;
      case RAIN:       drops(leds, false); break;
      case METEOR:     meteor(leds); break;
      case RIPPLE:     ripple(leds); break;
      case FIREWORKS:  fireworks(leds); break;
      case LIGHTNING:  lightning(leds); break;
      case LIFE:       life(leds); break;
      case OCEAN:      ocean(leds); break;
      case SCANNER:    scanner(leds); break;
      case JUGGLE:     juggle(leds); break;
      case CONFETTI:   confetti(leds); break;
      case SWIRL:      swirl(leds); break;
      default:         plasma(leds); break;
    }
  }

  void describe(JsonArray f) override {
    JsonArray o = Field::select(f, "effect", "Effect", fxTable()[fx].id);
    for (int i = 0; i < FX_COUNT; i++) Field::option(o, fxTable()[i].id, fxTable()[i].label);
    Field::range(f, "speed", "Speed", speed, 1, 100);
    Field::range(f, "intensity", "Intensity", intensity, 1, 100);
    if (fx == RAINBOW) {                   // only Rainbow has a direction
      JsonArray d = Field::select(f, "direction", "Direction", direction);
      Field::option(d, "eastwest", "East - west");
      Field::option(d, "northsouth", "North - south");
    } else {
      Field::hidden(f, "direction", direction);
    }
    JsonArray p = Field::select(f, "palette", "Colors", palTable()[palette].id);
    for (int i = 0; i < PAL_COUNT; i++) Field::option(p, palTable()[i].id, palTable()[i].label);
    if (palette == P_CUSTOM) {             // the two colors only matter for the Custom palette
      Field::color(f, "color1", "Custom 1", color1);
      Field::color(f, "color2", "Custom 2", color2);
    } else {
      Field::hidden(f, "color1", colorToHex(color1));
      Field::hidden(f, "color2", colorToHex(color2));
    }
    Field::note(f, fxTable()[fx].hint);      // what Intensity does for this effect
  }

  void apply(JsonObjectConst v) override {
    String s;
    if (v["effect"].is<const char*>()) {
      s = v["effect"].as<const char*>();
      for (int i = 0; i < FX_COUNT; i++)
        if (s == fxTable()[i].id && fx != i) { fx = (Fx)i; restart = true; }
    }
    if (v["palette"].is<const char*>()) {
      s = v["palette"].as<const char*>();
      for (int i = 0; i < PAL_COUNT; i++)
        if (s == palTable()[i].id) palette = (Pal)i;
    }
    readInt(v, "speed", speed);
    readInt(v, "intensity", intensity);
    speed = constrain(speed, 1, 100);
    intensity = constrain(intensity, 1, 100);
    readString(v, "direction", direction);
    readColor(v, "color1", color1);
    readColor(v, "color2", color2);
    updatePalette();
  }

  String status() override { return String(fxTable()[fx].label) + " - " + fxTable()[fx].hint; }

 private:
  struct FxInfo { const char* id; const char* label; const char* hint; Pal pal; };
  struct PalInfo { const char* id; const char* label; };

  static const FxInfo* fxTable() {
    static const FxInfo t[FX_COUNT] = {
      {"rainbow",    "Rainbow",       "Intensity: how much of the rainbow fits across the map.", P_RAINBOW},
      {"plasma",     "Plasma",        "Intensity: size of the blobs.",            P_PARTY},
      {"noise",      "Noise",         "Intensity: zoom.",                         P_LAVA},
      {"colorwaves", "Color waves",  "Intensity: colors across the map.",       P_SUNSET},
      {"aurora",     "Aurora",        "Intensity: how bright it stays toward the middle.", P_AURORA},
      {"twinkle",    "Twinkle",       "Intensity: how busy it is.",               P_AUTO},
      {"fire",       "Fire",          "Intensity: flame height.",                 P_HEAT},
      {"matrix",     "Matrix",        "Intensity: how many streams.",             P_MATRIX},
      {"rain",       "Rain",          "Intensity: how hard it rains.",            P_ICE},
      {"meteor",     "Meteors",       "Intensity: trail length.",                 P_RAINBOW},
      {"ripple",     "Ripples",       "Intensity: how often a ripple starts.",    P_OCEAN},
      {"fireworks",  "Fireworks",     "Intensity: how many fireworks.",           P_RAINBOW},
      {"lightning",  "Lightning",     "Intensity: how often lightning strikes.",  P_ICE},
      {"life",       "Game of Life",  "Intensity: how many cells it starts with.", P_RAINBOW},
      {"ocean",      "Ocean",         "Intensity: whitecaps.",                    P_OCEAN},
      {"scanner",    "Scanner",       "Intensity: trail length.",                 P_RAINBOW},
      {"juggle",     "Juggle",        "Intensity: number of dots.",               P_PARTY},
      {"confetti",   "Confetti",      "Intensity: how much confetti.",            P_PARTY},
      {"swirl",      "Swirl",         "Intensity: how tightly it spirals.",       P_RAINBOW},
    };
    return t;
  }
  static const PalInfo* palTable() {
    static const PalInfo t[PAL_COUNT] = {
      {"auto", "Default"}, {"rainbow", "Rainbow"}, {"party", "Party"},
      {"ocean", "Ocean"},       {"lava", "Lava"},       {"forest", "Forest"},
      {"cloud", "Cloud"},       {"heat", "Heat"},       {"sunset", "Sunset"},
      {"aurora", "Aurora"},     {"ice", "Ice"},         {"matrix", "Matrix green"},
      {"custom", "Custom (colors below)"},
    };
    return t;
  }

  // ---- settings
  Fx fx = PLASMA;
  Pal palette = P_AUTO;
  int speed = 50;
  int intensity = 50;
  String direction = "eastwest";
  CRGB color1 = CRGB(255, 130, 0);
  CRGB color2 = CRGB(0, 90, 255);

  // ---- shared state
  CRGBPalette16 pal;
  bool restart = true;
  uint32_t lastMs = 0;
  uint64_t effT64 = 0;
  uint32_t T = 0;      // effect time, ms (scaled by Speed)
  uint32_t edt = 0;    // effect time since the last frame, ms
  uint32_t stepAcc = 0;
  float tw[NUM_LEDS];                // Twinkle: brightness 0..1 per LED
  uint8_t twIdx[NUM_LEDS];           // Twinkle: palette position per LED (picked when it relights)
  int16_t grid[GRID_H][GRID_W];      // LED index per cell, -1 = no LED
  int8_t colTop[GRID_W], colBottom[GRID_W];
  uint8_t angle8[NUM_LEDS], dist8[NUM_LEDS];

  // ---- per-effect state
  uint8_t cells[GRID_W][GRID_H];     // fire heat / drop trails
  int8_t headY[GRID_W];              // matrix / rain drop heads
  struct Mover { float x, y, vx, vy; uint8_t hue, life; bool on; };
  static const int MAX_MOVERS = 80;
  Mover mv[MAX_MOVERS];              // meteors, ripples (x,y = centre, vx = radius), sparks
  uint16_t dotPhase[16];
  // lightning
  uint32_t nextAt = 0;
  uint8_t strobes = 0, flashBri = 0;
  bool flashOn = false;
  float flashX = 0, flashY = 0, flashR = 3;
  // life
  bool alive[GRID_H][GRID_W];
  uint8_t age[GRID_H][GRID_W];
  uint8_t shown[NUM_LEDS];
  uint32_t lifeHashes[4];
  uint16_t generation = 0, stagnant = 0;

  void updatePalette() {
    Pal p = palette == P_AUTO ? fxTable()[fx].pal : palette;
    switch (p) {
      case P_RAINBOW: pal = RainbowColors_p; break;
      case P_PARTY:   pal = PartyColors_p; break;
      case P_OCEAN:   pal = OceanColors_p; break;
      case P_LAVA:    pal = LavaColors_p; break;
      case P_FOREST:  pal = ForestColors_p; break;
      case P_CLOUD:   pal = CloudColors_p; break;
      case P_HEAT:    pal = HeatColors_p; break;
      case P_SUNSET:  pal = AnimPal::sunset_gp; break;
      case P_AURORA:  pal = AnimPal::aurora_gp; break;
      case P_ICE:     pal = AnimPal::ice_gp; break;
      case P_MATRIX:  pal = AnimPal::matrix_gp; break;
      case P_CUSTOM:  pal = CRGBPalette16(color1, color2, color1); break;
      default:        pal = RainbowColors_p; break;
    }
  }

  void resetState() {
    memset(cells, 0, sizeof(cells));
    for (int x = 0; x < GRID_W; x++) headY[x] = -1;
    for (int k = 0; k < MAX_MOVERS; k++) mv[k].on = false;
    for (int k = 0; k < 16; k++) dotPhase[k] = random16();
    stepAcc = 0;
    nextAt = T + 500;
    strobes = 0;
    flashOn = false;
    seedLife();
    for (int i = 0; i < NUM_LEDS; i++) { tw[i] = rnd(); twIdx[i] = random8(); }
  }

  // ---- helpers
  CRGB col(uint8_t idx, uint8_t bri = 255) const { return ColorFromPalette(pal, idx, bri, LINEARBLEND); }
  int at(int x, int y) const { return (x < 0 || y < 0 || x >= GRID_W || y >= GRID_H) ? -1 : grid[y][x]; }

  static uint32_t umin(uint32_t a, uint32_t b) { return a < b ? a : b; }

  static float rnd() { return random16() * (1.0f / 65535.0f); }
  static uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dUL; x ^= x >> 15; x *= 0x846ca68bUL; x ^= x >> 16;
    return x;
  }

  // Fade everything; amount is per 20 ms of effect time.
  void fadeAll(CRGB* leds, int per20ms) {
    int a = (int)(per20ms * edt / 20);
    if (a <= 0) a = edt ? 1 : 0;
    if (a > 255) a = 255;
    if (a) fadeToBlackBy(leds, NUM_LEDS, a);
  }

  // Add a color at a fractional grid position, spread over the 4 nearest cells.
  void plotSoft(CRGB* leds, float px, float py, const CRGB& c) {
    int x0 = (int)floorf(px), y0 = (int)floorf(py);
    float ax = px - x0, ay = py - y0;
    const float w[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
    const int dx[4] = {0, 1, 0, 1}, dy[4] = {0, 0, 1, 1};
    for (int k = 0; k < 4; k++) {
      int i = at(x0 + dx[k], y0 + dy[k]);
      if (i < 0) continue;
      CRGB s = c;
      s.nscale8_video((uint8_t)(w[k] * 255));
      leds[i] += s;
    }
  }

  // Chance that something with a given rate (per second, in effect time) happens this frame.
  bool chance(float perSecond) { return random16() < perSecond * edt * 65.535f; }

  void randomCell(float& x, float& y) {
    int i = random16(NUM_LEDS);
    x = LED_POS[i].col;
    y = LED_POS[i].row;
  }

  // ======================================================================
  //  Effects
  // ======================================================================

  void rainbow(CRGB* leds) {
    bool ns = direction == "northsouth";
    int span = ns ? GRID_H : GRID_W;
    uint32_t spread = intensity * 2;                 // % of the palette across the map (50 -> 100%)
    uint8_t shift = T / 50;                          // 20 steps a second at Speed 50
    for (int i = 0; i < NUM_LEDS; i++) {
      int p = ns ? LED_POS[i].row : LED_POS[i].col;
      leds[i] = col((uint8_t)(p * 255L * spread / 100 / span) - shift);
    }
  }

  void plasma(CRGB* leds) {
    uint8_t sc = 26 - intensity / 5;   // smaller = bigger blobs
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      uint8_t a = sin8((uint8_t)(x * sc + (T >> 3)));
      uint8_t b = cos8((uint8_t)(y * sc * 3 / 2 - (T >> 4)));
      uint8_t c = sin8((uint8_t)((x + y) * sc / 2 + (T >> 5)));
      leds[i] = col((uint8_t)((a + b + c) / 3 + (T >> 6)));
    }
  }

  void noise(CRGB* leds) {
    uint16_t sc = 15 + intensity * 2;
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      int n = inoise8(x * sc, y * sc, (uint16_t)(T / 4));
      n = constrain((n - 40) * 3 / 2, 0, 255);
      leds[i] = col((uint8_t)(n + (T >> 7)));
    }
  }

  void colorWaves(CRGB* leds) {
    uint8_t span = 1 + intensity / 6;
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      uint8_t idx = x * span + sin8((uint8_t)(y * 20 + (T >> 3))) / 3 + (T >> 4);
      uint8_t bri = 150 + scale8(sin8((uint8_t)(x * 18 + y * 10 - (T >> 2))), 105);
      leds[i] = col(idx, bri);
    }
  }

  void aurora(CRGB* leds) {
    // Moving curtains of light over the whole map, brightest along the top and
    // bottom edges. Intensity = how bright it stays toward the middle rows
    // (1 = almost dark in the middle, 100 = as bright as the edges).
    const float mid = (GRID_H - 1) / 2.0f, minB = intensity / 100.0f;
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      float e = fabsf(y - mid) / mid;                                // 0 middle row .. 1 top/bottom
      float w = minB + (1 - minB) * e * e;
      int curtain = inoise8(x * 70, y * 25, (uint16_t)(T / 6));      // folds, drifting sideways
      curtain = constrain((curtain - 60) * 2, 0, 255);
      uint8_t shimmer = inoise8(x * 30 + 3000, y * 90, (uint16_t)(T / 3));
      float b = curtain * w * (0.7f + shimmer / 512.0f);
      uint8_t bri = (uint8_t)(b > 255 ? 255 : b);
      uint8_t idx = inoise8(x * 20 + 9000, (uint16_t)(T / 10)) + y * 6;
      leds[i] = col(idx, bri);
    }
  }

  // Twinkle, as in WorldMatrix (effects.cpp / layers.cpp): every LED slowly
  // fades (2-4 % per step); once it is dim it may relight to 50-100 % on its
  // own, so nothing ever lines up into waves. 12.5 steps a second at Speed 50.
  // Each value tints one color: dim = a dark shade of it, the brightest lean
  // toward white. "Default" colors = WorldMatrix's blue (60, 120, 255);
  // any other palette gives each LED a random color from it when it relights.
  void twinkle(CRGB* leds) {
    stepAcc += edt;
    int steps = 0;
    const float chance = 0.08f * intensity / 50.0f;      // Intensity 50 = WorldMatrix
    while (stepAcc >= 80 && steps < 8) {
      stepAcc -= 80;
      steps++;
      for (int i = 0; i < NUM_LEDS; i++) {
        float last = tw[i], v = last * (0.96f + 0.02f * rnd());
        if (last <= 0.18f + 0.04f * rnd() && rnd() < chance) { v = 0.5f + 0.5f * rnd(); twIdx[i] = random8(); }
        tw[i] = v;
      }
    }
    if (steps == 8) stepAcc = 0;
    const bool own = palette == P_AUTO;
    for (int i = 0; i < NUM_LEDS; i++) {
      CRGB c = own ? CRGB(60, 120, 255) : col(twIdx[i]);
      float m = tw[i], k = powf(m, 2 + m * 0.5f), hl = powf(m, 4 + m * 0.5f) * 0.5f;
      leds[i] = CRGB((uint8_t)(c.r * k + (255 - c.r) * hl), (uint8_t)(c.g * k + (255 - c.g) * hl),
                     (uint8_t)(c.b * k + (255 - c.b) * hl));
    }
  }

  void fire(CRGB* leds) {
    stepAcc += edt;
    int steps = 0;
    while (stepAcc >= 30 && steps < 4) {
      stepAcc -= 30;
      steps++;
      uint8_t cooling = 95 - intensity * 6 / 10;
      uint8_t sparking = 60 + intensity;
      for (int x = 0; x < GRID_W; x++) {
        if (colBottom[x] < 0) continue;
        int h = colBottom[x] - colTop[x] + 1;
        uint8_t* heat = cells[x];                       // heat[0] = bottom
        uint8_t cool = (uint8_t)umin(250, cooling * 10 / h + 2);
        for (int k = 0; k < h; k++) heat[k] = qsub8(heat[k], random8(0, cool));
        for (int k = h - 1; k >= 2; k--) heat[k] = (heat[k - 1] + heat[k - 2] + heat[k - 2]) / 3;
        if (random8() < sparking) {
          int k = random8(h < 3 ? h : 3);
          heat[k] = qadd8(heat[k], random8(160, 255));
        }
      }
    }
    for (int x = 0; x < GRID_W; x++) {
      if (colBottom[x] < 0) continue;
      int h = colBottom[x] - colTop[x] + 1;
      for (int k = 0; k < h; k++) {
        int i = at(x, colBottom[x] - k);
        if (i >= 0) leds[i] = col(scale8(cells[x][k], 240));
      }
    }
  }

  // Matrix (long green streams) and Rain (short, sparse drops) share this.
  void drops(CRGB* leds, bool matrix) {
    uint32_t stepMs = matrix ? 70 : 45;
    uint8_t keep = matrix ? 200 : 130;
    uint8_t spawn = matrix ? 2 + intensity / 3 : 1 + intensity / 7;
    stepAcc += edt;
    int steps = 0;
    while (stepAcc >= stepMs && steps < 4) {
      stepAcc -= stepMs;
      steps++;
      for (int x = 0; x < GRID_W; x++)
        for (int y = 0; y < GRID_H; y++) cells[x][y] = scale8(cells[x][y], keep);
      for (int x = 0; x < GRID_W; x++) {
        if (headY[x] >= 0) {
          if (++headY[x] >= GRID_H) headY[x] = -1;
          else cells[x][headY[x]] = 255;
        } else if (random8() < spawn) {
          headY[x] = 0;
          cells[x][0] = 255;
        }
      }
    }
    for (int x = 0; x < GRID_W; x++)
      for (int y = 0; y < GRID_H; y++) {
        int i = at(x, y);
        if (i >= 0) leds[i] = col(cells[x][y], cells[x][y]);
      }
  }

  void meteor(CRGB* leds) {
    uint8_t decay = 12 + (100 - intensity) * 6 / 10;
    for (int i = 0; i < NUM_LEDS; i++)
      if (random8() < 170) leds[i].nscale8(255 - (uint8_t)umin(255, decay * edt / 20 + 1));
    int active = 0;
    float s = edt / 1000.0f;
    for (int k = 0; k < 4; k++) {
      Mover& m = mv[k];
      if (!m.on) continue;
      active++;
      m.x += m.vx * s;
      m.y += m.vy * s;
      if (m.y > GRID_H + 1 || m.x < -3 || m.x > GRID_W + 2) { m.on = false; continue; }
      plotSoft(leds, m.x, m.y, col(m.hue));
    }
    int want = 1 + intensity / 30;
    if (active < want && chance(3.0f)) {
      for (int k = 0; k < 4; k++)
        if (!mv[k].on) {
          Mover& m = mv[k];
          bool right = random8() & 1;
          m.x = random8(GRID_W);
          m.y = -1;
          m.vx = (right ? 1 : -1) * (4 + random8(5));
          m.vy = 6 + random8(5);
          m.hue = random8();
          m.on = true;
          break;
        }
    }
  }

  void ripple(CRGB* leds) {
    fadeAll(leds, 40);
    const float maxR = 9;
    float s = edt / 1000.0f;
    for (int k = 0; k < 8; k++) {
      Mover& m = mv[k];
      if (!m.on) continue;
      m.vx += 7 * s;                                  // radius
      if (m.vx > maxR) { m.on = false; continue; }
      float fade = 1 - m.vx / maxR;
      for (int i = 0; i < NUM_LEDS; i++) {
        float dx = LED_POS[i].col - m.x, dy = LED_POS[i].row - m.y;
        float d = fabsf(sqrtf(dx * dx + dy * dy) - m.vx);
        if (d < 1) leds[i] += col(m.hue, (uint8_t)((1 - d) * fade * 255));
      }
    }
    if (chance(0.3f + intensity * 0.04f))
      for (int k = 0; k < 8; k++)
        if (!mv[k].on) {
          randomCell(mv[k].x, mv[k].y);
          mv[k].vx = 0;
          mv[k].hue = random8();
          mv[k].on = true;
          break;
        }
  }

  void fireworks(CRGB* leds) {
    fadeAll(leds, 45);
    float s = edt / 1000.0f;
    for (int k = 0; k < MAX_MOVERS; k++) {
      Mover& m = mv[k];
      if (!m.on) continue;
      int life = m.life - (int)(edt * 0.3f);
      if (life <= 0) { m.on = false; continue; }
      m.life = life;
      m.vy += 5 * s;                                  // gravity
      m.vx *= 0.985f;
      m.vy *= 0.985f;
      m.x += m.vx * s;
      m.y += m.vy * s;
      plotSoft(leds, m.x, m.y, col(m.hue, scale8(m.life, random8(170, 255))));
    }
    if (chance(0.25f + intensity * 0.03f)) {
      float cx, cy;
      randomCell(cx, cy);
      uint8_t hue = random8();
      int n = 14 + random8(10);
      for (int k = 0; k < MAX_MOVERS && n > 0; k++) {
        if (mv[k].on) continue;
        float a = random16() * (2 * PI / 65536.0f), v = 2.5f + random8(50) / 10.0f;
        mv[k] = {cx, cy, cosf(a) * v, sinf(a) * v, (uint8_t)(hue + random8(24)), 255, true};
        n--;
      }
      int i = at((int)cx, (int)cy);
      if (i >= 0) leds[i] = CRGB::White;
    }
  }

  void lightning(CRGB* leds) {
    fill_solid(leds, NUM_LEDS, CRGB(2, 3, 12));         // night sky
    if ((int32_t)(T - nextAt) >= 0) {
      if (strobes == 0) {
        randomCell(flashX, flashY);
        flashR = 2 + random8(4);
        strobes = 2 + random8(3);
        flashOn = true;
        flashBri = 255;
        nextAt = T + 30 + random8(50);
      } else if (flashOn) {
        flashOn = false;
        strobes--;
        nextAt = T + (strobes ? 50 + random8(120)
                              : 300 + random16(100 + (100 - intensity) * 60));
      } else {
        flashOn = true;
        flashBri = 120 + random8(135);
        nextAt = T + 20 + random8(60);
      }
    }
    if (!flashOn) return;
    for (int i = 0; i < NUM_LEDS; i++) {
      float dx = LED_POS[i].col - flashX, dy = LED_POS[i].row - flashY;
      float d = sqrtf(dx * dx + dy * dy);
      if (d < flashR) leds[i] = col(240, (uint8_t)(flashBri * (1 - d / flashR)));
    }
  }

  void seedLife() {
    uint8_t density = 30 + intensity;
    for (int y = 0; y < GRID_H; y++)
      for (int x = 0; x < GRID_W; x++) {
        alive[y][x] = grid[y][x] >= 0 && random8() < density;
        age[y][x] = 0;
      }
    generation = 0;
    stagnant = 0;
    for (int k = 0; k < 4; k++) lifeHashes[k] = k + 1;
  }

  void lifeStep() {
    static bool next[GRID_H][GRID_W];
    uint32_t h = 2166136261UL;
    int pop = 0;
    for (int y = 0; y < GRID_H; y++)
      for (int x = 0; x < GRID_W; x++) {
        if (grid[y][x] < 0) { next[y][x] = false; continue; }
        int n = 0;
        for (int dy = -1; dy <= 1; dy++)
          for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            int xx = (x + dx + GRID_W) % GRID_W, yy = (y + dy + GRID_H) % GRID_H;   // wraps around
            n += alive[yy][xx];
          }
        bool a = alive[y][x] ? (n == 2 || n == 3) : n == 3;
        next[y][x] = a;
        if (a) {
          pop++;
          h = (h ^ (y * GRID_W + x)) * 16777619UL;
        }
      }
    for (int y = 0; y < GRID_H; y++)
      for (int x = 0; x < GRID_W; x++) {
        age[y][x] = next[y][x] ? (alive[y][x] ? qadd8(age[y][x], 1) : 0) : 0;
        alive[y][x] = next[y][x];
      }
    generation++;
    bool repeat = false;
    for (int k = 0; k < 4; k++) repeat |= lifeHashes[k] == h;
    for (int k = 3; k > 0; k--) lifeHashes[k] = lifeHashes[k - 1];
    lifeHashes[0] = h;
    stagnant = repeat ? stagnant + 1 : 0;
    if (pop == 0 || stagnant > 8 || generation > 600) seedLife();
  }

  void life(CRGB* leds) {
    stepAcc += edt;
    if (stepAcc >= 500) {
      stepAcc = 0;
      lifeStep();
    }
    uint8_t fadeStep = (uint8_t)umin(255, edt + 1);
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      shown[i] = alive[y][x] ? qadd8(shown[i], fadeStep) : qsub8(shown[i], fadeStep);
      leds[i] = col((uint8_t)(age[y][x] * 12 + (T >> 8)), shown[i]);
    }
  }

  void ocean(CRGB* leds) {
    for (int i = 0; i < NUM_LEDS; i++) {
      int x = LED_POS[i].col, y = LED_POS[i].row;
      uint8_t w1 = sin8((uint8_t)(x * 12 + y * 5 + (T >> 3)));
      uint8_t w2 = sin8((uint8_t)(x * 7 - y * 11 - (T >> 4) + 40));
      uint8_t w3 = cos8((uint8_t)(x * 19 + y * 9 + T / 24));
      uint8_t v = (w1 + w2 + w3) / 3;
      CRGB c = col((uint8_t)(v / 2 + (T >> 7)), 110 + v / 2);
      uint8_t crest = qsub8(v, 230 - intensity);
      c += CRGB(crest, crest, crest);
      leds[i] = c;
    }
  }

  void scanner(CRGB* leds) {
    fadeAll(leds, 6 + (100 - intensity) / 2);
    const uint32_t period = 3000;
    float f = (T % period) / (float)period;
    float px = (f < 0.5f ? f * 2 : 2 - f * 2) * (GRID_W - 1);
    for (int i = 0; i < NUM_LEDS; i++) {
      float d = fabsf(LED_POS[i].col - px);
      if (d < 1) leds[i] += col((uint8_t)((T >> 5) + LED_POS[i].row * 8), (uint8_t)((1 - d) * 255));
    }
  }

  void juggle(CRGB* leds) {
    fadeAll(leds, 12);
    int n = 2 + intensity / 15;
    for (int k = 0; k < n && k < 8; k++) {
      dotPhase[k * 2] += edt * (9 + k * 2);
      dotPhase[k * 2 + 1] += edt * (13 + k * 3);
      float px = (sin16(dotPhase[k * 2]) / 65534.0f + 0.5f) * (GRID_W - 1);
      float py = (sin16(dotPhase[k * 2 + 1]) / 65534.0f + 0.5f) * (GRID_H - 1);
      plotSoft(leds, px, py, col((uint8_t)(k * 256 / n + (T >> 6))));
    }
  }

  void confetti(CRGB* leds) {
    fadeAll(leds, 7);
    float rate = 5 + intensity * 1.2f;     // per second
    float expect = rate * edt / 1000.0f;
    int n = (int)expect;
    if (random16() < (expect - n) * 65535) n++;
    while (n-- > 0) leds[random16(NUM_LEDS)] += col((uint8_t)(random8(64) + (T >> 6)));
  }

  void swirl(CRGB* leds) {
    uint8_t twist = 2 + intensity / 8;
    for (int i = 0; i < NUM_LEDS; i++)
      leds[i] = col((uint8_t)(angle8[i] + dist8[i] * twist / 8 - (T >> 3)));
  }
};
