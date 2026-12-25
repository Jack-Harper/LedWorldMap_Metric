// A display for a number per LED from built-in data (Population, YouTube
// Viewers): each LED glows from the "few" color (dim) to the "many" color
// (bright). Subclasses give the data, the names and the default colors.
#pragma once
#include <math.h>
#include "module.h"

class DataMapModule : public Module {
 protected:
  const uint32_t* data;
  float floorCount;                       // the log scale starts here
  CRGB fewColor, manyColor;
  String scale = "log";
  int minBri = 15;                        // % brightness for the emptiest LEDs

  float level[NUM_LEDS];                  // 0..1 per LED, -1 = nothing / hidden
  uint32_t maxVal = 1, minVal = 1;

  // the line under the settings: totals, source
  virtual String about() const = 0;

  static String withCommas(uint32_t v) {
    String s = String(v), out;
    for (int i = 0; i < (int)s.length(); i++) {
      if (i && (s.length() - i) % 3 == 0) out += ',';
      out += s[i];
    }
    return out;
  }

  void computeLevels() {
    maxVal = 1;
    minVal = 0xFFFFFFFF;
    for (int i = 0; i < NUM_LEDS; i++) {
      uint32_t v = data[i];
      if (!v) continue;
      if (v > maxVal) maxVal = v;
      if (v < minVal) minVal = v;
    }
    float lo = log10f(fmaxf(minVal, floorCount)), hi = log10f((float)maxVal);
    if (hi <= lo) hi = lo + 1;
    for (int i = 0; i < NUM_LEDS; i++) {
      uint32_t v = data[i];
      if (!v) {
        level[i] = -1;
        continue;
      }
      float f;
      if (scale == "linear") f = (float)v / maxVal;
      else if (scale == "sqrt") f = sqrtf((float)v / maxVal);
      else f = (log10f(fmaxf(v, 1.0f)) - lo) / (hi - lo);
      level[i] = clamp01(f);
    }
  }

 public:
  DataMapModule(const uint32_t* d, float floorCount_, CRGB few, CRGB many)
      : data(d), floorCount(floorCount_), fewColor(few), manyColor(many) {
    computeLevels();
  }

  void render(CRGB* leds, uint32_t ms) override {
    float base = minBri / 100.0f;
    for (int i = 0; i < NUM_LEDS; i++) {
      float f = level[i];
      if (f < 0) {
        leds[i] = CRGB::Black;
        continue;
      }
      CRGB c = blend(fewColor, manyColor, (uint8_t)(f * 255));
      float b = base + (1 - base) * f;
      c.nscale8_video((uint8_t)(b * 255));
      leds[i] = c;
    }
  }

  void describe(JsonArray f) override {
    Field::color(f, "few", "Few", fewColor);
    Field::color(f, "many", "Many", manyColor);
    JsonArray o = Field::select(f, "scale", "Scale", scale);
    Field::option(o, "log", "Even (log)");
    Field::option(o, "sqrt", "Balanced");
    Field::option(o, "linear", "Linear");
    Field::range(f, "minBri", "Minimum brightness", minBri, 0, 60, 1, "%");
    Field::note(f, about().c_str());
  }

  void apply(JsonObjectConst v) override {
    readColor(v, "few", fewColor);
    readColor(v, "many", manyColor);
    String old = scale;
    readString(v, "scale", scale);
    readInt(v, "minBri", minBri);
    if (scale != old) computeLevels();
  }
};
