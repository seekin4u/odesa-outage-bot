#include "parse.h"

#include <stdio.h>
#include <stdlib.h>

bool validGroup(const std::string& g) {
  return g.size() == 3 && g[0] >= '1' && g[0] <= '9' && g[1] == '.' && g[2] >= '1' && g[2] <= '9';
}

std::string gpvKey(const std::string& group) { return "GPV" + group; }

void buildFilter(JsonDocument& filter, const std::string& group) {
  filter.clear();
  filter["regionId"] = true;
  filter["lastUpdated"] = true;
  filter["lastUpdateStatus"]["ok"] = true;
  filter["lastUpdateStatus"]["status"] = true;
  filter["fact"]["update"] = true;
  filter["fact"]["data"]["*"][gpvKey(group)] = true;
  filter["attention"]["text"] = true;
  filter["meta"]["attentionHash"] = true;
}

static bool allDigits(const char* s) {
  if (!s || !*s) return false;
  for (; *s; ++s)
    if (*s < '0' || *s > '9') return false;
  return true;
}

bool parseFeed(JsonVariantConst root, const char* expectedRegion, const std::string& group, Feed& out,
               std::string& err) {
  out = Feed{};
  const char* region = root["regionId"] | "";
  if (std::string(region) != expectedRegion) { err = "regionId mismatch: " + std::string(region); return false; }
  if (!(root["lastUpdateStatus"]["ok"] | false)) { err = "lastUpdateStatus.ok != true"; return false; }
  if (std::string(root["lastUpdateStatus"]["status"] | "") != "parsed") { err = "lastUpdateStatus.status != parsed"; return false; }
  if (!sched::parseIsoUtc(root["lastUpdated"] | "", out.lastUpdated)) { err = "bad lastUpdated"; return false; }

  out.regionId = region;
  out.dtekUpdate = root["fact"]["update"] | "";
  out.attentionHash = root["meta"]["attentionHash"] | "";
  out.attentionText = root["attention"]["text"] | "";

  JsonObjectConst data = root["fact"]["data"];
  if (data.isNull() || data.size() == 0) { err = "fact.data empty"; return false; }

  const std::string key = gpvKey(group);
  for (JsonPairConst day : data) {
    const char* k = day.key().c_str();
    if (!allDigits(k)) { err = "bad day key"; return false; }
    uint32_t ts = (uint32_t)strtoul(k, nullptr, 10);
    if (sched::kyivMinuteOfDay(ts) != 0) { err = "day key is not Kyiv midnight"; return false; }

    JsonObjectConst hours = day.value()[key];
    if (hours.isNull()) { err = key + " missing for day " + k; return false; }
    std::string code(sched::kHours, '?');
    for (int h = 1; h <= sched::kHours; ++h) {
      char hk[4];
      snprintf(hk, sizeof hk, "%d", h);
      if (!sched::encodeHour(hours[hk] | (const char*)nullptr, code[h - 1])) {
        err = key + " hour " + hk + " missing/unknown for day " + k;
        return false;
      }
    }
    out.days.push_back({ts, code});
  }
  return true;
}
