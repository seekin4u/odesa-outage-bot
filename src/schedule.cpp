#include "schedule.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

namespace sched {

bool encodeHour(const char* v, char& out) {
  if (!v) return false;
  if (!strcmp(v, "yes")) out = '0';
  else if (!strcmp(v, "no")) out = '1';
  else if (!strcmp(v, "first")) out = '2';
  else if (!strcmp(v, "second")) out = '3';
  else return false;  // includes maybe/mfirst/msecond: not valid in fact data
  return true;
}

bool validCode(const std::string& code) {
  if (code.size() != kHours) return false;
  for (char c : code)
    if (c < '0' || c > '3') return false;
  return true;
}

bool operator==(const Interval& a, const Interval& b) {
  return a.startMin == b.startMin && a.endMin == b.endMin;
}

std::vector<Interval> intervals(const std::string& code) {
  std::vector<Interval> out;
  if (!validCode(code)) return out;
  bool off[kSlots];
  for (int h = 0; h < kHours; ++h) {
    char c = code[h];
    off[2 * h] = (c == '1' || c == '2');
    off[2 * h + 1] = (c == '1' || c == '3');
  }
  for (int s = 0; s < kSlots;) {
    if (!off[s]) { ++s; continue; }
    int e = s;
    while (e < kSlots && off[e]) ++e;
    out.push_back({s * 30, e * 30});
    s = e;
  }
  return out;
}

std::string hm(int minutes) {
  char buf[8];
  snprintf(buf, sizeof buf, "%02d:%02d", minutes / 60, minutes % 60);
  return buf;
}

std::string formatIntervals(const std::vector<Interval>& iv, const char* sep) {
  std::string s;
  for (size_t i = 0; i < iv.size(); ++i) {
    if (i) s += sep;
    s += hm(iv[i].startMin) + "–" + hm(iv[i].endMin);
  }
  return s;
}

// ---------------- time ----------------

bool operator==(const Date& a, const Date& b) { return a.y == b.y && a.m == b.m && a.d == b.d; }

int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static Date civilFromDays(int64_t z) {
  const int64_t days = z;
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  Date dt;
  dt.d = (int)(doy - (153 * mp + 2) / 5 + 1);
  dt.m = (int)(mp < 10 ? mp + 3 : mp - 9);
  dt.y = (int)(yoe + era * 400 + (dt.m <= 2));
  dt.wday = (int)((((days % 7) + 7) % 7 + 3) % 7 + 1);  // 1970-01-01 was a Thursday
  return dt;
}

static int64_t floorDiv(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

// Unix day of the last Sunday of a month.
static int64_t lastSunday(int y, int m) {
  int64_t last = (m == 12 ? daysFromCivil(y + 1, 1, 1) : daysFromCivil(y, m + 1, 1)) - 1;
  int wd = civilFromDays(last).wday;  // 7 = Sunday
  return last - (wd % 7);
}

int kyivOffsetSec(int64_t utc) {
  int y = civilFromDays(floorDiv(utc, 86400)).y;
  int64_t start = lastSunday(y, 3) * 86400 + 3600;   // 01:00 UTC
  int64_t end = lastSunday(y, 10) * 86400 + 3600;
  return (utc >= start && utc < end) ? 3 * 3600 : 2 * 3600;
}

Date kyivDate(int64_t utc) { return civilFromDays(floorDiv(utc + kyivOffsetSec(utc), 86400)); }

int kyivMinuteOfDay(int64_t utc) {
  int64_t local = utc + kyivOffsetSec(utc);
  return (int)((local - floorDiv(local, 86400) * 86400) / 60);
}

int64_t kyivLocalToUtc(const Date& date, int minutes) {
  int64_t local = daysFromCivil(date.y, date.m, date.d) * 86400 + (int64_t)minutes * 60;
  int64_t t = local - kyivOffsetSec(local - 2 * 3600);
  return local - kyivOffsetSec(t);
}

int64_t kyivMidnightUtc(int64_t utc) { return kyivLocalToUtc(kyivDate(utc), 0); }

bool parseIsoUtc(const char* s, int64_t& out) {
  if (!s) return false;
  int y, mo, d, h, mi, se, n = 0;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &se, &n) != 6) return false;
  const char* p = s + n;
  if (*p == '.') {
    ++p;
    while (*p >= '0' && *p <= '9') ++p;
  }
  if (*p != 'Z' || p[1] != '\0') return false;
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60) return false;
  out = daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
  return true;
}

// ---------------- windows ----------------

std::vector<Window> outageWindows(std::vector<DayCode> days) {
  std::sort(days.begin(), days.end(), [](const DayCode& a, const DayCode& b) { return a.key < b.key; });
  std::vector<Window> out;
  for (const auto& day : days) {
    Date dt = kyivDate(day.key);
    for (const auto& iv : intervals(day.code)) {
      Window w{kyivLocalToUtc(dt, iv.startMin), kyivLocalToUtc(dt, iv.endMin)};
      if (!out.empty() && out.back().end == w.start) out.back().end = w.end;
      else out.push_back(w);
    }
  }
  return out;
}

// ---------------- messages ----------------

static const char* const kDays[] = {"", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Нд"};

static std::string dateLabel(const Date& d) {
  char buf[24];
  snprintf(buf, sizeof buf, "%s %02d.%02d", kDays[d.wday], d.d, d.m);
  return buf;
}

static std::string duration(int minutes) {
  char buf[32];
  if (minutes % 60) snprintf(buf, sizeof buf, "%d год %d хв", minutes / 60, minutes % 60);
  else snprintf(buf, sizeof buf, "%d год", minutes / 60);
  return buf;
}

std::string scheduleMessage(const std::string& group, const Date& date, bool tomorrow,
                            const std::string& code, const std::string* prevCode,
                            const std::string& dtekUpdate) {
  std::string m = prevCode ? "🔄 Графік змінився · " : "📅 Графік · ";
  m += "Черга " + group + "\n" + dateLabel(date) + (tomorrow ? " (завтра)" : " (сьогодні)") + "\n\n";
  auto iv = intervals(code);
  int total = 0;
  if (iv.empty()) {
    m += "🟢 Відключень не заплановано\n";
  } else {
    for (const auto& i : iv) {
      m += "🔴 " + hm(i.startMin) + "–" + hm(i.endMin) + "\n";
      total += i.endMin - i.startMin;
    }
    m += "Разом без світла: " + duration(total) + "\n";
  }
  if (prevCode) {
    auto prev = intervals(*prevCode);
    m += "\nБуло: " + (prev.empty() ? std::string("без відключень") : formatIntervals(prev, ", ")) + "\n";
  }
  if (!dtekUpdate.empty()) m += "\nДТЕК оновив: " + dtekUpdate;
  return m;
}

std::string reminderMessage(const std::string& group, const Window& w, int64_t now) {
  int mins = (int)((w.start - now + 59) / 60);
  if (mins < 1) mins = 1;
  Date ds = kyivDate(w.start);
  std::string end;
  int endMin = kyivMinuteOfDay(w.end);
  if (endMin == 0 && kyivDate(w.end - 1) == ds) end = "24:00";
  else {
    end = hm(endMin);
    if (!(kyivDate(w.end) == ds)) end += " (" + dateLabel(kyivDate(w.end)) + ")";
  }
  char head[64];
  snprintf(head, sizeof head, "⏰ Через %d хв відключення · Черга ", mins);
  return std::string(head) + group + "\n🔴 " + hm(kyivMinuteOfDay(w.start)) + "–" + end;
}

}  // namespace sched
