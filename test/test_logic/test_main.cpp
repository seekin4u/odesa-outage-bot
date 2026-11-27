// Host tests: pio test -e native
#include <ArduinoJson.h>
#include <unity.h>

#include <string.h>

#include <string>

#include "engine.h"
#include "parse.h"
#include "schedule.h"

using namespace sched;

static const uint32_t kNov17 = 1794866400;  // 2026-11-17 00:00 Kyiv (Tue)
static const uint32_t kNov18 = kNov17 + 86400;

static std::string codeToFeedHours(const std::string& code) {
  static const char* names[] = {"yes", "no", "first", "second"};
  std::string s = "{";
  for (int h = 0; h < 24; ++h) {
    if (h) s += ",";
    s += "\"" + std::to_string(h + 1) + "\":\"" + names[code[h] - '0'] + "\"";
  }
  return s + "}";
}

static std::string makeFeed(const std::string& days /* "\"ts\":{...}" */, const char* region = "odesa",
                            const char* ok = "true", const char* status = "parsed") {
  return std::string("{\"regionId\":\"") + region + "\",\"lastUpdated\":\"2026-11-17T05:56:10.026Z\"," +
         "\"fact\":{\"data\":{" + days + "},\"update\":\"16.11.2026 23:37\",\"today\":1794866400}," +
         "\"preset\":{\"big\":\"ignored\"},\"attention\":{\"text\":\"Шановні клієнти!\"}," +
         "\"lastUpdateStatus\":{\"status\":\"" + status + "\",\"ok\":" + ok + "}," +
         "\"meta\":{\"contentHash\":\"x\",\"attentionHash\":\"abc123\"}}";
}

static std::string day(uint32_t ts, const std::string& groupsJson) {
  return "\"" + std::to_string(ts) + "\":{" + groupsJson + "}";
}

static bool parse(const std::string& json, Feed& f, std::string& err, const std::string& group = "3.1") {
  JsonDocument filter, doc;
  buildFilter(filter, group);
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) { err = "json"; return false; }
  return parseFeed(doc.as<JsonVariantConst>(), "odesa", group, f, err);
}

// GPV3.1 and GPV4.2 from the Kyiv-oblast sample (17.11.2026)
static const std::string kCode31 = "111000000111100000000111";
static const std::string kCode42 = "000000000011111120000311";

// ---------------- schedule ----------------

void test_encode_hour() {
  char c;
  TEST_ASSERT_TRUE(encodeHour("yes", c)); TEST_ASSERT_EQUAL_CHAR('0', c);
  TEST_ASSERT_TRUE(encodeHour("no", c)); TEST_ASSERT_EQUAL_CHAR('1', c);
  TEST_ASSERT_TRUE(encodeHour("first", c)); TEST_ASSERT_EQUAL_CHAR('2', c);
  TEST_ASSERT_TRUE(encodeHour("second", c)); TEST_ASSERT_EQUAL_CHAR('3', c);
  TEST_ASSERT_FALSE(encodeHour("maybe", c));
  TEST_ASSERT_FALSE(encodeHour("mfirst", c));
  TEST_ASSERT_FALSE(encodeHour(nullptr, c));
}

void test_intervals_full_hours_and_midnight() {
  auto iv = intervals(kCode31);
  TEST_ASSERT_EQUAL(3, iv.size());
  TEST_ASSERT_EQUAL_STRING("00:00–03:00, 09:00–13:00, 21:00–24:00", formatIntervals(iv, ", ").c_str());
}

void test_intervals_half_hours_merge() {
  // 11..16 no + 17 first -> 10:00–16:30; 22 second + 23,24 no -> 21:30–24:00
  TEST_ASSERT_EQUAL_STRING("10:00–16:30, 21:30–24:00", formatIntervals(intervals(kCode42), ", ").c_str());
  // second then first -> one hour across the boundary
  TEST_ASSERT_EQUAL_STRING("01:30–02:30", formatIntervals(intervals("032000000000000000000000"), ", ").c_str());
}

