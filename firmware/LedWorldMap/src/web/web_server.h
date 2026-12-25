// The local control website + its small JSON API, and firmware upload.
//
//   GET  /                      control page (made from the files in ui/)
//   GET  /api/state             modules, active one, brightness, Wi-Fi, time...
//   POST /api/state             {"active":"weather","brightness":120,"power":true,"gamma":true}
//   GET  /api/module?id=x       settings + status of one module
//   POST /api/module?id=x       change settings now, not saved (only send what changed)
//   POST /api/module/reset?id=x back to the display's defaults
//   POST /api/discard           drop all unsaved changes (the page calls this when it loads)
//   GET  /api/presets           saved settings: [{id, name, module, moduleName}]
//   POST /api/presets           {"module":"weather","name":"Cold blues"} save current settings
//   POST /api/presets/apply     {"id":3}  switch to saved settings
//   POST /api/presets/delete    {"id":3}
//   GET  /api/layout            LED and hole positions (for the live preview)
//   GET  /api/frame             current LED colors as one hex string
//   GET  /api/device            chip, memory, Wi-Fi, uptime... (Settings page)
//   POST /update                upload a compiled .bin (password protected)
//   POST /api/restart, /api/wifi/forget (password protected)
#pragma once
#include <WebServer.h>
#include <Update.h>
#include <time.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <LittleFS.h>
#include "../../config.h"
#include "../core/module_manager.h"
#include "../core/wifi_setup.h"
#include "web_ui.h"                  // made from ui/ when you build (build_web_ui.py)

extern ModuleManager manager;
extern CRGB leds[NUM_LEDS];
extern volatile bool otaActive;
extern float measuredFps;

WebServer server(80);

