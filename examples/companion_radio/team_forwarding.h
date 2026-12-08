#pragma once

// TEAM smart forwarding (docs/TEAM.md, T-03 hop limit, T-04 own-traffic filter + public channel block,
// T-05 whitelist).
//
// Uses mesh::Packet for types only. Everything that needs the radio's state (channel keys, contacts)
// goes through TeamForwardHost, which MyMesh implements, so the rules can be unit-tested natively
// (TEAM workspace, tests/firmware).

#include <stddef.h>
#include <stdint.h>

#include <Packet.h>

static const uint8_t TEAM_FORWARD_LIST_MAX = 20;

// What the forwarding rules need from the radio.
class TeamForwardHost {
public:
  virtual ~TeamForwardHost() {}
  // Group packet: decrypt with a channel on this radio (channel hash and MAC verified).
  // Writes up to MAX_PACKET_PAYLOAD bytes; returns the length, or 0 if no channel here matches.
  virtual int teamDecryptGroup(const mesh::Packet* packet, uint8_t* data) = 0;
  // True if a contact on this radio starts with these key bytes.
  virtual bool teamIsContact(const uint8_t* key_prefix, int len) = 0;
  // Key prefix of the contact with exactly this name; false if none.
  virtual bool teamContactPrefixByName(const char* name, uint8_t out_prefix[6]) = 0;
};

// Whitelist pushed by the app (CMD_SET_FORWARD_LIST).
struct TeamForwardList {
  uint8_t entries[TEAM_FORWARD_LIST_MAX][6];
  uint8_t count;
  uint32_t updated_at_ms;  // 0 = no whitelist policy active (timers don't run)
  bool hard_disabled;      // set after 60 min without an update
};

void teamForwardListClear(TeamForwardList& list);

// Applies a new list (count <= TEAM_FORWARD_LIST_MAX, prefixes = count * 6 bytes). An empty list
// clears the policy. Always re-enables forwarding.
void teamForwardListSet(TeamForwardList& list, uint8_t count, const uint8_t* prefixes, uint32_t now_ms);

enum TeamForwardTickEvents : uint8_t {
  TEAM_FWD_LIST_EXPIRED = 0x01,        // 10 min: whitelist dropped, hop limit only
  TEAM_FWD_HARD_DISABLED = 0x02,       // 60 min: forwarding off until the app refreshes the policy
};

// Ages the policy; returns the TeamForwardTickEvents that happened on this call.
uint8_t teamForwardListTick(TeamForwardList& list, uint32_t now_ms);

bool teamForwardListContains(const TeamForwardList& list, const uint8_t* prefix6);

// Sender name from decrypted group text: [timestamp 4][txt_type 1]"Name: message".
// True only if a non-empty name followed by ':' was found.
bool teamSenderNameFromGroupText(const uint8_t* data, int len, char* sender_name, size_t max_len);

// T-04: is this packet this radio's own traffic (its channels / contacts)?
bool teamIsOwnTraffic(const mesh::Packet* packet, TeamForwardHost& host);

struct TeamForwardSettings {
  bool repeat_enabled;          // stock client repeat (CMD_SET_RADIO_PARAMS)
  uint8_t flood_max;            // CMD_SET_MAX_HOPS; 0 = smart forwarding off
  uint8_t public_channel_hash;  // first byte of the built-in Public channel's hash
};

enum class TeamFwdDecision : uint8_t {
  StockRepeat,     // stock client repeat: forward everything, TEAM rules ignored
  HardDisabled,    // stale policy (60 min)
  Off,             // flood_max == 0
  HopLimit,        // flood packet already took flood_max hops
  NotOwnTraffic,   // not this radio's channels/contacts
  PublicChannel,   // public channel is never forwarded
  NotInWhitelist,  // sender resolved to a contact that isn't in the whitelist
  Allowed,
};

inline bool teamForwardAllowed(TeamFwdDecision d) {
  return d == TeamFwdDecision::StockRepeat || d == TeamFwdDecision::Allowed;
}

// The full rule set, in order. Call teamForwardListTick() first.
// If blocked_sender is given and the result is NotInWhitelist, it receives the sender's name (for logs).
TeamFwdDecision teamDecideForward(const mesh::Packet* packet, const TeamForwardSettings& settings,
                                  const TeamForwardList& list, TeamForwardHost& host,
                                  char* blocked_sender = nullptr, size_t blocked_sender_len = 0);
