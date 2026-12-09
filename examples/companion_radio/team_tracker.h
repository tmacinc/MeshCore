#pragma once

// TEAM autonomous tracker identity (docs/TEAM.md T-15): the tracker announces itself with its own #CAP:
// and answers a #CAP:R: naming it, the same way the app's CapabilityPublisher does for a phone.
//
// Pure C++: no Arduino, no clock, no radio. MyMesh passes in millis(), random jitter and its state, and does
// the sending; everything here can be unit-tested natively (TEAM workspace, tests/firmware).

#include <stddef.h>
#include <stdint.h>

// #CAP: flag bits (the app's CapabilityMessage)
#define TEAM_CAP_CUSTOM_FW         0x01
#define TEAM_CAP_FORWARDING        0x02
#define TEAM_CAP_AUTO_CAPABLE      0x04
#define TEAM_CAP_AUTO_ENABLED      0x08
#define TEAM_CAP_SMART_FWD_ACTIVE  0x10

// Timings (the app's CapabilityPublisher)
#define TEAM_TRACKER_DISCOVERY_DELAY_MS  120000UL   // after a new contact; restarts on each one
#define TEAM_TRACKER_CHANGE_DELAY_MS      20000UL   // after boot / CMD 201 / CMD 204
#define TEAM_TRACKER_PERIODIC_MS        3600000UL   // hourly...
#define TEAM_TRACKER_PERIODIC_JITTER_MS  300000L    // ...+-5 min
#define TEAM_TRACKER_REQUEST_JITTER_MS     3000UL   // reply to #CAP:R: after 0..3 s
#define TEAM_TRACKER_REQUEST_MERGE_MS     10000UL   // requests within 10 s of a reply share it

#define TEAM_TRACKER_CAP_MAX  64   // "#CAP:2:ff:<12 hex>:-:<24-byte alias>" + NUL fits

// The flags a tracker sends: custom firmware, autonomous enabled, the capability bits of SELF_INFO
// (teamCapabilityFlags), and smart forwarding when flood_max > 0.
uint8_t teamTrackerCapFlags(bool smart_forwarding_active);

// Writes "#CAP:2:<flags 2 hex>:<first 6 bytes of pub_key, 12 hex>:-:<alias>" (lower-case hex, no app ID).
// Returns the text length, or 0 if out_len is too small.
size_t teamBuildTrackerCap(uint8_t flags, const uint8_t* pub_key, const char* alias, char* out, size_t out_len);

// Is this channel text ("Sender: message") a #CAP:R:<prefix|->:<radio name> naming radio_name? Like the app:
// the message starts after the first ": ", the key prefix is ignored, and both names are compared trimmed
// (neither may be empty).
bool teamIsCapRequestFor(const char* text, const char* radio_name);

struct TeamTrackerTimer {
  bool pending;
  uint32_t at;  // millis()
};

struct TeamTrackerSchedule {
  bool active;  // autonomous mode on
  TeamTrackerTimer discovery, change, request, periodic;
  bool has_replied;
  uint32_t replied_at;
  bool has_sent;
  char last_sent[TEAM_TRACKER_CAP_MAX + 40];  // channel, radio name and #CAP: of the last send
};

struct TeamTrackerAction {
  bool send_cap;           // send a #CAP: now
  bool force;              // even if identical to the last one sent (request, periodic)
  bool advert;             // flood advert first (request)
  bool schedule_periodic;  // call teamTrackerSchedulePeriodic with fresh jitter
};

void teamTrackerReset(TeamTrackerSchedule& s);

// Boot, CMD 201 and CMD 204. Enabled: (re)starts the change timer. Disabled: stops everything and forgets
// the last #CAP: sent, so the next enable announces again.
void teamTrackerOnSettingsChanged(TeamTrackerSchedule& s, bool enabled, uint32_t now_ms);

// A contact was added (onDiscoveredContact is_new): restarts the discovery timer.
void teamTrackerOnNewContact(TeamTrackerSchedule& s, uint32_t now_ms);

// A #CAP:R: naming this radio arrived. jitter_ms: 0 .. TEAM_TRACKER_REQUEST_JITTER_MS-1. Returns false when
// merged into a pending or recent (< 10 s) reply, or when inactive.
bool teamTrackerOnRequest(TeamTrackerSchedule& s, uint32_t now_ms, uint32_t jitter_ms);

// jitter_ms: -TEAM_TRACKER_PERIODIC_JITTER_MS .. +TEAM_TRACKER_PERIODIC_JITTER_MS.
void teamTrackerSchedulePeriodic(TeamTrackerSchedule& s, uint32_t now_ms, int32_t jitter_ms);

// What is due now. Everything due at once is merged into one send. While a phone is connected, a due
// discovery, request or periodic is dropped (periodic is rescheduled); a due change waits for the disconnect.
TeamTrackerAction teamTrackerTick(TeamTrackerSchedule& s, uint32_t now_ms, bool phone_connected);

// False for an unforced send identical to the last one sent (same #CAP:, channel and radio name).
bool teamTrackerShouldSend(const TeamTrackerSchedule& s, const TeamTrackerAction& a, const char* cap,
                           uint8_t channel_hash, const char* radio_name);
void teamTrackerMarkSent(TeamTrackerSchedule& s, const char* cap, uint8_t channel_hash, const char* radio_name);
