// Simplest possible module - a good template to copy for new ideas.
#pragma once
#include "../core/module.h"

class SolidModule : public Module {
  CRGB color = CRGB(255, 130, 0);
  bool breathe = false;

 public:
  const char* id() const override { return "solid"; }
  const char* name() const override { return "Solid Color"; }
  const char* description() const override { return "One color everywhere."; }

  void render(CRGB* leds, uint32_t ms) override {
    CRGB c = color;
    if (breathe) c.nscale8_video(beatsin8(10, 60, 255));
    fill_solid(leds, NUM_LEDS, c);
  }

  void describe(JsonArray f) override {
    Field::color(f, "color", "Color", color);
    Field::toggle(f, "breathe", "Breathe", breathe);
  }
  void apply(JsonObjectConst v) override {
    readColor(v, "color", color);
    readBool(v, "breathe", breathe);
  }
};
