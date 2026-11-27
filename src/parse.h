// Validation of the outage-data-ua JSON feed. Uses ArduinoJson only; runs on host and device.
#pragma once
#include <ArduinoJson.h>

#include <string>
#include <vector>

#include "schedule.h"

struct Feed {
  std::string regionId;
  std::string dtekUpdate;  // fact.update, "DD.MM.YYYY HH:MM" Kyiv time
  std::string attentionHash;
  std::string attentionText;
  int64_t lastUpdated = 0;  // mirror update time, UTC
  std::vector<sched::DayCode> days;  // every day in fact.data, validated for the group
};

bool validGroup(const std::string& group);  // "3.1"
std::string gpvKey(const std::string& group);  // "GPV3.1"

// Keeps only the fields we need, so a 60+ KB document parses in a few KB of RAM.
void buildFilter(JsonDocument& filter, const std::string& group);

// Returns false (with err) unless the feed is complete and trustworthy.
bool parseFeed(JsonVariantConst root, const char* expectedRegion, const std::string& group, Feed& out,
               std::string& err);
