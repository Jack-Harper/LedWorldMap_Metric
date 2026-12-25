// Settings are saved as small JSON files in the ESP32's flash (LittleFS).
// They survive power cuts and firmware updates.
#pragma once
#include <LittleFS.h>
#include <ArduinoJson.h>

namespace Storage {
inline bool begin() { return LittleFS.begin(true); }   // formats on first use

inline bool load(const String& path, JsonDocument& doc) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  return !err;
}

inline bool save(const String& path, JsonVariantConst v) {
  File f = LittleFS.open(path, "w");
  if (!f) return false;
  serializeJson(v, f);
  f.close();
  return true;
}
}  // namespace Storage
