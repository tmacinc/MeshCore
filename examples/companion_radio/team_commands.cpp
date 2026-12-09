#include "team_commands.h"

#include <string.h>

#include "team_forwarding.h"  // TEAM_FORWARD_LIST_MAX
#include "team_protocol.h"    // RESP_CODE_AUTONOMOUS_SETTINGS

template <typename T>
static T teamConstrain(T v, T lo, T hi) {  // same as Arduino's constrain()
  return v < lo ? lo : (v > hi ? hi : v);
}

uint8_t teamCapabilityFlags() {
  return CAPABILITY_FORWARDING | CAPABILITY_AUTONOMOUS;
}

int teamWriteSelfInfoTail(uint8_t* out_frame, int i) {
  out_frame[i++] = 0;  // Null terminator for device name
  // Firmware capability flags - tells app what features this firmware supports
  out_frame[i++] = teamCapabilityFlags();
  return i;
}

TeamCmdResult teamParseSetMaxHops(const uint8_t* frame, size_t len, uint8_t* out_max_hops) {
  if (len < 2) return TeamCmdResult::IllegalArg;  // insufficient data
  const uint8_t max_hops = frame[1];
  if (max_hops > 127) return TeamCmdResult::IllegalArg;  // valid range 0-127
  *out_max_hops = max_hops;
  return TeamCmdResult::Ok;
}

TeamCmdResult teamParseSetForwardList(const uint8_t* frame, size_t len, uint8_t* out_count,
                                      const uint8_t** out_prefixes) {
  if (len < 2) return TeamCmdResult::IllegalArg;
  const uint8_t count = frame[1];
  if (count > TEAM_FORWARD_LIST_MAX) return TeamCmdResult::IllegalArg;
  const size_t needed = 2 + (size_t)count * 6;
  if (len < needed) return TeamCmdResult::IllegalArg;
  *out_count = count;
  *out_prefixes = &frame[2];
  return TeamCmdResult::Ok;
}

void teamClampAutonomousSettings(TeamAutonomousSettings& s) {
  s.enabled = teamConstrain<uint8_t>(s.enabled, 0, 1);
  s.interval_sec = teamConstrain<uint16_t>(s.interval_sec, 10, 3600);
  s.min_distance_m = teamConstrain<uint16_t>(s.min_distance_m, 0, 5000);
}

int teamWriteAutonomousSettings(uint8_t* out_frame, const TeamAutonomousSettings& s) {
  int i = 0;
  out_frame[i++] = RESP_CODE_AUTONOMOUS_SETTINGS;
  out_frame[i++] = s.enabled;
  out_frame[i++] = s.channel_hash;
  memcpy(&out_frame[i], &s.interval_sec, sizeof(s.interval_sec));
  i += sizeof(s.interval_sec);
  memcpy(&out_frame[i], &s.min_distance_m, sizeof(s.min_distance_m));
  i += sizeof(s.min_distance_m);
  return i;
}

TeamCmdResult teamParseSetAutonomousSettings(const uint8_t* frame, size_t len, bool has_gps_unit,
                                             TeamAutonomousSettings* out) {
  if (len < 7) return TeamCmdResult::IllegalArg;
  TeamAutonomousSettings s;
  s.enabled = frame[1];
  s.channel_hash = frame[2];
  memcpy(&s.interval_sec, &frame[3], sizeof(s.interval_sec));
  memcpy(&s.min_distance_m, &frame[5], sizeof(s.min_distance_m));
  teamClampAutonomousSettings(s);

  if (s.enabled && !has_gps_unit) return TeamCmdResult::NoGpsUnit;
  *out = s;
  return TeamCmdResult::Ok;
}

TeamCmdResult teamParseAutonomousAlias(const uint8_t* frame, size_t len, char* out_alias, bool* out_present) {
  const size_t start = 7;  // after [204][enabled][channel][interval u16][distance u16]
  if (len <= start) {
    *out_present = false;
    return TeamCmdResult::Ok;
  }
  size_t n = 0;
  while (start + n < len && frame[start + n] != 0) {
    const uint8_t c = frame[start + n];
    if (c < 0x20 || c == 0x7F) return TeamCmdResult::IllegalArg;
    if (++n > TEAM_AUTONOMOUS_ALIAS_MAX) return TeamCmdResult::IllegalArg;
  }
  memcpy(out_alias, &frame[start], n);
  out_alias[n] = 0;
  *out_present = true;
  return TeamCmdResult::Ok;
}

int teamWriteAutonomousAlias(uint8_t* out_frame, int i, const char* alias) {
  for (size_t n = 0; n < TEAM_AUTONOMOUS_ALIAS_MAX && alias[n] != 0; n++) {
    out_frame[i++] = (uint8_t)alias[n];
  }
  out_frame[i++] = 0;
  return i;
}
