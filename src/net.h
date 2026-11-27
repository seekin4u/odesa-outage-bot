// HTTPS: the schedule feed and the Telegram Bot API.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "parse.h"

enum class FetchResult { Ok, NotModified, Error };

// Conditional GET with If-None-Match; parses only the configured group.
FetchResult fetchFeed(const std::string& group, const std::string& etag, std::string& newEtag, Feed& feed,
                      std::string& err);

bool tgSend(const std::string& text);

struct TgCommand {
  std::string text;
};
// Reads pending messages from TG_CHAT_ID only; advances offset past everything it saw.
bool tgPoll(int64_t& offset, std::vector<TgCommand>& out);