void test_intervals_none_and_invalid() {
  TEST_ASSERT_EQUAL(0, intervals(std::string(24, '0')).size());
  TEST_ASSERT_FALSE(validCode("12"));
  TEST_ASSERT_FALSE(validCode(std::string(24, '4')));
}

void test_hm() {
  TEST_ASSERT_EQUAL_STRING("00:00", hm(0).c_str());
  TEST_ASSERT_EQUAL_STRING("13:30", hm(810).c_str());
  TEST_ASSERT_EQUAL_STRING("24:00", hm(1440).c_str());
}

// ---------------- time ----------------

void test_kyiv_date_from_key() {
  Date d = kyivDate(kNov17);
  TEST_ASSERT_EQUAL(2026, d.y); TEST_ASSERT_EQUAL(11, d.m); TEST_ASSERT_EQUAL(17, d.d);
  TEST_ASSERT_EQUAL(2, d.wday);  // Tuesday
  TEST_ASSERT_EQUAL(0, kyivMinuteOfDay(kNov17));
  TEST_ASSERT_EQUAL(5, kyivDate(1795730400).wday);  // 2026-11-27 Friday
  // 21:59:59 UTC on 16.11 is still the 16th in Kyiv
  TEST_ASSERT_EQUAL(16, kyivDate(kNov17 - 1).d);
}

void test_kyiv_dst() {
  // Summer: 2026-07-01 00:00 Kyiv = 2026-06-30 21:00 UTC
  int64_t jul1 = kyivLocalToUtc({2026, 7, 1, 0}, 0);
  TEST_ASSERT_EQUAL_INT64(daysFromCivil(2026, 7, 1) * 86400 - 3 * 3600, jul1);
  // 25 Oct 2026 (DST ends) is a 25-hour day; 29 Mar 2026 (DST starts) is 23 hours
  TEST_ASSERT_EQUAL_INT64(25 * 3600, kyivLocalToUtc({2026, 10, 25, 0}, 1440) - kyivLocalToUtc({2026, 10, 25, 0}, 0));
  TEST_ASSERT_EQUAL_INT64(23 * 3600, kyivLocalToUtc({2026, 3, 29, 0}, 1440) - kyivLocalToUtc({2026, 3, 29, 0}, 0));
  TEST_ASSERT_EQUAL_INT64(kNov17, kyivMidnightUtc(kNov17 + 13 * 3600));
}

void test_parse_iso() {
  int64_t t;
  TEST_ASSERT_TRUE(parseIsoUtc("2026-11-16T22:00:00Z", t)); TEST_ASSERT_EQUAL_INT64(kNov17, t);
  TEST_ASSERT_TRUE(parseIsoUtc("2026-11-16T22:00:00.026Z", t)); TEST_ASSERT_EQUAL_INT64(kNov17, t);
  TEST_ASSERT_FALSE(parseIsoUtc("2026-11-16T22:00:00", t));
  TEST_ASSERT_FALSE(parseIsoUtc("garbage", t));
}

// ---------------- parse ----------------

void test_parse_valid_feed_with_filter() {
  std::string json = makeFeed(day(kNov17, "\"GPV3.1\":" + codeToFeedHours(kCode31) + ",\"GPV4.2\":" + codeToFeedHours(kCode42)));
  Feed f; std::string err;
  TEST_ASSERT_TRUE_MESSAGE(parse(json, f, err), err.c_str());
  TEST_ASSERT_EQUAL(1, f.days.size());
  TEST_ASSERT_EQUAL_UINT32(kNov17, f.days[0].key);
  TEST_ASSERT_EQUAL_STRING(kCode31.c_str(), f.days[0].code.c_str());
  TEST_ASSERT_EQUAL_STRING("16.11.2026 23:37", f.dtekUpdate.c_str());
  TEST_ASSERT_EQUAL_STRING("abc123", f.attentionHash.c_str());
  TEST_ASSERT_EQUAL_INT64(kNov17 + 7 * 3600 + 56 * 60 + 10, f.lastUpdated + 0);
  // other group through the same document
  TEST_ASSERT_TRUE(parse(json, f, err, "4.2"));
  TEST_ASSERT_EQUAL_STRING(kCode42.c_str(), f.days[0].code.c_str());
}

