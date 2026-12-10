// Non-secret settings. Secrets live in secrets.h (git-ignored), see secrets.h.example.
#pragma once

#define FEED_URL "https://raw.githubusercontent.com/uapowerguardkit/outage-data-ua/main/data/odesa.json"
#define FEED_REGION "odesa"
#define DEFAULT_GROUP "3.1"  // changeable at runtime with /group

#define FETCH_INTERVAL_MS (2UL * 60 * 1000)  // unchanged polls cost a tiny 304 reply (ETag)
#define TG_POLL_INTERVAL_MS (20UL * 1000)    // how often to check for /commands
#define REMINDER_LEAD_SEC (30 * 60)          // "outage in 30 min"
#define STALE_WARNING 1                      // 0 = never warn about stale data
#define STALE_AFTER_SEC (4 * 60 * 60)        // warn once if the mirror stops updating this long
#define WIFI_RESTART_AFTER_MS (10UL * 60 * 1000)

#define FORWARD_ATTENTION 0  // 1 = also forward DTEK's announcement banner when it changes
#define BOOT_MESSAGE 0       // 1 = send "bot started" after every boot (≈ "power is back")

#define LED_PIN 8     // SuperMini onboard blue LED, active LOW
#define BUTTON_PIN 9  // BOOT button: press = send /status
#define TZ_KYIV "EET-2EEST,M3.5.0/3,M10.5.0/4"
