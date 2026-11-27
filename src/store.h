// Persistent state in NVS, survives reboots and power loss.
#pragma once
#include <stdint.h>

#include "engine.h"

struct State {
  uint32_t version;
  char group[8];
  SentDay days[kMaxDays];  // last schedule sent per date
  char attHash[17];        // prefix of meta.attentionHash last forwarded
  uint8_t staleWarned;
  int64_t lastReminded;  // UTC start of the last outage we reminded about
  int64_t tgOffset;      // next Telegram update_id to fetch
};

void loadState(State& s);
void saveState(const State& s);  // writes only if changed