namespace Web {

inline void sendJson(JsonDocument& d, int code = 200) {
  String s;
  serializeJson(d, s);
  server.send(code, "application/json", s);
}
inline void sendError(int code, const char* msg) {
  JsonDocument d;
  d["error"] = msg;
  sendJson(d, code);
}
inline bool readBody(JsonDocument& d) {
  return server.hasArg("plain") && !deserializeJson(d, server.arg("plain"));
}
inline bool checkPassword() {
  if (server.authenticate("admin", OTA_PASSWORD)) return true;
  sendError(401, "wrong password");
  return false;
}

// The time in your time zone, e.g. localTime("%H:%M")
inline String localTime(const char* format) {
  time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  char text[32];
  strftime(text, sizeof(text), format, &local);
  return text;
}

inline void handleGetState() {
  JsonDocument d;
  d["version"] = FIRMWARE_VERSION;
  d["hostname"] = HOSTNAME;
  d["ip"] = WiFi.localIP().toString();
  d["ssid"] = WiFi.SSID();
  d["rssi"] = WiFi.RSSI();
  d["uptime"] = millis() / 1000;
  d["heap"] = ESP.getFreeHeap();
  d["leds"] = NUM_LEDS;
  if (clockIsSet()) d["time"] = localTime("%a %H:%M");
  d["power"] = manager.power;
  d["brightness"] = manager.brightness;
  d["gamma"] = manager.gammaOn;
  d["active"] = manager.active()->id();
  d["status"] = manager.active()->status();
  d["loading"] = manager.active()->loading();
  JsonArray mods = d["modules"].to<JsonArray>();
  for (int i = 0; i < manager.size(); i++) {
    JsonObject o = mods.add<JsonObject>();
    o["id"] = manager.at(i)->id();
    o["name"] = manager.at(i)->name();
    if (manager.at(i)->hidden()) o["hidden"] = true;
  }
  sendJson(d);
}

inline void handlePostState() {
  JsonDocument b;
  if (!readBody(b)) return sendError(400, "bad JSON");
  bool save = false;
  if (b["brightness"].is<int>()) {
    manager.brightness = constrain(b["brightness"].as<int>(), 0, 255);
    save = true;
  }
  if (b["power"].is<bool>()) {
    manager.power = b["power"];
    save = true;
  }
  if (b["gamma"].is<bool>()) {
    manager.gammaOn = b["gamma"];
    save = true;
  }
  if (b["active"].is<const char*>()) {
    Module* m = manager.find(b["active"]);
    if (!m) return sendError(404, "no such module");
    // Picking a display with its button always starts from its defaults;
    // saved settings come back only from the Saved list (presets/apply).
    if (m != manager.active()) manager.reset(m);
    manager.setActive(m, leds);     // saves too
  }
  if (save) manager.saveGlobal();
  handleGetState();
}

inline Module* moduleFromArg() {
  Module* m = manager.find(server.arg("id").c_str());
  if (!m) sendError(404, "no such module");
  return m;
}

inline void handleGetModule() {
  Module* m = moduleFromArg();
  if (!m) return;
  JsonDocument d;
  manager.describe(m, d.to<JsonObject>());
  sendJson(d);
}

inline void handlePostModule() {
  Module* m = moduleFromArg();
  if (!m) return;
  JsonDocument b;
  if (!readBody(b) || !b.is<JsonObject>()) return sendError(400, "bad JSON");
  manager.edit(m, b.as<JsonObjectConst>());
  JsonDocument d;
  manager.describe(m, d.to<JsonObject>());
  sendJson(d);
}

inline void handleResetModule() {
  Module* m = moduleFromArg();
  if (!m) return;
  manager.reset(m);
  JsonDocument d;
  manager.describe(m, d.to<JsonObject>());
  sendJson(d);
}

inline void sendPresets() {
  JsonDocument d;
  manager.listPresets(d.to<JsonArray>());
  sendJson(d);
}

inline void handleSavePreset() {
  JsonDocument b;
  if (!readBody(b)) return sendError(400, "bad JSON");
  Module* m = manager.find(b["module"] | "");
  if (!m) return sendError(404, "no such display");
  String name = b["name"] | "";
  name.trim();
  if (!name.length()) return sendError(400, "give it a name");
  if (name.length() > 40) name = name.substring(0, 40);
  if (manager.savePreset(m, name) < 0)
    return sendError(507, "couldn't save - storage full or too many saved settings (max 40)");
  sendPresets();
}

inline void handleApplyPreset() {
  JsonDocument b;
  if (!readBody(b)) return sendError(400, "bad JSON");
  if (!manager.applyPreset(b["id"] | -1, leds)) return sendError(404, "no such saved settings");
  sendPresets();
}

inline void handleDeletePreset() {
  JsonDocument b;
  if (!readBody(b)) return sendError(400, "bad JSON");
  if (!manager.deletePreset(b["id"] | -1)) return sendError(404, "no such saved settings");
  sendPresets();
}

// Written as text, because building it with ArduinoJson would take much more memory.
inline void handleLayout() {
  String s;
#if HAS_BOARD
  s.reserve(NUM_LEDS * 8 + NUM_HOLES * 10 + 180);
#else
  s.reserve(NUM_LEDS * 8 + 60);
#endif
  s = "{\"w\":" + String(GRID_W) + ",\"h\":" + String(GRID_H) + ",\"pos\":[";
  for (int i = 0; i < NUM_LEDS; i++) {
    if (i) s += ',';
    s += LED_POS[i].col;
    s += ',';
    s += LED_POS[i].row;
  }
  s += "],\"visible\":\"";              // one 1 or 0 per LED: does it shine through a hole?
  for (int i = 0; i < NUM_LEDS; i++) s += LED_VISIBLE[i] ? '1' : '0';
  s += "\"";
#if HAS_BOARD
  // the front panel: hole grid size, holes (col,row,size,...) and where the LEDs sit
  s += ",\"board\":{\"w\":" + String(BOARD_W) + ",\"h\":" + String(BOARD_H) +
       ",\"x0\":" + String(LED_BOARD_X0, 3) + ",\"dx\":" + String(LED_BOARD_DX, 3) +
       ",\"y0\":" + String(LED_BOARD_Y0, 3) + ",\"dy\":" + String(LED_BOARD_DY, 3) + ",\"holes\":[";
  for (int k = 0; k < NUM_HOLES; k++) {
    if (k) s += ',';
    s += HOLES[k].col;
    s += ',';
    s += HOLES[k].row;
    s += ',';
    s += HOLES[k].size;
  }
  s += "]}";
#endif
  s += "}";
  server.send(200, "application/json", s);
}

inline const char* resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "Power on";
    case ESP_RST_SW:        return "Restart (software / update)";
    case ESP_RST_PANIC:     return "Crash (panic)";
    case ESP_RST_INT_WDT:   return "Watchdog (interrupt)";
    case ESP_RST_TASK_WDT:  return "Watchdog (task)";
    case ESP_RST_WDT:       return "Watchdog";
    case ESP_RST_BROWNOUT:  return "Brownout (power dipped)";
    case ESP_RST_EXT:       return "Reset button";
    case ESP_RST_DEEPSLEEP: return "Wake from deep sleep";
    default:                return "Unknown";
  }
}

