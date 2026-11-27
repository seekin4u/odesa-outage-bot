#include "engine.h"

#include <string.h>

uint32_t todayKey(int64_t now) { return (uint32_t)sched::kyivMidnightUtc(now); }

// Today's midnight + 26 h always falls inside tomorrow (days are 23-25 h long).
uint32_t tomorrowKey(int64_t now) { return (uint32_t)sched::kyivMidnightUtc((int64_t)todayKey(now) + 26 * 3600); }

static const SentDay* findSent(const SentDay sent[kMaxDays], uint32_t key) {
  for (int i = 0; i < kMaxDays; ++i)
    if (sent[i].key == key) return &sent[i];
  return nullptr;
}

std::vector<Change> detectChanges(const Feed& feed, const SentDay sent[kMaxDays], int64_t now) {
  std::vector<Change> out;
  const uint32_t today = todayKey(now), tomorrow = tomorrowKey(now);
  for (const auto& d : feed.days) {
    if (d.key != today && d.key != tomorrow) continue;
    const SentDay* s = findSent(sent, d.key);
    if (s && d.code == s->code) continue;
    out.push_back({d.key, d.code, s != nullptr, s ? std::string(s->code) : std::string(), d.key == tomorrow});
  }
  return out;
}

void recordSent(SentDay sent[kMaxDays], uint32_t key, const std::string& code) {
  int slot = -1;
  for (int i = 0; i < kMaxDays && slot < 0; ++i)
    if (sent[i].key == key) slot = i;
  for (int i = 0; i < kMaxDays && slot < 0; ++i)
    if (sent[i].key == 0) slot = i;
  if (slot < 0) {  // evict the oldest day
    slot = 0;
    for (int i = 1; i < kMaxDays; ++i)
      if (sent[i].key < sent[slot].key) slot = i;
  }
  sent[slot].key = key;
  memset(sent[slot].code, 0, sizeof sent[slot].code);
  strncpy(sent[slot].code, code.c_str(), sizeof sent[slot].code - 1);
}

void pruneOld(SentDay sent[kMaxDays], int64_t now) {
  const uint32_t today = todayKey(now);
  for (int i = 0; i < kMaxDays; ++i)
    if (sent[i].key && sent[i].key < today) memset(&sent[i], 0, sizeof sent[i]);
}

std::vector<sched::DayCode> knownDays(const SentDay sent[kMaxDays]) {
  std::vector<sched::DayCode> out;
  for (int i = 0; i < kMaxDays; ++i)
    if (sent[i].key && sched::validCode(sent[i].code)) out.push_back({sent[i].key, sent[i].code});
  return out;
}

bool dueReminder(const std::vector<sched::Window>& windows, int64_t now, int64_t lastReminded, int leadSec,
                 sched::Window& out) {
  for (const auto& w : windows) {
    if (w.start <= lastReminded) continue;
    if (now >= w.start - leadSec && now < w.start) {
      out = w;
      return true;
    }
  }
  return false;
}
