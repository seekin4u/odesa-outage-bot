#include "net.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <stdlib.h>

#include "config.h"
#include "secrets.h"

static void trust(NetworkClientSecure& c) {
  c.useBuiltinCACertBundle();  // Mozilla roots: survives CA changes at GitHub/Telegram
  c.setTimeout(15000);         // ms, socket reads
  c.setHandshakeTimeout(15);   // s, TLS handshake
}

FetchResult fetchFeed(const std::string& group, const std::string& etag, std::string& newEtag, Feed& feed,
                      std::string& err) {
  NetworkClientSecure client;
  trust(client);
  HTTPClient http;
  http.useHTTP10(true);  // no chunked encoding: lets ArduinoJson read the raw stream
  http.setTimeout(20000);
  if (!http.begin(client, FEED_URL)) { err = "http.begin failed"; return FetchResult::Error; }
  const char* headers[] = {"ETag"};
  http.collectHeaders(headers, 1);
  if (!etag.empty()) http.addHeader("If-None-Match", etag.c_str());

  int code = http.GET();
  if (code == HTTP_CODE_NOT_MODIFIED) { http.end(); return FetchResult::NotModified; }
  if (code != HTTP_CODE_OK) {
    err = "HTTP " + std::to_string(code) + " " + http.errorToString(code).c_str();
    http.end();
    return FetchResult::Error;
  }

  JsonDocument filter, doc;
  buildFilter(filter, group);
  DeserializationError je = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  std::string tag = http.header("ETag").c_str();
  http.end();
  if (je) { err = std::string("JSON: ") + je.c_str(); return FetchResult::Error; }

  Feed parsed;
  if (!parseFeed(doc.as<JsonVariantConst>(), FEED_REGION, group, parsed, err)) return FetchResult::Error;
  feed = std::move(parsed);
  newEtag = tag;
  return FetchResult::Ok;
}

static String apiUrl(const char* method) { return String("https://api.telegram.org/bot") + TG_BOT_TOKEN + "/" + method; }

bool tgSend(const std::string& text) {
  JsonDocument body;
  body["chat_id"] = TG_CHAT_ID;
  body["text"] = text.size() > 4000 ? text.substr(0, 4000) + "…" : text;
  body["disable_web_page_preview"] = true;
  String payload;
  serializeJson(body, payload);

  NetworkClientSecure client;
  trust(client);
  HTTPClient http;
  http.setTimeout(20000);
  if (!http.begin(client, apiUrl("sendMessage"))) return false;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(payload);
  if (code != HTTP_CODE_OK) Serial.printf("[tg] sendMessage HTTP %d: %s\n", code, http.getString().c_str());
  http.end();
  return code == HTTP_CODE_OK;
}

bool tgPoll(int64_t& offset, std::vector<TgCommand>& out) {
  NetworkClientSecure client;
  trust(client);
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(20000);
  String url = apiUrl("getUpdates") + "?timeout=0&limit=20&allowed_updates=%5B%22message%22%5D&offset=" +
               String((long long)offset);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[tg] getUpdates HTTP %d\n", code);
    http.end();
    return false;
  }
  JsonDocument filter, doc;
  filter["ok"] = true;
  filter["result"][0]["update_id"] = true;
  filter["result"][0]["message"]["chat"]["id"] = true;
  filter["result"][0]["message"]["text"] = true;
  DeserializationError je = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (je || !(doc["ok"] | false)) return false;

  const long long chat = strtoll(TG_CHAT_ID, nullptr, 10);
  for (JsonObjectConst u : doc["result"].as<JsonArrayConst>()) {
    int64_t id = u["update_id"] | (int64_t)0;
    if (id >= offset) offset = id + 1;
    if ((u["message"]["chat"]["id"] | 0LL) != chat) continue;  // ignore strangers
    const char* t = u["message"]["text"] | "";
    if (*t) out.push_back({t});
  }
  return true;
}