inline void handleDevice() {
  static uint32_t sketchSize = 0, sketchFree = 0;
  if (!sketchSize) {                    // slow-ish to work out, and never changes
    sketchSize = ESP.getSketchSize();
    sketchFree = ESP.getFreeSketchSpace();
  }
  JsonDocument d;
  d["version"] = FIRMWARE_VERSION;
  d["uptime"] = (uint32_t)(esp_timer_get_time() / 1000000ULL);
  d["resetReason"] = resetReasonText();
  if (clockIsSet()) d["localTime"] = localTime("%Y-%m-%d %H:%M:%S");
  JsonObject chip = d["chip"].to<JsonObject>();
  chip["model"] = ESP.getChipModel();
  chip["revision"] = ESP.getChipRevision();
  chip["cores"] = ESP.getChipCores();
  chip["mhz"] = ESP.getCpuFreqMHz();
  chip["sdk"] = ESP.getSdkVersion();
  JsonObject mem = d["memory"].to<JsonObject>();
  mem["heapFree"] = ESP.getFreeHeap();
  mem["heapMin"] = ESP.getMinFreeHeap();
  mem["heapSize"] = ESP.getHeapSize();
  mem["heapMaxBlock"] = ESP.getMaxAllocHeap();
  mem["flashSize"] = ESP.getFlashChipSize();
  mem["sketchSize"] = sketchSize;
  mem["sketchFree"] = sketchFree;
  mem["fsTotal"] = LittleFS.totalBytes();
  mem["fsUsed"] = LittleFS.usedBytes();
  JsonObject net = d["wifi"].to<JsonObject>();
  net["ssid"] = WiFi.SSID();
  net["rssi"] = WiFi.RSSI();
  net["channel"] = WiFi.channel();
  net["ip"] = WiFi.localIP().toString();
  net["gateway"] = WiFi.gatewayIP().toString();
  net["mac"] = WiFi.macAddress();
  net["hostname"] = HOSTNAME;
  JsonObject led = d["leds"].to<JsonObject>();
  led["count"] = NUM_LEDS;
  led["pin"] = LED_PIN;
  led["grid"] = String(GRID_W) + " x " + GRID_H;
  led["fps"] = serialized(String(measuredFps, 1));
  led["maxFps"] = MAX_FPS;
  led["milliamps"] = LedOut::lastMilliamps();
  led["limitMilliamps"] = PSU_MILLIAMPS;
  led["capped"] = LedOut::powerCapped();
  sendJson(d);
}

// Every LED's color as 6 hex digits (rrggbb), one after the other.
inline void handleFrame() {
  static char text[NUM_LEDS * 6 + 1];
  for (int i = 0; i < NUM_LEDS; i++) sprintf(text + i * 6, "%02x%02x%02x", leds[i].r, leds[i].g, leds[i].b);
  server.send(200, "text/plain", text);
}

// ---- firmware upload (the .bin made by pio run)
static bool updateAuthorized = false;

inline void handleUpdateDone() {
  if (!updateAuthorized) return sendError(401, "wrong password");
  bool ok = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(ok ? 200 : 500, "text/plain", ok ? "OK - restarting" : Update.errorString());
  delay(800);
  if (ok) ESP.restart();
  otaActive = false;
}

inline void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateAuthorized = server.authenticate("admin", OTA_PASSWORD);
    if (!updateAuthorized) return;
    otaActive = true;
    Serial.printf("Web update: %s\n", up.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
  } else if (!updateAuthorized) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Serial.printf("Update OK: %u bytes\n", up.totalSize);
    else Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaActive = false;
  }
}

inline void begin() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", WEB_UI); });
  server.on("/api/state", HTTP_GET, handleGetState);
  server.on("/api/state", HTTP_POST, handlePostState);
  server.on("/api/module", HTTP_GET, handleGetModule);
  server.on("/api/module", HTTP_POST, handlePostModule);
  server.on("/api/module/reset", HTTP_POST, handleResetModule);
  server.on("/api/discard", HTTP_POST, []() {
    manager.discardUnsaved();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/presets", HTTP_GET, sendPresets);
  server.on("/api/presets", HTTP_POST, handleSavePreset);
  server.on("/api/presets/apply", HTTP_POST, handleApplyPreset);
  server.on("/api/presets/delete", HTTP_POST, handleDeletePreset);
  server.on("/api/layout", HTTP_GET, handleLayout);
  server.on("/api/frame", HTTP_GET, handleFrame);
  server.on("/api/device", HTTP_GET, handleDevice);
  server.on("/api/restart", HTTP_POST, []() {
    if (!checkPassword()) return;
    server.send(200, "application/json", "{\"ok\":true}");
    delay(500);
    ESP.restart();
  });
  server.on("/api/wifi/forget", HTTP_POST, []() {
    if (!checkPassword()) return;
    WifiSetup::forget();
    server.send(200, "application/json", "{\"ok\":true}");
    delay(500);
    ESP.restart();
  });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound([]() { sendError(404, "not found"); });
  server.begin();
}

inline void loop() { server.handleClient(); }

}  // namespace Web
