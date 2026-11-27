// Pure schedule logic: no Arduino dependencies, unit-tested on the host.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace sched {

constexpr int kHours = 24;
constexpr int kSlots = 48;  // half-hour slots per day

// A day's schedule for one subgroup is a 24-char "code", one char per hour:
//   '0' = power on all hour (yes)    '1' = off all hour (no)
//   '2' = off first 30 min (first)   '3' = off second 30 min (second)
bool encodeHour(const char* value, char& out);
bool validCode(const std::string& code);

struct Interval {
  int startMin;  // minutes from local midnight
  int endMin;    // exclusive, 1440 = 24:00
};
bool operator==(const Interval& a, const Interval& b);

std::vector<Interval> intervals(const std::string& code);
std::string hm(int minutes);  // 90 -> "01:30", 1440 -> "24:00"
std::string formatIntervals(const std::vector<Interval>& iv, const char* sep);

// ---- Europe/Kyiv time (EET/EEST, EU DST rules) ----
struct Date {
  int y, m, d;
  int wday;  // 1 = Monday .. 7 = Sunday
};
bool operator==(const Date& a, const Date& b);

int64_t daysFromCivil(int y, int m, int d);
int kyivOffsetSec(int64_t utc);
Date kyivDate(int64_t utc);
int kyivMinuteOfDay(int64_t utc);
int64_t kyivLocalToUtc(const Date& date, int minutes);
int64_t kyivMidnightUtc(int64_t utc);  // start of the Kyiv day containing utc
bool parseIsoUtc(const char* s, int64_t& out);  // "2026-11-27T14:25:59.577Z"

// ---- Outage windows across consecutive days (for reminders) ----
struct DayCode {
  uint32_t key;  // Unix ts of Kyiv midnight, as used in fact.data
  std::string code;
};
struct Window {
  int64_t start, end;  // UTC
};
std::vector<Window> outageWindows(std::vector<DayCode> days);

// ---- Telegram message text ----
std::string scheduleMessage(const std::string& group, const Date& date, bool tomorrow,
                            const std::string& code, const std::string* prevCode,
                            const std::string& dtekUpdate);
std::string reminderMessage(const std::string& group, const Window& w, int64_t now);

}  // namespace sched
