// Where people live: each LED glows with the number of people living closest
// to it. Built-in data from make_population_data.py (Natural Earth, public domain).
#pragma once
#include "../core/data_map.h"
#include "../data/population_data.h"

class PopulationModule : public DataMapModule {
 public:
  // log scale from 10,000 people, so a handful of villagers don't set the bottom
  PopulationModule() : DataMapModule(LED_POPULATION, 10000, CRGB(255, 60, 0), CRGB(255, 215, 80)) {}
  const char* id() const override { return "population"; }
  const char* name() const override { return "Population"; }
  const char* description() const override {
    return "Where the world's people live.";
  }

 protected:
  String about() const override {
    char b[200];
    snprintf(b, sizeof(b), "About %.1f billion people (%d). Data: Natural Earth.",
             POPULATION_WORLD / 1e9, POPULATION_YEAR);
    return b;
  }
};
