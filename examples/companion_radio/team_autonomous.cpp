#include "team_autonomous.h"

#include <math.h>
#include <stdio.h>

// Forward declarations from base64.hpp (included by BaseChatMesh.cpp) to avoid duplicate symbol errors
unsigned int encode_base64(const unsigned char* input, unsigned int input_length, unsigned char* output);

static const double TEAM_DEG_TO_RAD = 0.017453292519943295769236907684886;  // same as Arduino's DEG_TO_RAD

uint8_t teamEncodeCompanionBattery(uint16_t batt_mv) {
  uint8_t batt_enc = (batt_mv < 2750) ? 1 : (uint8_t)(((batt_mv - 2750) / 6) + 2);
  if (batt_enc < 2) batt_enc = 2;
  return batt_enc;
}

size_t teamBuildAutonomousTel(double lat, double lon, uint16_t batt_mv, char* out, size_t out_len) {
  if (!out || out_len < 22) return 0;  // "#TEL:" (5) + 16 chars base64 + null

  uint8_t raw[11];
  int32_t lat_int = (int32_t)(lat * 1e7);
  int32_t lon_int = (int32_t)(lon * 1e7);
  raw[0] = (lat_int >> 24) & 0xFF;
  raw[1] = (lat_int >> 16) & 0xFF;
  raw[2] = (lat_int >>  8) & 0xFF;
  raw[3] =  lat_int        & 0xFF;
  raw[4] = (lon_int >> 24) & 0xFF;
  raw[5] = (lon_int >> 16) & 0xFF;
  raw[6] = (lon_int >>  8) & 0xFF;
  raw[7] =  lon_int        & 0xFF;
  raw[8]  = teamEncodeCompanionBattery(batt_mv);  // companion battery (encoded)
  raw[9]  = 0xFF;  // phone battery: 0xFF = autonomous sentinel (no phone attached)
  raw[10] = 1;     // fwdStatus: no forwarding needed, path=0 -> ((0<<1)|0)+1 = 1

  unsigned char b64[17];  // encode_base64_length(11)=16 + null
  encode_base64(raw, 11, b64);

  int n = snprintf(out, out_len, "#TEL:%s", b64);
  return n > 0 ? (size_t)n : 0;
}

double teamHaversineMeters(double lat1, double lon1, double lat2, double lon2) {
  const double dLat = (lat2 - lat1) * TEAM_DEG_TO_RAD;
  const double dLon = (lon2 - lon1) * TEAM_DEG_TO_RAD;
  const double a = sin(dLat / 2.0) * sin(dLat / 2.0)
                 + cos(lat1 * TEAM_DEG_TO_RAD) * cos(lat2 * TEAM_DEG_TO_RAD)
                 * sin(dLon / 2.0) * sin(dLon / 2.0);
  const double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
  return 6371000.0 * c;
}

TeamAutoDecision teamDecideAutonomousSend(const TeamAutoInputs& in) {
  if (!in.enabled) return TeamAutoDecision::Disabled;
  if (in.serial_connected) return TeamAutoDecision::SerialConnected;
  if (!in.has_fix) return TeamAutoDecision::NoFix;

  uint32_t interval_ms = (uint32_t)in.interval_sec * 1000UL;
  if (interval_ms < 10000UL) interval_ms = 10000UL;
  const bool interval_elapsed =
      (in.last_sent_at_ms == 0 || (uint32_t)(in.now_ms - in.last_sent_at_ms) >= interval_ms);

  // No distance requirement or no previous fix: interval only
  if (in.min_distance_m == 0 || !in.has_last_fix) {
    return interval_elapsed ? TeamAutoDecision::Send : TeamAutoDecision::Wait;
  }

  // Moved enough: send now. Otherwise send anyway once the interval has elapsed.
  if (teamHaversineMeters(in.last_lat, in.last_lon, in.lat, in.lon) >= in.min_distance_m) {
    return TeamAutoDecision::Send;
  }
  return interval_elapsed ? TeamAutoDecision::Send : TeamAutoDecision::Wait;
}
