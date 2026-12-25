// Sends leds[] to the strip.
//
// The display modules draw with FastLED's color tools (CRGB, blend, CHSV...),
// but the data goes out through NeoPixelBus, the driver WLED uses. Its I2S1
// method streams each whole frame from memory with DMA and exact timing, so
// Wi-Fi activity can't garble it. (FastLED's RMT output flickered whenever the
// control page was open, and its I2S output flickered all the time on this
// board.)
//
// Gamma correction (optional), brightness and the PSU_MILLIAMPS power cap are
// applied here.
#pragma once
#include <type_traits>
#include <FastLED.h>
#include <NeoPixelBus.h>
#include "../../config.h"
#include "../data/led_map.h"

namespace LedOut {

// LED_COLOR_ORDER from config.h picks the byte order on the wire.
using Feature = std::conditional<LED_COLOR_ORDER == GRB, NeoGrbFeature,
                std::conditional<LED_COLOR_ORDER == RGB, NeoRgbFeature,
                std::conditional<LED_COLOR_ORDER == BRG, NeoBrgFeature,
                                 NeoGrbFeature>::type>::type>::type;
using Strip = NeoPixelBus<Feature, NeoEsp32I2s1Ws2812xMethod>;

inline Strip& strip() {
  static Strip s(NUM_LEDS, LED_PIN);
  return s;
}

inline uint8_t& brightness() {
  static uint8_t b = DEFAULT_BRIGHTNESS;
  return b;
}
inline void setBrightness(uint8_t b) { brightness() = b; }

// Gamma correction: LEDs give out light in proportion to the value, but eyes
// see dim light in much bigger steps than bright light, so mid and low values
// look too bright (pale colors, fades that drop off at the end). With gamma
// on, each channel goes through value^2.2 first. Anything that isn't off stays
// at least 1, so faint backgrounds don't vanish.
inline bool& gammaOn() {
  static bool on = false;
  return on;
}
inline const uint8_t* gammaTable() {
  static uint8_t t[256];
  static bool ready = false;
  if (!ready) {
    for (int v = 0; v < 256; v++) {
      int o = (int)(powf(v / 255.0f, 2.2f) * 255.0f + 0.5f);
      t[v] = v == 0 ? 0 : (o < 1 ? 1 : o);
    }
    ready = true;
  }
  return t;
}

// For the Settings page: estimated LED current of the last frame, and whether
// the PSU_MILLIAMPS cap had to dim it.
inline uint32_t& lastMilliamps() {
  static uint32_t v = 0;
  return v;
}
inline bool& powerCapped() {
  static bool v = false;
  return v;
}

inline void begin() {
  strip().Begin();
  strip().ClearTo(RgbColor(0));
  strip().Show();
}

inline void show(const CRGB* in) {
  static CRGB out[NUM_LEDS];
  const CRGB* leds = in;
  if (gammaOn()) {
    const uint8_t* g = gammaTable();
    for (int i = 0; i < NUM_LEDS; i++) out[i] = CRGB(g[in[i].r], g[in[i].g], g[in[i].b]);
    leds = out;
  }
  uint8_t want = brightness();
  uint8_t b = want ? calculate_max_brightness_for_power_vmA(leds, NUM_LEDS, want, PSU_VOLTS, PSU_MILLIAMPS) : 0;
  powerCapped() = b < want;
  lastMilliamps() = calculate_unscaled_power_mW(leds, NUM_LEDS) * b / 255 / PSU_VOLTS;
  Strip& s = strip();
  for (int i = 0; i < NUM_LEDS; i++) {
    CRGB c = leds[i];
    c.nscale8_video(b);   // "video" scaling keeps very dim colors from vanishing
    s.SetPixelColor(i, RgbColor(c.r, c.g, c.b));
  }
  s.Show();               // waits for the previous frame's DMA to finish first
}

}  // namespace LedOut
