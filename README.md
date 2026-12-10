# Odesa outage bot (ESP32-C3 SuperMini)

An ESP32-C3 SuperMini board that watches the DTEK Odesa **planned** outage schedule for one subgroup
and posts to Telegram:

- the schedule for today and tomorrow, whenever it appears or changes;
- a reminder 30 minutes before each outage.

It shows the planned schedule only. It does not check whether you actually have power.

Data source: [uapowerguardkit/outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua), a
third-party mirror that scrapes DTEK's website; it is not an official DTEK API. The board checks it
every 2 minutes, but GitHub can cache the file for up to 5 minutes, so a change can take that long
to arrive.

## Hardware

- ESP32-C3 SuperMini (4 MB flash), USB-C cable **with data lines** (charge-only cables don't work).
- Power: put the board **and your router** on a UPS or power bank. On grid power alone, both go dark
  during an outage, and changes arrive only after power returns.

## 1. One-time tools (macOS)

```sh
uv tool install platformio      # installs pio into ~/.local/bin
~/.local/bin/pio --version
```

On the first build, PlatformIO downloads the ESP32 toolchain (~1 GB, a few minutes).

## 2. Telegram bot

1. In Telegram, open **@BotFather**, send `/newbot`, and copy the token.
2. Decide where messages go:
   - **Private chat**: open your bot and press Start.
   - **Group**: add the bot to the group.
   - **Channel**: add the bot as an admin with **Post messages**.
3. Send any message there, then open `https://api.telegram.org/bot<TOKEN>/getUpdates` and copy
   `chat.id`. Groups and channels have negative IDs, like `-100…`; keep the minus.

## 3. Secrets

```sh
cp include/secrets.h.example include/secrets.h
```

Fill in Wi-Fi (2.4 GHz only), `TG_BOT_TOKEN` and `TG_CHAT_ID`. Git ignores `secrets.h`, so it is
never committed.

## 4. Flash

Plug the board in over USB-C, then:

```sh
~/.local/bin/pio run -e supermini -t upload
~/.local/bin/pio device monitor          # Ctrl+C to quit
```

**If the upload can't find the board or fails to connect:** hold **BOOT**, tap **RESET**, release
**BOOT**, and run the upload again. After flashing, tap **RESET** once to start the new firmware.
To check that macOS sees the board, run `ls /dev/cu.usbmodem*`.

A good boot looks like this:

```
[boot] Odesa outage bot
[boot] group 3.1
[time] waiting for NTP
[boot] online, IP 192.168.1.23
[feed] 200, 1 day(s), mirror 4 хв тому, DTEK 28.11.2026 09:33
[tg] sent: 📅 Графік · Черга 3.1
```

## Troubleshooting

| Log | Cause | Fix |
|---|---|---|
| `[wifi] … status 1` | Network not found | 2.4 GHz only, exact SSID, move closer |
| `[wifi] … status 4` / `6` | Can't log in to Wi-Fi | Password; router in WPA2 mode, not WPA3-only |
| stuck on `[time] waiting for NTP` | Network blocks time servers (NTP, UDP 123) | Try a phone hotspot to confirm |
| `[tg] FAILED`, `HTTP 400` | Wrong chat ID | Check `chat.id` again, keep the minus |
| `[tg] FAILED`, `HTTP 401` / `403` | Wrong token, or bot not in the chat or not an admin | Check the token; re-add the bot |
| `[feed] error: …` | Mirror down or data incomplete | The board keeps the last good data and retries; you get one warning if it's stale for 4 h |

"Bot has no access to messages" in a group means privacy mode is on. Notifications still work. For
plain `/status` in a group: @BotFather → Bot Settings → Group Privacy → Off, then remove and re-add
the bot.

## Using it

| Action | Result |
|---|---|
| `/status` | Today's and tomorrow's schedule, data age, Wi-Fi signal, free memory |
| `/group 3.1` | Switch subgroup (saved across reboots) |
| BOOT button | Same as `/status` |

Commands are accepted only from `TG_CHAT_ID`, and they don't work in channels: use the button there.

Blue LED: fast blink = no Wi-Fi · slow blink = last download failed · off = OK (short flash on each
new download).

## Settings

In [`include/config.h`](include/config.h); reflash after changing:

| Setting | Default | Meaning |
|---|---|---|
| `DEFAULT_GROUP` | `3.1` | Subgroup used on first boot |
| `FETCH_INTERVAL_MS` | 2 min | How often to check the feed |
| `REMINDER_LEAD_SEC` | 30 min | How early to send the reminder |
| `STALE_WARNING` | 1 | 0 = never send the "data not updated" warning |
| `STALE_AFTER_SEC` | 4 h | Warn once if the mirror stops updating this long |
| `FORWARD_ATTENTION` | 0 | 1 = also forward DTEK's announcement banner |
| `BOOT_MESSAGE` | 0 | 1 = post "bot started" on each boot (≈ "power is back") |

For another region, change `FEED_URL` and `FEED_REGION` (`kyiv`, `kyiv-region`, `dnipro`).

## Tests

The schedule logic (parsing, intervals, Kyiv time incl. DST, change detection, reminders) runs on
the Mac:

```sh
~/.local/bin/pio test -e native
```
