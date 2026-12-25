// Helps while building: check the chain order and find a specific LED.
#pragma once
#include "../core/module.h"

class WiringTestModule : public Module {
  String mode = "chase";
  int index = 0;
  int speed = 10;  // LEDs per second in chase mode

 public:
  const char* id() const override { return "wiring"; }
  const char* name() const override { return "Wiring Test"; }
  const char* description() const override {
    return "Check the wiring.";
  }

  void render(CRGB* leds, uint32_t ms) override {
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    if (mode == "chase") {
      int i = (uint32_t)ms * speed / 1000 % NUM_LEDS;
      for (int k = 0; k < 4; k++) {                 // short fading tail
        int j = (i - k + NUM_LEDS) % NUM_LEDS;
        leds[j] = CRGB(255 >> k, 255 >> k, 255 >> k);
      }
      leds[0] = CRGB::Green;
      leds[NUM_LEDS - 1] = CRGB::Red;
    } else if (mode == "index") {
      leds[constrain(index, 0, NUM_LEDS - 1)] = CRGB::White;
    } else if (mode == "rows") {
      for (int i = 0; i < NUM_LEDS; i++) leds[i] = CHSV(LED_POS[i].row * 37, 255, 200);
    } else {
      for (int i = 0; i < NUM_LEDS; i++) leds[i] = CHSV(LED_POS[i].col * 37, 255, 200);
    }
  }

  void describe(JsonArray f) override {
    JsonArray o = Field::select(f, "mode", "Test", mode);
    Field::option(o, "chase", "Run along the chain");
    Field::option(o, "index", "Light one LED by number");
    Field::option(o, "rows", "Color by row");
    Field::option(o, "cols", "Color by column");
    Field::range(f, "index", "LED number", index, 0, NUM_LEDS - 1);
    Field::range(f, "speed", "Chase speed", speed, 1, 60, 1, " LEDs/s");
  }
  void apply(JsonObjectConst v) override {
    readString(v, "mode", mode);
    readInt(v, "index", index);
    readInt(v, "speed", speed);
  }
  bool hidden() const override { return true; }   // run from the Settings page
  String status() override { return String(NUM_LEDS) + " LEDs in the chain (0 - " + (NUM_LEDS - 1) + ")"; }
};
