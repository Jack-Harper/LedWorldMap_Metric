// Keeps the list of display modules, which one is active, global brightness /
// power, cross-fades when switching, and the saved settings ("presets").
//
// Settings changes from the page apply straight away but are NOT saved. You
// save a display's current settings under a name; saved settings are listed on
// the page and can be applied, updated (save again with the same name) or
// deleted. Picking a display with its button resets it to its defaults
// (web_server.h); the display showing a saved setting gets it back after a
// restart. Unsaved changes are also dropped whenever the control page is
// (re)loaded (discardUnsaved). Reset puts a display back to its defaults.
//
// Files in flash: /global.json (brightness, power, gamma, active display,
// last-used preset per display) and /presets.json (all saved settings).
#pragma once
#include "../../config.h"
#include "module.h"
#include "storage.h"

class ModuleManager {
 public:
  static const int MAX_MODULES = 24;
  static const int MAX_PRESETS = 40;
  static const uint16_t FADE_MS = 700;

  uint8_t brightness = DEFAULT_BRIGHTNESS;
  bool power = true;
  bool gammaOn = true;               // gamma correction on the LED output (Settings page)

  void add(Module* m) {
    if (count < MAX_MODULES) mods[count++] = m;
  }
  int size() const { return count; }
  Module* at(int i) { return mods[i]; }
  Module* active() { return current; }

  Module* find(const char* id) {
    if (!id) return nullptr;
    for (int i = 0; i < count; i++)
      if (strcmp(mods[i]->id(), id) == 0) return mods[i];
    return nullptr;
  }

  void begin() {
    for (int i = 0; i < count; i++) {
      mods[i]->begin();
      loaded[i] = -1;
      dirty[i] = false;
      JsonDocument d;
      capture(mods[i], d);
      serializeJson(d, defaults[i]);          // for Reset
    }

    String act = mods[0]->id();
    JsonDocument g;
    if (Storage::load("/global.json", g)) {
      brightness = g["brightness"] | brightness;
      power = g["power"] | power;
      gammaOn = g["gamma"] | gammaOn;
      act = g["active"] | act.c_str();
      if (g["loaded"].is<JsonObjectConst>())
        for (JsonPairConst kv : g["loaded"].as<JsonObjectConst>()) {
          int i = indexOf(find(kv.key().c_str()));
          if (i >= 0) loaded[i] = kv.value() | -1;
        }
    }
    // bring back each display's last-used saved settings
    JsonDocument p;
    loadPresets(p);
    for (int i = 0; i < count; i++) {
      if (loaded[i] < 0) continue;
      JsonObject pr = findPreset(p, loaded[i]);
      if (pr.isNull() || strcmp(pr["module"] | "", mods[i]->id()) != 0) {
        loaded[i] = -1;
        continue;
      }
      mods[i]->apply(pr["values"].as<JsonObjectConst>());
      loadedName[i] = pr["name"] | "";
    }
    Module* m = find(act.c_str());
    current = m ? m : mods[0];
    current->activate();
  }

  void setActive(Module* m, const CRGB* shownNow) {
    if (!m || m == current) return;
    memcpy(from, shownNow, sizeof(from));
    fadeStart = millis();
    fading = true;
    current->deactivate();
    m->activate();
    current = m;
    saveGlobal();
  }

  void saveGlobal() {
    JsonDocument g;
    g["brightness"] = brightness;
    g["power"] = power;
    g["gamma"] = gammaOn;
    g["active"] = current->id();
    JsonObject l = g["loaded"].to<JsonObject>();
    for (int i = 0; i < count; i++)
      if (loaded[i] >= 0) l[mods[i]->id()] = loaded[i];
    Storage::save("/global.json", g);
  }

  void render(CRGB* leds, uint32_t ms) {
    current->render(target, ms);
    if (fading) {
      uint32_t e = ms - fadeStart;
      if (e < FADE_MS) {
        uint8_t a = e * 255 / FADE_MS;
        for (int i = 0; i < NUM_LEDS; i++) leds[i] = blend(from[i], target[i], a);
        return;
      }
      fading = false;
    }
    memcpy(leds, target, sizeof(target));
  }

  void background() {
    Module* m = current;
    if (m) m->background();
  }

  // A display's settings for the page, plus which saved settings it last used
  // ("preset") and whether it has been changed since ("dirty").
  void describe(Module* m, JsonObject out) {
    out["id"] = m->id();
    out["name"] = m->name();
    out["description"] = m->description();
    out["status"] = m->status();
    m->describe(out["fields"].to<JsonArray>());
    int i = indexOf(m);
    if (i < 0) return;
    out["dirty"] = dirty[i];
    if (loaded[i] >= 0) {
      out["preset"]["id"] = loaded[i];
      out["preset"]["name"] = loadedName[i];
    }
  }

  // A change from the page: apply it now, don't save it.
  void edit(Module* m, JsonObjectConst values) {
    m->apply(values);
    int i = indexOf(m);
    if (i >= 0) dirty[i] = true;
  }

