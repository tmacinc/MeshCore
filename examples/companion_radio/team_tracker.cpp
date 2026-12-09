#include "team_tracker.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "team_commands.h"  // teamCapabilityFlags, CAPABILITY_*

uint8_t teamTrackerCapFlags(bool smart_forwarding_active) {
  const uint8_t fw = teamCapabilityFlags();
  uint8_t flags = TEAM_CAP_CUSTOM_FW | TEAM_CAP_AUTO_ENABLED;
  if (fw & CAPABILITY_FORWARDING) flags |= TEAM_CAP_FORWARDING;
  if (fw & CAPABILITY_AUTONOMOUS) flags |= TEAM_CAP_AUTO_CAPABLE;
  if (smart_forwarding_active) flags |= TEAM_CAP_SMART_FWD_ACTIVE;
  return flags;
}

size_t teamBuildTrackerCap(uint8_t flags, const uint8_t* pub_key, const char* alias, char* out, size_t out_len) {
  const int n = snprintf(out, out_len, "#CAP:2:%02x:%02x%02x%02x%02x%02x%02x:-:%s", flags, pub_key[0],
                         pub_key[1], pub_key[2], pub_key[3], pub_key[4], pub_key[5], alias ? alias : "");
  if (n < 0 || (size_t)n >= out_len) return 0;
  return (size_t)n;
}

// Trimmed span of s (ASCII whitespace, like the app's trim() for these names).
static void teamTrim(const char* s, const char** start, size_t* len) {
  while (*s && isspace((unsigned char)*s)) s++;
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char)s[n - 1])) n--;
  *start = s;
  *len = n;
}

bool teamIsCapRequestFor(const char* text, const char* radio_name) {
  if (!text || !radio_name) return false;
  const char* sep = strstr(text, ": ");  // the app splits at the first ": " (none: the whole text)
  const char* msg = sep ? sep + 2 : text;

  static const char PREFIX[] = "#CAP:R:";
  if (strncmp(msg, PREFIX, sizeof(PREFIX) - 1) != 0) return false;
  const char* colon = strchr(msg + sizeof(PREFIX) - 1, ':');  // after the key prefix field
  if (!colon) return false;

  const char *target, *self;
  size_t target_len, self_len;
  teamTrim(colon + 1, &target, &target_len);
  teamTrim(radio_name, &self, &self_len);
  return target_len > 0 && target_len == self_len && memcmp(target, self, self_len) == 0;
}

static bool teamTimerDue(const TeamTrackerTimer& t, uint32_t now_ms) {
  return t.pending && (int32_t)(now_ms - t.at) >= 0;  // wrap-safe
}

static void teamTimerStart(TeamTrackerTimer& t, uint32_t now_ms, uint32_t delay_ms) {
  t.pending = true;
  t.at = now_ms + delay_ms;
}

void teamTrackerReset(TeamTrackerSchedule& s) {
  memset(&s, 0, sizeof(s));
}

void teamTrackerOnSettingsChanged(TeamTrackerSchedule& s, bool enabled, uint32_t now_ms) {
  if (!enabled) {
    teamTrackerReset(s);
    return;
  }
  s.active = true;
  teamTimerStart(s.change, now_ms, TEAM_TRACKER_CHANGE_DELAY_MS);
}

void teamTrackerOnNewContact(TeamTrackerSchedule& s, uint32_t now_ms) {
  if (!s.active) return;
  teamTimerStart(s.discovery, now_ms, TEAM_TRACKER_DISCOVERY_DELAY_MS);
}

bool teamTrackerOnRequest(TeamTrackerSchedule& s, uint32_t now_ms, uint32_t jitter_ms) {
  if (!s.active) return false;
  if (s.request.pending) return false;
  if (s.has_replied && (uint32_t)(now_ms - s.replied_at) < TEAM_TRACKER_REQUEST_MERGE_MS) return false;
  teamTimerStart(s.request, now_ms, jitter_ms);
  return true;
}

void teamTrackerSchedulePeriodic(TeamTrackerSchedule& s, uint32_t now_ms, int32_t jitter_ms) {
  if (!s.active) return;
  teamTimerStart(s.periodic, now_ms, (uint32_t)((int32_t)TEAM_TRACKER_PERIODIC_MS + jitter_ms));
}

TeamTrackerAction teamTrackerTick(TeamTrackerSchedule& s, uint32_t now_ms, bool phone_connected) {
  TeamTrackerAction a = {false, false, false, false};
  if (!s.active) return a;
  const bool can_send = !phone_connected;

  if (teamTimerDue(s.request, now_ms)) {
    s.request.pending = false;
    s.has_replied = true;
    s.replied_at = now_ms;
    if (can_send) a.send_cap = a.force = a.advert = true;
  }
  if (teamTimerDue(s.periodic, now_ms)) {
    s.periodic.pending = false;
    if (can_send) a.send_cap = a.force = true;
  }
  if (teamTimerDue(s.discovery, now_ms)) {
    s.discovery.pending = false;
    if (can_send) a.send_cap = true;
  }
  if (can_send && teamTimerDue(s.change, now_ms)) {  // a change waits for the phone to disconnect
    s.change.pending = false;
    a.send_cap = true;
  }
  a.schedule_periodic = !s.periodic.pending;
  return a;
}

static void teamTrackerSignature(char* out, size_t out_len, const char* cap, uint8_t channel_hash,
                                 const char* radio_name) {
  snprintf(out, out_len, "%02x|%s|%s", channel_hash, radio_name, cap);
}

bool teamTrackerShouldSend(const TeamTrackerSchedule& s, const TeamTrackerAction& a, const char* cap,
                           uint8_t channel_hash, const char* radio_name) {
  if (a.force || !s.has_sent) return true;
  char sig[sizeof(s.last_sent)];
  teamTrackerSignature(sig, sizeof(sig), cap, channel_hash, radio_name);
  return strcmp(sig, s.last_sent) != 0;
}

void teamTrackerMarkSent(TeamTrackerSchedule& s, const char* cap, uint8_t channel_hash, const char* radio_name) {
  teamTrackerSignature(s.last_sent, sizeof(s.last_sent), cap, channel_hash, radio_name);
  s.has_sent = true;
}
