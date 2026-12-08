#include "team_forwarding.h"

#include <string.h>

void teamForwardListClear(TeamForwardList& list) {
  memset(list.entries, 0, sizeof(list.entries));
  list.count = 0;
  list.updated_at_ms = 0;
  list.hard_disabled = false;
}

void teamForwardListSet(TeamForwardList& list, uint8_t count, const uint8_t* prefixes, uint32_t now_ms) {
  for (uint8_t i = 0; i < count; i++) {
    memcpy(list.entries[i], &prefixes[i * 6], 6);
  }
  for (uint8_t i = count; i < TEAM_FORWARD_LIST_MAX; i++) {
    memset(list.entries[i], 0, 6);
  }
  list.count = count;
  list.hard_disabled = false;
  // Empty list means: no whitelist policy active; rely only on flood_max logic.
  list.updated_at_ms = (count > 0) ? now_ms : 0;
}

uint8_t teamForwardListTick(TeamForwardList& list, uint32_t now_ms) {
  if (list.updated_at_ms == 0) return 0;

  uint8_t events = 0;
  const uint32_t age = now_ms - list.updated_at_ms;

  // 10 min: list expires (fallback to flood_max behavior)
  if (age >= 10UL * 60UL * 1000UL && list.count > 0) {
    list.count = 0;
    memset(list.entries, 0, sizeof(list.entries));
    events |= TEAM_FWD_LIST_EXPIRED;
  }

  // 60 min: disable forwarding entirely until app refreshes policy
  if (age >= 60UL * 60UL * 1000UL && !list.hard_disabled) {
    list.hard_disabled = true;
    events |= TEAM_FWD_HARD_DISABLED;
  }
  return events;
}

bool teamForwardListContains(const TeamForwardList& list, const uint8_t* prefix6) {
  if (!prefix6) return false;
  for (uint8_t i = 0; i < list.count; i++) {
    if (memcmp(list.entries[i], prefix6, 6) == 0) {
      return true;
    }
  }
  return false;
}

bool teamSenderNameFromGroupText(const uint8_t* data, int len, char* sender_name, size_t max_len) {
  if (!data || !sender_name || max_len < 2) return false;
  if (len <= 5) return false;

  const uint8_t* text_data = &data[5];
  size_t text_len = len - 5;
  size_t out_idx = 0;

  for (size_t i = 0; i < text_len && out_idx < max_len - 1; i++) {
    char c = (char)text_data[i];
    if (c == '\0') break;
    if (c == ':') {
      sender_name[out_idx] = 0;
      return out_idx > 0;
    }
    sender_name[out_idx++] = c;
  }

  sender_name[out_idx] = 0;
  return false;
}

// Forwarding scope: only relay traffic that belongs to this radio's channels and contacts.
bool teamIsOwnTraffic(const mesh::Packet* packet, TeamForwardHost& host) {
  switch (packet->getPayloadType()) {
    case PAYLOAD_TYPE_GRP_TXT:
    case PAYLOAD_TYPE_GRP_DATA: {
      // channel must be on this radio (hash and MAC both checked)
      uint8_t data[MAX_PACKET_PAYLOAD];
      return host.teamDecryptGroup(packet, data) > 0;
    }

    case PAYLOAD_TYPE_TXT_MSG:
    case PAYLOAD_TYPE_REQ:
    case PAYLOAD_TYPE_RESPONSE:
    case PAYLOAD_TYPE_PATH:
      // [dest_hash][src_hash][MAC][encrypted...]: both ends must be contacts on this radio
      return packet->payload_len >= 2 &&
             host.teamIsContact(&packet->payload[0], PATH_HASH_SIZE) &&
             host.teamIsContact(&packet->payload[1], PATH_HASH_SIZE);

    case PAYLOAD_TYPE_ADVERT:
      // [pub_key][timestamp][signature][app_data]: advertiser must be a contact on this radio
      return packet->payload_len >= PUB_KEY_SIZE &&
             host.teamIsContact(packet->payload, PUB_KEY_SIZE);

    case PAYLOAD_TYPE_ACK:    // carries no identity; needed so DM delivery is confirmed
    case PAYLOAD_TYPE_TRACE:  // only reaches here when explicitly routed through this radio
      return true;

    case PAYLOAD_TYPE_MULTIPART:
      // [remaining:4|type:4][...]: only multipart ACKs (extra ACK copies sent when multi_acks is on)
      return packet->payload_len > 0 && (packet->payload[0] & 0x0F) == PAYLOAD_TYPE_ACK;

    default:                  // e.g. ANON_REQ (logins to other people's repeaters / rooms)
      return false;
  }
}

TeamFwdDecision teamDecideForward(const mesh::Packet* packet, const TeamForwardSettings& settings,
                                  const TeamForwardList& list, TeamForwardHost& host,
                                  char* blocked_sender, size_t blocked_sender_len) {
  // Stock client repeat behaves exactly as stock: everything is forwarded, TEAM policy ignored.
  if (settings.repeat_enabled) return TeamFwdDecision::StockRepeat;

  if (list.hard_disabled) return TeamFwdDecision::HardDisabled;
  if (settings.flood_max == 0) return TeamFwdDecision::Off;

  // Honor hop limit from app (hop count only; path_len also encodes the path hash size)
  if (packet->isRouteFlood() && packet->getPathHashCount() >= settings.flood_max) {
    return TeamFwdDecision::HopLimit;
  }

  if (!teamIsOwnTraffic(packet, host)) return TeamFwdDecision::NotOwnTraffic;

  const uint8_t payload_type = packet->getPayloadType();
  if (payload_type == PAYLOAD_TYPE_GRP_TXT || payload_type == PAYLOAD_TYPE_GRP_DATA) {
    // Block public channel forwarding to prevent spam
    if (packet->payload_len > 0 && packet->payload[0] == settings.public_channel_hash) {
      return TeamFwdDecision::PublicChannel;
    }

    // If whitelist is active, only forward messages from senders in list (when resolvable).
    if (list.count > 0 && payload_type == PAYLOAD_TYPE_GRP_TXT) {
      uint8_t data[MAX_PACKET_PAYLOAD];
      char sender_name[32];
      uint8_t sender_prefix[6];
      const int len = host.teamDecryptGroup(packet, data);
      if (teamSenderNameFromGroupText(data, len, sender_name, sizeof(sender_name)) &&
          host.teamContactPrefixByName(sender_name, sender_prefix) &&
          !teamForwardListContains(list, sender_prefix)) {
        if (blocked_sender && blocked_sender_len > 0) {
          strncpy(blocked_sender, sender_name, blocked_sender_len - 1);
          blocked_sender[blocked_sender_len - 1] = 0;
        }
        return TeamFwdDecision::NotInWhitelist;
      }
    }
  }

  return TeamFwdDecision::Allowed;
}
