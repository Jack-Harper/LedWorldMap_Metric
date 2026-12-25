// ============================================================================
//  The Module interface + small helpers every display module uses.
//
//  To make a new display:
//    1. copy src/modules/solid.h (the simplest one) to src/modules/yourthing.h
//    2. give it a unique id() and a name()
//    3. fill in render(); add settings in describe()/apply() if you want
//    4. #include it in LedWorldMap.ino and add one manager.add(...) line
//  It then shows up in the web page automatically, with its settings.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <FastLED.h>
#include <time.h>
#include "../data/led_map.h"

static constexpr float D2R = 0.017453292f;
static constexpr float R2D = 57.29578f;

// ---------------------------------------------------------------- numbers and time
inline float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

// Like clamp01, but eases in and out instead of changing direction sharply.
inline float smooth01(float x) {
  x = clamp01(x);
  return x * x * (3 - 2 * x);
}

// False until the clock has been set over the internet (before that it's 1970).
inline bool clockIsSet() { return time(nullptr) > 1700000000; }

// ---------------------------------------------------------------- colors
inline CRGB hexToColor(const char* s) {
  if (!s) return CRGB::Black;
  if (*s == '#') s++;
  return CRGB((uint32_t)strtoul(s, nullptr, 16));
}
inline String colorToHex(const CRGB& c) {
  char b[8];
  snprintf(b, sizeof(b), "#%02x%02x%02x", c.r, c.g, c.b);
  return String(b);
}

// ---------------------------------------------------------------- geography
// Great-circle distance in degrees between two lat/lon points.
inline float geoDistanceDeg(float lat1, float lon1, float lat2, float lon2) {
  float p1 = lat1 * D2R, p2 = lat2 * D2R;
  float dp = p2 - p1, dl = (lon2 - lon1) * D2R;
  float a = sinf(dp / 2) * sinf(dp / 2) + cosf(p1) * cosf(p2) * sinf(dl / 2) * sinf(dl / 2);
  return 2 * atan2f(sqrtf(a), sqrtf(1 - a)) * R2D;
}

// Index of the LED closest to a lat/lon (optionally returns the distance).
// Only LEDs that shine through a hole in the board count (LED_VISIBLE).
inline int nearestLed(float lat, float lon, float* distOut = nullptr) {
  int best = 0;
  float bestD = 1e9f;
  for (int i = 0; i < NUM_LEDS; i++) {
    if (!LED_VISIBLE[i]) continue;
    float d = geoDistanceDeg(lat, lon, LED_POS[i].lat, LED_POS[i].lon);
    if (d < bestD) { bestD = d; best = i; }
  }
  if (distOut) *distOut = bestD;
  return best;
}

// Shown while a display waits for its first data: a cool grey-blue shimmer
// drifting along the strip, bright enough to see with gamma correction on.
inline void loadingShimmer(CRGB* leds, uint32_t ms) {
  for (int i = 0; i < NUM_LEDS; i++)
    leds[i] = blend(CRGB(25, 30, 50), CRGB(120, 130, 180), sin8(ms / 8 + i * 9));
}

// ---------------------------------------------------------------- settings
// Modules describe their settings as a list of fields; the web page builds
// the controls from it. Each field carries its current value.
namespace Field {
inline JsonObject base(JsonArray f, const char* key, const char* label, const char* type) {
  JsonObject o = f.add<JsonObject>();
  o["key"] = key; o["label"] = label; o["type"] = type;
  return o;
}
inline void color(JsonArray f, const char* key, const char* label, const CRGB& v) {
  base(f, key, label, "color")["value"] = colorToHex(v);
}
inline void range(JsonArray f, const char* key, const char* label, float v,
                  float mn, float mx, float step = 1, const char* unit = "") {
  JsonObject o = base(f, key, label, "range");
  o["value"] = v; o["min"] = mn; o["max"] = mx; o["step"] = step; o["unit"] = unit;
}
inline void toggle(JsonArray f, const char* key, const char* label, bool v) {
  base(f, key, label, "bool")["value"] = v;
}
// returns the options array; add choices with Field::option()
inline JsonArray select(JsonArray f, const char* key, const char* label, const String& v) {
  JsonObject o = base(f, key, label, "select");
  o["value"] = v;
  return o["options"].to<JsonArray>();
}
inline void option(JsonArray opts, const char* value, const char* label) {
  JsonArray a = opts.add<JsonArray>();
  a.add(value); a.add(label);
}
inline void note(JsonArray f, const char* text) {
  base(f, "", text, "note");
}
// A value that is saved with the settings but not shown on the page (for
// example the thresholds of a scale that isn't selected right now).
inline void hidden(JsonArray f, const char* key, float v) { base(f, key, "", "hidden")["value"] = v; }
inline void hidden(JsonArray f, const char* key, const String& v) { base(f, key, "", "hidden")["value"] = v; }
}  // namespace Field

// Read a value if it is present in an update (updates may be partial).
inline void readColor(JsonObjectConst v, const char* k, CRGB& out) {
  if (v[k].is<const char*>()) out = hexToColor(v[k].as<const char*>());
}
inline void readFloat(JsonObjectConst v, const char* k, float& out) {
  if (v[k].is<float>()) out = v[k].as<float>();
}
inline void readInt(JsonObjectConst v, const char* k, int& out) {
  if (v[k].is<float>()) out = v[k].as<int>();
}
inline void readBool(JsonObjectConst v, const char* k, bool& out) {
  if (v[k].is<bool>()) out = v[k].as<bool>();
}
inline void readString(JsonObjectConst v, const char* k, String& out) {
  if (v[k].is<const char*>()) out = v[k].as<const char*>();
}

// ---------------------------------------------------------------- the interface
class Module {
 public:
  virtual ~Module() {}
  virtual const char* id() const = 0;           // short, unique, no spaces
  virtual const char* name() const = 0;         // shown on the page
  virtual const char* description() const { return ""; }

  virtual void begin() {}                       // once at boot
  virtual void activate() {}                    // just became the active display
  virtual void deactivate() {}

  // Draw one frame into leds[NUM_LEDS]. Called ~50x per second on the main
  // loop. Must be quick - never do network calls here.
  virtual void render(CRGB* leds, uint32_t ms) = 0;

  // Called about every 250 ms on a separate task (other CPU core) while this
  // module is active and Wi-Fi is up. Do slow things here (HTTP requests);
  // hand results to render() through member variables.
  virtual void background() {}

  // Settings: describe() lists them with current values, apply() receives
  // changed values (from the web page, or from flash at boot).
  virtual void describe(JsonArray fields) {}
  virtual void apply(JsonObjectConst values) {}

  virtual String status() { return ""; }        // one line shown on the page

  // Hidden modules get no button on the main page (the Wiring test is run
  // from the Settings page instead).
  virtual bool hidden() const { return false; }

  // True while the display is downloading data or has none yet; the page
  // shows a small loading indicator. Modules that fetch data override it.
  virtual bool loading() const { return false; }

 protected:
  // Set while background() is downloading: put a FetchGuard right after the
  // "not due yet" check, and it is cleared again on every way out.
  volatile bool busy = false;
  struct FetchGuard {
    volatile bool& b;
    explicit FetchGuard(volatile bool& x) : b(x) { b = true; }
    ~FetchGuard() { b = false; }
  };
};
