// Draw your own picture: paint the holes on the control page's preview and
// save it under a name like any other setting.
//
// The board has more holes than LEDs, so a brush stroke paints the LED(s)
// behind the spot you touch - and that LED lights the holes around it.
// The picture is stored as one compact string so many drawings fit in the
// saved settings:  "ff0000,00ff00,...|..0011.1..."
//   before the '|': up to 62 colors (hex)
//   after it: one character per LED, in wiring order - '.' = not painted,
//             0-9 a-z A-Z = index into the colors.
#pragma once
#include "../core/module.h"

class DrawModule : public Module {
  static const int MAX_COLORS = 62;
  CRGB pic[NUM_LEDS];
  bool painted[NUM_LEDS] = {false};
  String data;                       // the stored string, sent back to the page as is
  CRGB bgColor = CRGB(10, 30, 45);    // unpainted LEDs: just enough to see the map

  static int indexOf(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'z') return 10 + ch - 'a';
    if (ch >= 'A' && ch <= 'Z') return 36 + ch - 'A';
    return -1;
  }

  void parse(const String& s) {
    for (int i = 0; i < NUM_LEDS; i++) painted[i] = false;
    data = "";
    int bar = s.indexOf('|');
    if (bar < 0) return;
    CRGB cols[MAX_COLORS];
    int n = 0, start = 0;
    while (start < bar && n < MAX_COLORS) {
      int comma = s.indexOf(',', start);
      if (comma < 0 || comma > bar) comma = bar;
      String h = s.substring(start, comma);
      if (h.length()) cols[n++] = hexToColor(h.c_str());
      start = comma + 1;
    }
    for (int i = 0; i < NUM_LEDS && bar + 1 + i < (int)s.length(); i++) {
      int k = indexOf(s[bar + 1 + i]);
      if (k >= 0 && k < n) { pic[i] = cols[k]; painted[i] = true; }
    }
    data = s;
  }

 public:
  const char* id() const override { return "draw"; }
  const char* name() const override { return "Draw"; }
  const char* description() const override {
    return "Paint on the preview above, then save it with a name.";
  }

  void render(CRGB* leds, uint32_t ms) override {
    for (int i = 0; i < NUM_LEDS; i++) {
      leds[i] = painted[i] ? pic[i] : bgColor;
    }
  }

  void describe(JsonArray f) override {
    Field::base(f, "paint", "Picture", "paint")["value"] = data;
    Field::color(f, "bg", "Unpainted LEDs", bgColor);
  }

  void apply(JsonObjectConst v) override {
    if (v["paint"].is<const char*>()) parse(v["paint"].as<const char*>());
    readColor(v, "bg", bgColor);
  }

  String status() override {
    int n = 0;
    for (int i = 0; i < NUM_LEDS; i++) n += painted[i];
    return n ? String(n) + " LEDs painted" : String("Nothing painted yet");
  }
};
