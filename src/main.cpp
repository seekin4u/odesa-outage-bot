// Odesa (DTEK) outage-schedule bot for the ESP32-C3 SuperMini.
// Polls the outage-data-ua mirror, sends Telegram messages when today's or
// tomorrow's schedule for the chosen subgroup changes, and reminds 30 min
// before each planned outage.
#include <Arduino.h>
#include <WiFi.h>
#include <string.h>

#include <algorithm>
#include <time.h>

#include "config.h"
#include "engine.h"
#include "net.h"
#include "schedule.h"
#include "secrets.h"
#include "store.h"

static State st;
static Feed feed;            // last valid feed (RAM only)
static bool haveFeed = false;
static std::string etag;
static int64_t lastFetchOk = 0;   // UTC of last successful (200/304) fetch
static std::string lastError;
static uint32_t fetchDueMs = 0, pollDueMs = 0, remindDueMs = 0, wifiLostMs = 0, heapLogMs = 0, bootMs = 0;
static bool lastFetchFailed = false;

// ---------------- LED ----------------

static void led(bool on) { digitalWrite(LED_PIN, on ? LOW : HIGH); }

static void updateLed() {
  uint32_t t = millis();
  if (WiFi.status() != WL_CONNECTED) led((t / 150) % 2);        // fast blink: no Wi-Fi
  else if (lastFetchFailed) led((t / 1000) % 2);                 // slow blink: feed error
  else led(false);
}

static void flash() { led(true); delay(60); led(false); }

// ---------------- helpers ----------------

static int64_t nowUtc() { return (int64_t)time(nullptr); }
static bool clockValid() { return nowUtc() > 1700000000; }

static bool send(const std::string& text) {
  bool ok = tgSend(text);
  Serial.printf("[tg] %s: %.60s\n", ok ? "sent" : "FAILED", text.c_str());
  return ok;
}

static std::string ago(int64_t t) {
  if (!t) return "ніколи";
  int64_t s = nowUtc() - t;
  char b[32];
  if (s < 120) snprintf(b, sizeof b, "%lld с тому", (long long)s);
  else if (s < 7200) snprintf(b, sizeof b, "%lld хв тому", (long long)(s / 60));
  else snprintf(b, sizeof b, "%lld год тому", (long long)(s / 3600));
  return b;
}

static const sched::DayCode* feedDay(uint32_t key) {
  for (const auto& d : feed.days)
    if (d.key == key) return &d;
  return nullptr;
}

static std::string statusText() {
  int64_t now = nowUtc();
  std::string m = "ℹ️ Черга " + std::string(st.group) + "\n";
  for (uint32_t key : {todayKey(now), tomorrowKey(now)}) {
    sched::Date d = sched::kyivDate(key);
    char head[40];
    snprintf(head, sizeof head, "\n%02d.%02d%s: ", d.d, d.m, key == todayKey(now) ? " (сьогодні)" : " (завтра)");
    m += head;
    const sched::DayCode* day = haveFeed ? feedDay(key) : nullptr;
    if (!day) m += "графіка ще немає";
    else {
      auto iv = sched::intervals(day->code);
      m += iv.empty() ? std::string("без відключень") : sched::formatIntervals(iv, ", ");
    }
  }
  m += "\n\nДжерело: " + ago(lastFetchOk);
  if (haveFeed) m += ", дзеркало оновлене " + ago(feed.lastUpdated) + ", ДТЕК: " + feed.dtekUpdate;
  if (lastFetchFailed) m += "\n⚠️ Остання помилка: " + lastError;
  char sys[96];
  snprintf(sys, sizeof sys, "\nWi-Fi %d dBm · heap %u B · uptime %lu хв", WiFi.RSSI(), (unsigned)ESP.getFreeHeap(),
           (unsigned long)((millis() - bootMs) / 60000));
  return m + sys;
}

// ---------------- core cycle ----------------

static void doFetch() {
  std::string newTag, err;
  Feed fresh;
  FetchResult r = fetchFeed(st.group, etag, newTag, fresh, err);
  if (r == FetchResult::Error) {
    lastFetchFailed = true;
    lastError = err;
    Serial.printf("[feed] error: %s (keeping last valid data)\n", err.c_str());
    return;
  }
  lastFetchFailed = false;
  lastFetchOk = nowUtc();
  if (r == FetchResult::Ok) {
    feed = std::move(fresh);
    haveFeed = true;
    etag = newTag;
    flash();
  }
  Serial.printf("[feed] %s, %u day(s), mirror %s, DTEK %s\n", r == FetchResult::Ok ? "200" : "304",
                (unsigned)feed.days.size(), ago(feed.lastUpdated).c_str(), feed.dtekUpdate.c_str());
}

