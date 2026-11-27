// Change detection and reminder bookkeeping. Pure logic, unit-tested on the host.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "parse.h"
#include "schedule.h"

constexpr int kMaxDays = 3;

struct SentDay {
  uint32_t key;   // 0 = empty slot
  char code[25];  // last code successfully sent to Telegram
};

struct Change {
  uint32_t key;
  std::string code;
  bool hasPrev;
  std::string prev;
  bool tomorrow;
};

uint32_t todayKey(int64_t now);
uint32_t tomorrowKey(int64_t now);

// Days of the feed that are today/tomorrow and differ from what was last sent.
std::vector<Change> detectChanges(const Feed& feed, const SentDay sent[kMaxDays], int64_t now);
void recordSent(SentDay sent[kMaxDays], uint32_t key, const std::string& code);
void pruneOld(SentDay sent[kMaxDays], int64_t now);
std::vector<sched::DayCode> knownDays(const SentDay sent[kMaxDays]);

// Finds the outage whose reminder is due now; false if none.
// A window is due when start - lead <= now < start and start > lastReminded.
bool dueReminder(const std::vector<sched::Window>& windows, int64_t now, int64_t lastReminded, int leadSec,
                 sched::Window& out);
