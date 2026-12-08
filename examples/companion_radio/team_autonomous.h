#pragma once

// TEAM autonomous tracker logic (docs/TEAM.md, T-07).
//
// Pure C++: no Arduino, no clock, no radio. MyMesh gathers the inputs (prefs, GPS, millis())
// and does the sending; everything here can be unit-tested natively (TEAM workspace, tests/firmware).

#include <stddef.h>
#include <stdint.h>

// Companion battery byte for #TEL: (6 mV steps from 2750 mV, minimum 2).
// Note: values above ~4273 mV wrap (TEAM bug B-003); kept as-is until fixed deliberately.
uint8_t teamEncodeCompanionBattery(uint16_t batt_mv);

// Writes the autonomous beacon text "#TEL:<base64 of 11 bytes>" (21 chars) into out.
// Layout: [lat int32 BE x1e7][lon int32 BE x1e7][companion batt][0xFF = autonomous, no phone][fwd status 1].
// Returns the text length, or 0 if out_len is too small (needs 22 incl. the terminator).
size_t teamBuildAutonomousTel(double lat, double lon, uint16_t batt_mv, char* out, size_t out_len);

// Great-circle distance in metres (haversine, earth radius 6371 km).
double teamHaversineMeters(double lat1, double lon1, double lat2, double lon2);

enum class TeamAutoDecision : uint8_t {
  Disabled,         // autonomous mode off
  SerialConnected,  // a phone/app is connected: it does the tracking
  NoFix,            // no valid GPS fix
  Wait,             // neither the interval nor the distance threshold is met yet
  Send,
};

struct TeamAutoInputs {
  bool enabled;
  bool serial_connected;
  bool has_fix;
  uint16_t interval_sec;     // floored to 10 s
  uint16_t min_distance_m;   // 0 = interval only
  uint32_t now_ms;           // millis()
  uint32_t last_sent_at_ms;  // 0 = never sent
  bool has_last_fix;         // a previous beacon position exists
  double last_lat, last_lon;
  double lat, lon;           // current position
};

// Whether to send an autonomous beacon now. Order of checks: enabled, serial, fix, then
// interval elapsed or moved at least min_distance_m since the last beacon.
TeamAutoDecision teamDecideAutonomousSend(const TeamAutoInputs& in);
