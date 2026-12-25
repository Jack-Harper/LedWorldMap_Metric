// ============================================================================
//  LED World Map - ESP32 firmware
//
//  Board:  ESP32 Dev Module (ELEGOO ESP-WROOM-32)
//  Build:  PlatformIO (see platformio.ini for the partition scheme and libraries)
//
//  File map
//    config.h                  pins, power limit, hostname, time zone  <- edit me
//    secrets.h                 OTA and Wi-Fi passwords (copy secrets.example.h)
//    src/core/                 the engine
//      module.h                  the Module interface every display implements
//      module_manager.h          switching, cross-fades, saved settings
//      led_output.h              sends leds[] to the strip, brightness, power cap, gamma
//      wifi_setup.h              Wi-Fi connection + first-time setup hotspot
//      ota.h                     firmware updates over Wi-Fi
//      storage.h                 settings files in flash (LittleFS)
//      net_fetch.h, geo_samples.h, data_map.h   helpers shared by displays
//    src/modules/              the displays - one file each
//    src/web/                  the control page (ui/) and its API (web_server.h)
//    src/data/                 generated data - don't edit by hand:
//      led_map.h                 LED positions (export_led_map.py)
//      population_data.h         Population (make_population_data.py)
//      viewers_data.h            YouTube Viewers (make_viewers_data.py, personal, git-ignored)
// ============================================================================
#include <Arduino.h>
#include <FastLED.h>
#include <ArduinoJson.h>

#include "config.h"
#include "src/data/led_map.h"
#include "src/core/led_output.h"     // sends leds[] to the strip (NeoPixelBus)
#include "src/core/module.h"
#include "src/core/storage.h"
#include "src/core/module_manager.h"

// ---- display modules: include + add below to register a new one ----------
#include "src/modules/day_night.h"
#include "src/modules/weather.h"
#include "src/modules/air_quality.h"
#include "src/modules/earthquakes.h"
#include "src/modules/population.h"
#if __has_include("src/data/viewers_data.h")   // personal data, made by make_viewers_data.py
#include "src/modules/youtube_viewers.h"
#define HAS_VIEWERS 1
#endif
#include "src/modules/draw.h"
#include "src/modules/animations.h"
#include "src/modules/solid.h"
#include "src/modules/wiring_test.h"

CRGB leds[NUM_LEDS];
ModuleManager manager;
volatile bool otaActive = false;
float measuredFps = 0;                // shown on the Settings page

DayNightModule dayNight;
WeatherModule temperatureMod(true);
WeatherModule weatherMod(false);
AirQualityModule airQuality;
EarthquakesModule earthquakes;
PopulationModule population;
#ifdef HAS_VIEWERS
ViewersModule viewers;
#endif
DrawModule drawing;
AnimationsModule animations;
SolidModule solid;
WiringTestModule wiringTest;

#include "src/web/web_server.h"   // needs the globals above
#include "src/core/ota.h"

static bool online = false;

// Runs on the other CPU core: lets modules fetch data without freezing the LEDs.
void backgroundTask(void*) {
  for (;;) {
    if (!otaActive && WiFi.status() == WL_CONNECTED) manager.background();
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\nLED World Map v%s - %d LEDs\n", FIRMWARE_VERSION, NUM_LEDS);

  LedOut::begin();
  LedOut::setBrightness(DEFAULT_BRIGHTNESS);

  if (!Storage::begin()) Serial.println("Settings storage failed - check the partition scheme");

  // Order here = order of the buttons on the page. The first one is the default.
  manager.add(&dayNight);
  manager.add(&temperatureMod);
  manager.add(&weatherMod);
  manager.add(&airQuality);
  manager.add(&earthquakes);
  manager.add(&population);
#ifdef HAS_VIEWERS
  manager.add(&viewers);
#endif
  manager.add(&drawing);
  manager.add(&animations);
  manager.add(&solid);
  manager.add(&wiringTest);
  manager.begin();
  LedOut::setBrightness(manager.brightness);

  online = WifiSetup::begin();
  if (!online) return;              // setup hotspot is running instead

  configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com");
  Ota::begin();
  Web::begin();
  xTaskCreatePinnedToCore(backgroundTask, "bg", 16384, nullptr, 1, nullptr, 0);
}

// Works out the frame rate for the Settings page, every 2 seconds.
void countFrame(uint32_t now) {
  static uint32_t start = 0, frames = 0;
  frames++;
  if (now - start < 2000) return;
  measuredFps = frames * 1000.0f / (now - start);
  start = now;
  frames = 0;
}

void loop() {
  if (!online) {
    WifiSetup::loop();
    return;
  }
  Ota::loop();
  Web::loop();
  if (otaActive) return;

  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 1000 / MAX_FPS) {
    delay(1);
    return;
  }
  lastFrame = now;
  manager.render(leds, now);
  LedOut::setBrightness(manager.power ? manager.brightness : 0);
  LedOut::gammaOn() = manager.gammaOn;
  LedOut::show(leds);

  countFrame(now);
}
