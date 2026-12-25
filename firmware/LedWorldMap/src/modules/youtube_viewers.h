// Where your YouTube viewers are: each country's views from YouTube Studio
// exports in tools/youtube_data/ (yt_viewers.csv, and cities.csv for your top cities),
// spread like its people with your cities lit up on top. The numbers
// come from make_viewers_data.py; viewers_data.h is personal and git-ignored,
// and without it this display is left out (see LedWorldMap.ino).
#pragma once
#include "../core/data_map.h"
#include "../data/viewers_data.h"

class ViewersModule : public DataMapModule {
 public:
  // log scale from 500 views, so the biggest audiences stand out
  ViewersModule() : DataMapModule(LED_VIEWERS, 500, CRGB(150, 0, 0), CRGB(255, 80, 60)) {}
  const char* id() const override { return "viewers"; }
  const char* name() const override { return "YouTube Viewers"; }
  const char* description() const override {
    return "Where your YouTube views come from.";
  }

 protected:
  String about() const override {
    return withCommas(VIEWERS_TOTAL) + " views from " + VIEWERS_COUNTRIES + " countries. Top: " + VIEWERS_TOP + ".";
  }
};