static void processChanges() {
  if (!haveFeed) return;
  int64_t now = nowUtc();
  pruneOld(st.days, now);
  for (const Change& c : detectChanges(feed, st.days, now)) {
    std::string msg = sched::scheduleMessage(st.group, sched::kyivDate(c.key), c.tomorrow, c.code,
                                             c.hasPrev ? &c.prev : nullptr, feed.dtekUpdate);
    if (send(msg)) recordSent(st.days, c.key, c.code);  // on failure: retried next cycle
  }

#if FORWARD_ATTENTION
  std::string h = feed.attentionHash.substr(0, sizeof st.attHash - 1);
  if (!h.empty() && h != st.attHash && !feed.attentionText.empty()) {
    if (send("📢 ДТЕК:\n" + feed.attentionText)) strncpy(st.attHash, h.c_str(), sizeof st.attHash - 1);
  }
#endif

  // Stale mirror: warn once, and once more when it recovers.
  bool stale = now - feed.lastUpdated > STALE_AFTER_SEC;
  if (stale && !st.staleWarned) {
    if (send("⚠️ Дані про графік не оновлювалися " + ago(feed.lastUpdated) +
             ". Зміни можуть приходити із запізненням."))
      st.staleWarned = 1;
  } else if (!stale && st.staleWarned) {
    if (send("✅ Дані про графік знову оновлюються.")) st.staleWarned = 0;
  }
  saveState(st);
}

static void processReminders() {
  int64_t now = nowUtc();
  sched::Window w;
  if (!dueReminder(sched::outageWindows(knownDays(st.days)), now, st.lastReminded, REMINDER_LEAD_SEC, w)) return;
  if (send(sched::reminderMessage(st.group, w, now))) {
    st.lastReminded = w.start;
    saveState(st);
  }
}

static void handleCommand(std::string text) {
  size_t at = text.find('@');  // "/status@MyBot"
  size_t sp = text.find(' ');
  std::string cmd = text.substr(0, std::min(at, sp));
  std::string arg = sp == std::string::npos ? "" : text.substr(sp + 1);
  while (!arg.empty() && arg.back() == ' ') arg.pop_back();

  if (cmd == "/status" || cmd == "/now") {
    send(statusText());
  } else if (cmd == "/group") {
    if (!validGroup(arg)) { send("Вкажіть чергу, наприклад: /group 3.1"); return; }
    if (arg == st.group) { send("Черга вже " + arg); return; }
    strncpy(st.group, arg.c_str(), sizeof st.group - 1);
    memset(st.days, 0, sizeof st.days);
    st.lastReminded = 0;
    saveState(st);
    haveFeed = false;
    etag.clear();
    fetchDueMs = millis();  // refetch now; the new group's schedule is sent as a change
    send("✅ Черга змінена на " + arg);
  } else {
    send("Команди:\n/status — поточний графік і стан бота\n/group 3.1 — змінити чергу\n\n"
         "Бот надсилає графік, коли він змінюється на сьогодні чи завтра, і нагадує за 30 хв до відключення. "
         "Це плановий графік, а не факт наявності світла.");
  }
}

static void pollCommands() {
  std::vector<TgCommand> cmds;
  int64_t before = st.tgOffset;
  if (!tgPoll(st.tgOffset, cmds)) return;
  if (st.tgOffset != before) saveState(st);  // confirm before acting, so a crash can't loop a command
  for (auto& c : cmds) handleCommand(c.text);
}

// ---------------- Wi-Fi / time ----------------

static void wifiBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // SuperMini antenna fix
}

static bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) { wifiLostMs = 0; return true; }
  if (!wifiLostMs) wifiLostMs = millis();
  if (millis() - wifiLostMs > WIFI_RESTART_AFTER_MS) {
    Serial.println("[wifi] down too long, restarting");
    ESP.restart();
  }
  return false;
}

// ---------------- Arduino ----------------

void setup() {
  bootMs = millis();
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  led(false);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  delay(500);
  Serial.println("\n[boot] Odesa outage bot");

  loadState(st);
  Serial.printf("[boot] group %s\n", st.group);
  wifiBegin();
  configTzTime(TZ_KYIV, "pool.ntp.org", "time.cloudflare.com");
}

void loop() {
  updateLed();
  static uint32_t waitLogMs = 0;
  bool wifi = ensureWifi();
  if (!wifi || !clockValid()) {
    if (millis() - waitLogMs > 3000) {
      waitLogMs = millis();
      if (!wifi) Serial.printf("[wifi] connecting to \"%s\", status %d\n", WIFI_SSID, (int)WiFi.status());
      else Serial.println("[time] waiting for NTP");
    }
    delay(100);
    return;
  }

  static bool started = false;
  if (!started) {
    started = true;
    Serial.printf("[boot] online, IP %s\n", WiFi.localIP().toString().c_str());
#if BOOT_MESSAGE
    send("🔌 Бот увімкнувся · черга " + std::string(st.group));
#endif
  }

  uint32_t t = millis();
  if ((int32_t)(t - fetchDueMs) >= 0) {
    fetchDueMs = t + FETCH_INTERVAL_MS;
    doFetch();
    processChanges();
  }
  if ((int32_t)(t - remindDueMs) >= 0) {
    remindDueMs = t + 15000;
    processReminders();
  }
  if ((int32_t)(t - pollDueMs) >= 0) {
    pollDueMs = t + TG_POLL_INTERVAL_MS;
    pollCommands();
  }

  static bool btnPrev = true;
  bool btn = digitalRead(BUTTON_PIN);
  if (btnPrev && !btn) {
    delay(30);
    if (!digitalRead(BUTTON_PIN)) send(statusText());
  }
  btnPrev = btn;

  if (t - heapLogMs > 5UL * 60 * 1000) {
    heapLogMs = t;
    Serial.printf("[sys] heap %u, min %u, rssi %d\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  WiFi.RSSI());
  }
  delay(50);
}
