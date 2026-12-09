#pragma once

// TEAM companion protocol frames (docs/TEAM.md T-01/T-02/T-03/T-05/T-06): CMD 201-204, RESP 200 and the
// SELF_INFO capability byte. Pure C++: parsing, validation and frame building only. MyMesh dispatches,
// replies OK/ERR, saves prefs and logs. Unit-tested natively (TEAM workspace, tests/firmware).
// The command/response codes themselves are in team_protocol.h.

#include <stddef.h>
#include <stdint.h>

// Firmware capability flags - sent at the end of RESP_CODE_SELF_INFO
#define CAPABILITY_FORWARDING         0x01  // Supports adaptive forwarding control
#define CAPABILITY_AUTONOMOUS         0x02  // Autonomous tracker mode

enum class TeamCmdResult : uint8_t {
  Ok,
  IllegalArg,  // reply ERR_CODE_ILLEGAL_ARG
  NoGpsUnit,   // enabling autonomous mode without GPS hardware: reply ERR_CODE_ILLEGAL_ARG
};

// Capability byte for SELF_INFO. Always both flags today (TEAM bug B-014: even without GPS).
uint8_t teamCapabilityFlags();

// Appends the TEAM tail of RESP_CODE_SELF_INFO after the node name: NUL terminator, capability byte.
// Returns the new frame length.
int teamWriteSelfInfoTail(uint8_t* out_frame, int i);

// CMD_SET_MAX_HOPS (201): [201][max_hops 0-127]
TeamCmdResult teamParseSetMaxHops(const uint8_t* frame, size_t len, uint8_t* out_max_hops);

// CMD_SET_FORWARD_LIST (202): [202][count <= 20][6-byte prefix * count]. On Ok, *out_prefixes points into frame.
TeamCmdResult teamParseSetForwardList(const uint8_t* frame, size_t len, uint8_t* out_count,
                                      const uint8_t** out_prefixes);

struct TeamAutonomousSettings {
  uint8_t enabled;            // 0/1
  uint8_t channel_hash;       // first byte of the beacon channel's hash
  uint16_t interval_sec;      // 10-3600
  uint16_t min_distance_m;    // 0-5000 (0 = interval only)
};

// Clamps to the valid ranges (enabled 0-1, interval 10-3600 s, distance 0-5000 m). Channel hash unchanged.
void teamClampAutonomousSettings(TeamAutonomousSettings& s);

// RESP_CODE_AUTONOMOUS_SETTINGS (200): [200][enabled][channel_hash][interval u16][min_distance u16].
// Returns the frame length (7).
int teamWriteAutonomousSettings(uint8_t* out_frame, const TeamAutonomousSettings& s);

// CMD_SET_AUTONOMOUS_SETTINGS (204), frame of at least 7 bytes. Values are clamped. Enabling without a GPS
// unit is refused (NoGpsUnit).
TeamCmdResult teamParseSetAutonomousSettings(const uint8_t* frame, size_t len, bool has_gps_unit,
                                             TeamAutonomousSettings* out);

// Tracker alias after the 7 settings bytes of CMD 204 (docs/TEAM.md T-15). A 7-byte frame carries none:
// *out_present = false, the stored alias stays. Otherwise the alias runs to the first 0x00 or the frame end,
// so [7 bytes][0x00] sets it blank. More than TEAM_AUTONOMOUS_ALIAS_MAX bytes, or a control character
// (< 0x20, 0x7F), is IllegalArg. out_alias needs TEAM_AUTONOMOUS_ALIAS_MAX + 1 bytes; untouched on error.
TeamCmdResult teamParseAutonomousAlias(const uint8_t* frame, size_t len, char* out_alias, bool* out_present);

// Appends the alias and a 0x00 to RESP 200 at i (always, so a 7-byte reply means firmware without
// alias support). Returns the new frame length.
int teamWriteAutonomousAlias(uint8_t* out_frame, int i, const char* alias);