  // Drop all unsaved changes: each changed display goes back to the saved
  // settings it last used, or to its defaults. Called when the page loads.
  void discardUnsaved() {
    JsonDocument p;
    bool haveP = false;
    for (int i = 0; i < count; i++) {
      if (!dirty[i]) continue;
      dirty[i] = false;
      if (loaded[i] >= 0) {
        if (!haveP) {
          loadPresets(p);
          haveP = true;
        }
        JsonObject pr = findPreset(p, loaded[i]);
        if (!pr.isNull()) {
          applyDefaults(i);                               // start clean, then the saved values
          mods[i]->apply(pr["values"].as<JsonObjectConst>());
          continue;
        }
        forgetPreset(i);
      }
      applyDefaults(i);
    }
  }

  // Back to the display's default settings.
  void reset(Module* m) {
    int i = indexOf(m);
    if (i < 0) return;
    applyDefaults(i);
    forgetPreset(i);
    dirty[i] = false;
    saveGlobal();
  }

  // Save m's current settings under `name`. Saving again with the same name
  // (for the same display) updates it. Returns the preset id, or -1.
  int savePreset(Module* m, const String& name) {
    int i = indexOf(m);
    if (i < 0 || !name.length()) return -1;
    JsonDocument p;
    loadPresets(p);
    JsonArray list = p["list"];
    JsonObject pr;
    for (JsonObject o : list)
      if (name == (o["name"] | "") && strcmp(o["module"] | "", m->id()) == 0) pr = o;
    if (pr.isNull()) {
      if ((int)list.size() >= MAX_PRESETS) return -1;
      int id = p["next"] | 1;
      p["next"] = id + 1;
      pr = list.add<JsonObject>();
      pr["id"] = id;
      pr["name"] = name;
      pr["module"] = m->id();
    }
    JsonDocument vals;
    capture(m, vals);
    pr["values"] = vals;
    if (!Storage::save(presetsPath(), p)) return -1;
    loaded[i] = pr["id"];
    loadedName[i] = name;
    dirty[i] = false;
    saveGlobal();
    return loaded[i];
  }

  // Switch to a saved display + settings.
  bool applyPreset(int id, const CRGB* shownNow) {
    JsonDocument p;
    loadPresets(p);
    JsonObject pr = findPreset(p, id);
    if (pr.isNull()) return false;
    Module* m = find(pr["module"]);
    int i = indexOf(m);
    if (i < 0) return false;
    applyDefaults(i);                  // settings missing from older saves get defaults
    m->apply(pr["values"].as<JsonObjectConst>());
    loaded[i] = id;
    loadedName[i] = pr["name"] | "";
    dirty[i] = false;
    if (m != current) setActive(m, shownNow);   // also saves global.json
    else saveGlobal();
    return true;
  }

  bool deletePreset(int id) {
    JsonDocument p;
    loadPresets(p);
    JsonArray list = p["list"];
    for (size_t k = 0; k < list.size(); k++) {
      if ((list[k]["id"] | -1) != id) continue;
      list.remove(k);
      if (!Storage::save(presetsPath(), p)) return false;
      for (int i = 0; i < count; i++)
        if (loaded[i] == id) forgetPreset(i);     // keeps its current settings
      saveGlobal();
      return true;
    }
    return false;
  }

  // id, name, display id and display name of every saved preset.
  void listPresets(JsonArray out) {
    JsonDocument p;
    loadPresets(p);
    for (JsonObject o : p["list"].as<JsonArray>()) {
      Module* m = find(o["module"]);
      if (!m) continue;
      JsonObject e = out.add<JsonObject>();
      e["id"] = o["id"];
      e["name"] = o["name"];
      e["module"] = m->id();
      e["moduleName"] = m->name();
    }
  }

 private:
  static const char* presetsPath() { return "/presets.json"; }

  Module* mods[MAX_MODULES];
  int count = 0;
  Module* volatile current = nullptr;
  CRGB target[NUM_LEDS];
  CRGB from[NUM_LEDS];
  uint32_t fadeStart = 0;
  bool fading = false;

  String defaults[MAX_MODULES];   // each display's default settings (JSON)
  int loaded[MAX_MODULES];        // preset id last applied/saved, -1 = none
  String loadedName[MAX_MODULES];
  bool dirty[MAX_MODULES];        // changed since then (not saved)

  void forgetPreset(int i) {
    loaded[i] = -1;
    loadedName[i] = "";
  }

  void applyDefaults(int i) {
    JsonDocument d;
    deserializeJson(d, defaults[i]);
    mods[i]->apply(d.as<JsonObjectConst>());
  }

  int indexOf(const Module* m) const {
    for (int i = 0; i < count; i++)
      if (mods[i] == m) return i;
    return -1;
  }

  // The display's current settings as {key: value}, from its describe().
  static void capture(Module* m, JsonDocument& out) {
    JsonDocument tmp;
    JsonArray f = tmp.to<JsonArray>();
    m->describe(f);
    out.to<JsonObject>();
    for (JsonObject fo : f) {
      const char* k = fo["key"];
      if (k && *k) out[k] = fo["value"];
    }
  }

  static void loadPresets(JsonDocument& p) {
    if (Storage::load(presetsPath(), p) && p["list"].is<JsonArray>()) return;
    p.clear();
    p["next"] = 1;
    p["list"].to<JsonArray>();
  }
  static JsonObject findPreset(JsonDocument& p, int id) {
    for (JsonObject o : p["list"].as<JsonArray>())
      if ((o["id"] | -1) == id) return o;
    return JsonObject();
  }
};
