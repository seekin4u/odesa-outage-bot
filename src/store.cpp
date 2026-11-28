#include "store.h"

#include <Preferences.h>
#include <string.h>

#include "config.h"

static constexpr uint32_t kVersion = 1;
static State saved;

void loadState(State& s) {
  Preferences p;
  p.begin("outage", false);  // read-write: creates the namespace on first boot
  bool ok = p.isKey("st") && p.getBytesLength("st") == sizeof(State) && p.getBytes("st", &s, sizeof(State)) == sizeof(State) &&
            s.version == kVersion;
  p.end();
  if (!ok) {
    memset(&s, 0, sizeof s);
    s.version = kVersion;
    strncpy(s.group, DEFAULT_GROUP, sizeof s.group - 1);
  }
  saved = s;
}

void saveState(const State& s) {
  if (!memcmp(&s, &saved, sizeof s)) return;
  Preferences p;
  p.begin("outage", false);
  p.putBytes("st", &s, sizeof s);
  p.end();
  saved = s;
}