void test_parse_rejects_bad_feeds() {
  Feed f; std::string err;
  std::string good = day(kNov17, "\"GPV3.1\":" + codeToFeedHours(kCode31));
  TEST_ASSERT_FALSE(parse(makeFeed(good, "kyiv"), f, err));
  TEST_ASSERT_FALSE(parse(makeFeed(good, "odesa", "false"), f, err));
  TEST_ASSERT_FALSE(parse(makeFeed(good, "odesa", "true", "error"), f, err));
  TEST_ASSERT_FALSE(parse(makeFeed(""), f, err));                                       // no days
  TEST_ASSERT_FALSE(parse(makeFeed(day(kNov17, "\"GPV4.2\":" + codeToFeedHours(kCode42))), f, err));  // no group
  TEST_ASSERT_FALSE(parse(makeFeed(day(kNov17 + 3600, "\"GPV3.1\":" + codeToFeedHours(kCode31))), f, err));  // not midnight

  std::string hours = codeToFeedHours(kCode31);
  std::string missing24 = hours.substr(0, hours.rfind(",\"24\"")) + "}";
  TEST_ASSERT_FALSE(parse(makeFeed(day(kNov17, "\"GPV3.1\":" + missing24)), f, err));

  std::string maybe = hours;
  maybe.replace(maybe.find("\"5\":\"yes\""), 9, "\"5\":\"maybe\"");
  TEST_ASSERT_FALSE(parse(makeFeed(day(kNov17, "\"GPV3.1\":" + maybe)), f, err));
}

// ---------------- engine ----------------

static Feed feedOf(std::vector<DayCode> days) { Feed f; f.days = days; return f; }

void test_detect_first_send_then_no_change() {
  SentDay sent[kMaxDays] = {};
  int64_t now = kNov17 + 10 * 3600;
  Feed f = feedOf({{kNov17, kCode31}});
  auto ch = detectChanges(f, sent, now);
  TEST_ASSERT_EQUAL(1, ch.size());
  TEST_ASSERT_FALSE(ch[0].hasPrev);
  TEST_ASSERT_FALSE(ch[0].tomorrow);
  recordSent(sent, ch[0].key, ch[0].code);
  TEST_ASSERT_EQUAL(0, detectChanges(f, sent, now).size());
}

void test_detect_change_and_tomorrow() {
  SentDay sent[kMaxDays] = {};
  int64_t now = kNov17 + 20 * 3600;
  recordSent(sent, kNov17, kCode31);
  auto ch = detectChanges(feedOf({{kNov17, kCode42}, {kNov18, kCode31}}), sent, now);
  TEST_ASSERT_EQUAL(2, ch.size());
  TEST_ASSERT_TRUE(ch[0].hasPrev);
  TEST_ASSERT_EQUAL_STRING(kCode31.c_str(), ch[0].prev.c_str());
  TEST_ASSERT_TRUE(ch[1].tomorrow);
  TEST_ASSERT_FALSE(ch[1].hasPrev);
}

void test_detect_ignores_other_days_and_prunes() {
  SentDay sent[kMaxDays] = {};
  int64_t now = kNov18 + 3600;  // the 18th
  TEST_ASSERT_EQUAL(0, detectChanges(feedOf({{kNov17, kCode31}, {kNov18 + 2 * 86400, kCode31}}), sent, now).size());
  recordSent(sent, kNov17, kCode31);
  recordSent(sent, kNov18, kCode42);
  pruneOld(sent, now);
  auto known = knownDays(sent);
  TEST_ASSERT_EQUAL(1, known.size());
  TEST_ASSERT_EQUAL_UINT32(kNov18, known[0].key);
  // midnight rollover: tomorrow's already-sent schedule is not re-sent as "today"
  TEST_ASSERT_EQUAL(0, detectChanges(feedOf({{kNov18, kCode42}}), sent, now).size());
}

void test_windows_merge_across_midnight() {
  // 17th ends with 21:00–24:00, 18th starts with 00:00–03:00 -> one window 21:00–03:00
  auto w = outageWindows({{kNov18, kCode31}, {kNov17, kCode31}});
  TEST_ASSERT_EQUAL(5, w.size());
  TEST_ASSERT_EQUAL_INT64(kNov17, w[0].start);
  TEST_ASSERT_EQUAL_INT64(kNov17 + 21 * 3600, w[2].start);
  TEST_ASSERT_EQUAL_INT64(kNov18 + 3 * 3600, w[2].end);
}

void test_due_reminder() {
  auto w = outageWindows({{kNov17, kCode31}});
  int64_t start = kNov17 + 9 * 3600;
  Window got;
  TEST_ASSERT_FALSE(dueReminder(w, start - 1801, 0, 1800, got));
  TEST_ASSERT_TRUE(dueReminder(w, start - 1800, 0, 1800, got));
  TEST_ASSERT_EQUAL_INT64(start, got.start);
  TEST_ASSERT_FALSE(dueReminder(w, start - 600, start, 1800, got));  // already reminded
  TEST_ASSERT_FALSE(dueReminder(w, start, 0, 1800, got));            // already started
}

// ---------------- messages ----------------

void test_messages() {
  std::string m = scheduleMessage("3.1", kyivDate(kNov17), false, kCode31, nullptr, "16.11.2026 23:37");
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "📅 Графік · Черга 3.1\nВт 17.11 (сьогодні)"));
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "🔴 21:00–24:00"));
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "Разом без світла: 10 год"));
  TEST_ASSERT_NULL(strstr(m.c_str(), "Було"));

  std::string prev = kCode31;
  m = scheduleMessage("3.1", kyivDate(kNov18), true, std::string(24, '0'), &prev, "");
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "🔄 Графік змінився"));
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "(завтра)"));
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "🟢 Відключень не заплановано"));
  TEST_ASSERT_NOT_NULL(strstr(m.c_str(), "Було: 00:00–03:00, 09:00–13:00, 21:00–24:00"));

  auto w = outageWindows({{kNov17, kCode31}});
  std::string r = reminderMessage("3.1", w[2], w[2].start - 1800);
  TEST_ASSERT_EQUAL_STRING("⏰ Через 30 хв відключення · Черга 3.1\n🔴 21:00–24:00", r.c_str());
  auto w2 = outageWindows({{kNov17, kCode31}, {kNov18, kCode31}});
  r = reminderMessage("3.1", w2[2], w2[2].start - 1700);
  TEST_ASSERT_EQUAL_STRING("⏰ Через 29 хв відключення · Черга 3.1\n🔴 21:00–03:00 (Ср 18.11)", r.c_str());
}

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_encode_hour);
  RUN_TEST(test_intervals_full_hours_and_midnight);
  RUN_TEST(test_intervals_half_hours_merge);
  RUN_TEST(test_intervals_none_and_invalid);
  RUN_TEST(test_hm);
  RUN_TEST(test_kyiv_date_from_key);
  RUN_TEST(test_kyiv_dst);
  RUN_TEST(test_parse_iso);
  RUN_TEST(test_parse_valid_feed_with_filter);
  RUN_TEST(test_parse_rejects_bad_feeds);
  RUN_TEST(test_detect_first_send_then_no_change);
  RUN_TEST(test_detect_change_and_tomorrow);
  RUN_TEST(test_detect_ignores_other_days_and_prunes);
  RUN_TEST(test_windows_merge_across_midnight);
  RUN_TEST(test_due_reminder);
  RUN_TEST(test_messages);
  return UNITY_END();
}
