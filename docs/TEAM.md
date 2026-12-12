# MeshCore Team Edition: what TEAM changes, and why

This is the **maintenance catalogue** for the Team Edition firmware. It lists every change TEAM makes on top of
upstream MeshCore, what each one does, what the MeshCore TEAM app relies on, how it is tested, and its known
issues. For the user-facing feature overview, see the *Team Edition* section of the [README](../README.md).

**Rule:** any TEAM fix, feature or upstream update that touches a function below updates its entry (and the
change log at the end) in the same branch. A function missing from this file is at risk of being lost in the
next upstream merge.

---

## 1. Baseline

| | |
|---|---|
| Upstream | [meshcore-dev/MeshCore](https://github.com/meshcore-dev/MeshCore) |
| TEAM is based on | upstream release **`companion-v1.19.0`**, commit `a2921870` (merged on `chore/upstream-v1-19-0`; previously `companion-v1.18.0`, `81dbae59`) |
| `stock` branch | points exactly at that upstream commit, and only moves when TEAM takes a new upstream release |
| `dev` / `main` | TEAM integration / TEAM releases |
| TEAM firmware version | `FIRMWARE_VERSION` + `"." TEAM_VERSION` (`MyMesh.h`); currently `v1.19.0.6`. `TEAM_VERSION` is bumped only when `dev` is merged into `main`; see *Versioning* in [RELEASE.md](../RELEASE.md) |
| Release notes | [RELEASE_NOTES.md](../RELEASE_NOTES.md): user-facing changes, under *unreleased* until the next release |

Everything TEAM adds is exactly:

```bash
git diff stock..dev          # all TEAM changes
git log --no-merges stock..dev
```

As of this catalogue (`dev`@`4e3bc757`): 28 files changed, about 1,040 lines added. Most of it is in
`examples/companion_radio/`, then board variants, then a few small `src/helpers` hooks.

---

## 2. TEAM protocol (what the app relies on)

The app ([MeshCore-TEAM](https://github.com/tmacinc/MeshCore-TEAM)) depends on these exact bytes. Changing
any of them breaks deployed apps. The stock companion protocol is in [companion_protocol.md](companion_protocol.md).

All TEAM codes live in [`team_protocol.h`](../examples/companion_radio/team_protocol.h) and use the **200–254**
range, so they never collide with upstream codes (upstream currently uses up to CMD 65 / RESP 28 / PUSH 0x90).
Check this on every upstream update (section 5).

| Code | Name | Frame (app → radio unless noted) | Reply |
|---|---|---|---|
| CMD 200 | `CMD_GET_RADIO_SETTINGS` | reserved: **not handled** by the firmware, not sent by the app | ERR unsupported |
| CMD 201 | `CMD_SET_MAX_HOPS` | `[201][max_hops 0–127]` | OK, or ERR 6 (illegal arg) if > 127 or missing |
| CMD 202 | `CMD_SET_FORWARD_LIST` | `[202][count ≤ 20][6-byte key prefix × count]` | OK, or ERR 6 |
| CMD 203 | `CMD_GET_AUTONOMOUS_SETTINGS` | `[203]` | RESP 200 |
| CMD 204 | `CMD_SET_AUTONOMOUS_SETTINGS` | `[204][enabled][channel hash][interval s u16 LE][min distance m u16 LE]` (≥ 7 bytes), then optionally the tracker alias: UTF-8 up to `0x00` or the frame end, ≤ 24 bytes, no control characters. 7 bytes = alias unchanged; `[7 bytes][0x00]` = blank (T-15) | OK, or ERR 6 if enabling without a GPS unit or the alias is invalid (nothing saved) |
| RESP 200 | `RESP_CODE_AUTONOMOUS_SETTINGS` | radio → app: `[200][enabled][channel hash][interval u16 LE][min distance u16 LE][alias][0x00]`. The alias and `0x00` are always sent (T-15), so a 7-byte reply means older firmware | |
| SELF_INFO tail | capability byte | radio → app: after the node name, a NUL then **`0x03`** (`0x01` forwarding \| `0x02` autonomous). Stock firmware sends no byte here, which the app reads as stock. | |
| `#TEL:` | autonomous beacon | channel text, see T-07 | |
| `#CAP:` | tracker capability | channel text `#CAP:2:<flags>:<key prefix 12 hex>:-:<alias>`, see T-15 | |
| `#CAP:R:` | advert request | channel text `#CAP:R:<key prefix or ->:<radio name>`, answered by a tracker, see T-15 | flood advert + `#CAP:` |

---

## 3. Function catalogue

Each entry: **what** · **where** · **history** · **app dependency** · **tests** · **known issues** · **merge watch**
(what to check after an upstream merge).

Tests marked *planned* will be added as the logic moves into small `team_*` files tested natively
(decision D-031 in the TEAM workspace).

### T-01 · Protocol constants and firmware version
- **What:** keeps all TEAM command and response codes in one header outside `MyMesh.cpp`, and adds a TEAM build number to the firmware version shown to users and to the app.
- **Where:** `examples/companion_radio/team_protocol.h`; `MyMesh.h` (`TEAM_VERSION`, `TEAM_FIRMWARE_VERSION`); `MyMesh.cpp` includes `team_protocol.h`.
- **History:** codes moved into the 200+ range in `3cbda5aa` ("more overhead to avoid conflicts with stock updates"). Build-number bumps in `15884c13`, `540972e5`, `988730af`.
- **App dependency:** every code in section 2.
- **Tests:** `test_team_commands` `TeamProtocol.CodesTheAppUses` pins the code values. A check that no TEAM code collides with an upstream `CMD_`/`RESP_CODE_`/`PUSH_CODE_` value is still *planned*, as part of the upstream-update procedure.
- **Known issues:** CMD 200 is defined but unused on both sides. The README states `v1.17.1.5`, while `TEAM_VERSION` is `"6"`.
- **Merge watch:** upstream adding codes ≥ 200; `FIRMWARE_VERSION` bump (take upstream's value; the TEAM suffix keeps counting across upstream releases, e.g. `v1.17.1.6` → `v1.18.0.6`).

### T-02 · Capability flags in SELF_INFO
- **What:** at the end of `RESP_CODE_SELF_INFO`, after a NUL terminator for the node name, the radio sends one capability byte. The app uses it to detect TEAM firmware and to show or hide TEAM-only features.
- **Where:**
  - [`team_commands.h/.cpp`](../examples/companion_radio/team_commands.h) holds `CAPABILITY_FORWARDING 0x01`, `CAPABILITY_AUTONOMOUS 0x02`, `teamCapabilityFlags()` and `teamWriteSelfInfoTail()`.
  - `MyMesh.cpp` `handleCmdFrame` (CMD_APP_START) calls the tail writer after the node name.
- **History:** `aa2d5900` ("firmware type bit"). Moved into `team_commands.*` with no behaviour change (D-037).
- **App dependency:** `SelfInfoResponse.capabilities` / `isCustomFirmware` / `supportsForwarding` / `supportsAutonomous`.
- **Tests:**
  - **Firmware:** `test_team_commands` `TeamSelfInfo` (the NUL then `0x03`).
  - **App side:** `ble_responses_test.dart`.
- **Known issues:** always reports `0x03`, even on boards without GPS (TEAM workspace bug B-014).
- **Merge watch:** upstream appending fields to SELF_INFO after the name. That would move the capability byte, and the app would misread it.

### T-03 · Smart forwarding: hop limit (CMD 201)
- **What:** lets the app turn forwarding on for a companion radio and cap how many hops a flooded packet may have taken (`flood_max`; 0 = off). Unlike stock client repeat, this works on any frequency.
- **Where:**
  - The rules are in [`team_forwarding.h/.cpp`](../examples/companion_radio/team_forwarding.h): `teamDecideForward`, which returns the reason.
  - The wiring is in `MyMesh.cpp`: `allowPacketForward` ticks the policy timers, calls `teamDecideForward` and logs the reason; `handleCmdFrame` handles CMD_SET_MAX_HOPS.
  - The frame checks for CMD_SET_MAX_HOPS are `teamParseSetMaxHops` in `team_commands.*` (tested in `test_team_commands`).
  - `NodePrefs.h` holds `flood_max` (persisted as `repeat.f_max`).
- **Rules:**
  - Stock client repeat (`isRepeatEn()`, set via CMD_SET_RADIO_PARAMS) takes precedence and forwards everything exactly like stock.
  - Otherwise, if `flood_max == 0`, nothing is forwarded.
  - A flood packet whose hop count (`getPathHashCount()`) has reached `flood_max` is not forwarded.
  - The filters in T-04 and T-05 then apply.
- **History:** `8a9ff7fa`, `15890f6c`, `f525da01` (stock-app radio settings), `e1c56caf`.
- **App dependency:** `ForwardingPolicyService` sends `SET_MAX_HOPS` (maxHops 1–4, or 0) for connected radios with `supportsForwarding`.
- **Tests:**
  - Persistence and the default of 0: `test_companion_node_prefs` `TeamCustomFieldsRoundTrip` / `TeamCustomFieldDefaults`.
  - The decision: George `tests/firmware/test/test_team_forwarding`. It covers stock repeat precedence, hard-disabled before off, the flood hop limit (counting hops, not path bytes), and that direct routes are exempt.
- **Merge watch:** `allowPacketForward` and `filterRecvFloodPacket` signatures; how upstream counts hops (`path_len` encoding).

### T-04 · Smart forwarding: own-traffic filter and public channel block
- **What:** under smart forwarding, only this radio's own traffic is relayed:
  - messages on channels the radio holds (channel hash **and** MAC verified with the channel key);
  - DMs, requests, responses and path returns between two contacts on the radio;
  - adverts from contacts on the radio;
  - ACKs, including multipart ACKs, and traces routed through it.

  The public channel is never forwarded.
- **Where:**
  - The rules are in `team_forwarding.cpp`: `teamIsOwnTraffic` and the public-channel check in `teamDecideForward`.
  - The radio state stays in `MyMesh`, which implements `TeamForwardHost`: `teamDecryptGroup` (via `decryptChannelPacket`), `teamIsContact` and `teamContactPrefixByName`.
  - `begin()` stores `_public_channel_hash` from the built-in Public channel.
- **History:** `e1c56caf` ("only forwarding for channels the radio has"). Moved into `team_forwarding.*` with no behaviour change (D-036).
- **App dependency:** indirect. The team's own channel and contacts keep being relayed; other people's traffic doesn't use up the team's airtime.
- **Tests:** `test_team_forwarding`. It covers every payload type with real `mesh::Packet`s and a faked radio, plus the public-channel block for text and data. The channel decryption itself (real keys and MAC) isn't covered natively: the test mocks have no real crypto.
- **Merge watch:** payload type constants, `MACThenDecrypt`, `ChannelDetails`, `lookupContactByPubKey`, `PATH_HASH_SIZE`.

### T-05 · Smart forwarding: whitelist (CMD 202)
- **What:** the app can push up to 20 six-byte contact key prefixes. While the list is active, channel text messages are only forwarded if the sender (matched by the name inside the decrypted message, looked up among contacts) is on the list. Unknown sender names are still forwarded.
  - The list expires 10 minutes after the last update, falling back to hop-limit-only.
  - After 60 minutes without an update, forwarding is hard-disabled until the app sends a new list.
  - An empty list clears the policy.
- **Where:**
  - The logic is in `team_forwarding.h/.cpp`: `TeamForwardList` (`TEAM_FORWARD_LIST_MAX = 20`), `teamForwardListSet`, `teamForwardListTick` (10 and 60 minute timers), `teamForwardListContains`, `teamSenderNameFromGroupText`, and the whitelist step of `teamDecideForward`.
  - The wiring is in `MyMesh.cpp`:
    - `handleCmdFrame` (CMD_SET_FORWARD_LIST: `teamParseSetForwardList` from `team_commands.*`, then `teamForwardListSet`);
    - `updateForwardListPolicyState`, which ticks the timers and logs, called from `loop()` and `allowPacketForward`;
    - `lookupContactPrefixByName`.
- **History:** `15890f6c`. Moved into `team_forwarding.*` with no behaviour change (D-036).
- **App dependency:** `BleCommands.buildSetForwardList`. The app's current V1 strategy always sends an **empty** list (V1 doesn't use whitelisting).
- **Tests:**
  - `test_team_forwarding` covers known senders on and off the list, unresolvable senders let through, channel data not filtered, the empty list, list contents, the expiry and hard-disable timings (including the `millis()` wrap), and sender-name parsing.
  - `test_team_commands` covers the CMD 202 frame checks: 0–20 entries, short frames, and more than 20.
- **Known issues:** the 10- and 60-minute timers only run while a **non-empty** list is active (`forward_list_updated_at` is 0 otherwise). With the app's current V1 strategy (always an empty list) they never start, so the hard-disable can't happen. Once on, it's only cleared by the next CMD 202.
- **Merge watch:** `millis()` wrap-around is handled with unsigned arithmetic; keep it that way.

### T-06 · Autonomous mode settings (CMD 203/204)
- **What:** stores whether the radio runs as a standalone GPS tracker, which channel it beacons on (first byte of the channel hash), the interval (10–3600 s, default 30) and the minimum movement for an early send (0–5000 m, 0 = off). Enabling requires a GPS unit (`sensors.hasGpsUnit()`) and switches GPS on.
- **Where:**
  - The frame and range logic is in `team_commands.*`: `TeamAutonomousSettings`, `teamParseSetAutonomousSettings` (clamps; refuses enabling without GPS), `teamWriteAutonomousSettings` (RESP 200) and `teamClampAutonomousSettings`, which is also used in `begin()`.
  - The wiring is in `MyMesh.cpp`: `handleCmdFrame` (CMD 203/204: dispatch, OK/ERR, saving prefs, turning GPS on) and the constructor defaults.
  - `NodePrefs.h` holds `autonomous_*`, persisted as `auto.en/chan/int/dist/alias`.
  - The tracker alias in CMD 203/204 is part of T-15.
  - `SensorManager.h` has `hasGpsUnit()`; EnvironmentSensorManager returns `gps_detected`.
- **History:** `c266a073`, `71f86c86`, `cfdd48d0`/`d74fefbb` (auto GPS enable). Moved into `team_commands.*` with no behaviour change (D-037).
- **App dependency:** `BleCommands.buildGet/SetAutonomousSettings`, `AutonomousSettingsResponse`. The app allows 0–65535 for interval and distance; the firmware clamps silently (TEAM workspace bug B-013).
- **Tests:**
  - **Persistence and defaults:** `test_companion_node_prefs`.
  - **Command handling:** `test_team_commands`, using the app's exact frame bytes. It covers clamping, the GPS requirement, short frames and the RESP 200 layout.
  - **App side:** `ble_commands_test.dart` / `ble_responses_test.dart`.
- **Merge watch:** `NodePrefs::structure()` keys; `ConfigSerializer`. Upstream already moved prefs to `/prefs.json` once, and the TEAM fields reset a single time on that migration (README, *Preferences Storage*).

### T-07 · Autonomous beacon (`#TEL:`)
- **What:** with autonomous mode on, no phone connected and a valid GPS fix, the radio sends a `#TEL:` group message on the configured channel. It sends when the interval has elapsed, or earlier once it has moved at least the minimum distance (haversine).
- **Payload:** 11 bytes, base64 (padded), after `#TEL:`:
  - lat, then lon, each as int32 big-endian ×1e7;
  - companion battery `(mV−2750)/6+2`, minimum 2 (under 2750 mV is sent as 2);
  - phone battery `0xFF`, the **autonomous sentinel**;
  - forwarding status `1` (no forwarding needed, path 0).

  The sender name is the node name.
- **Where:**
  - The logic is in [`team_autonomous.h/.cpp`](../examples/companion_radio/team_autonomous.h): `teamEncodeCompanionBattery`, `teamBuildAutonomousTel`, `teamHaversineMeters`, `teamDecideAutonomousSend`. It's pure C++ with no Arduino or clock, and is natively tested.
  - The wiring is in `MyMesh.cpp`: `shouldSendAutonomousUpdate` gathers the inputs and logs skip reasons; `runAutonomousMode` sends; `hasValidGpsFix`. Both are called from `loop()`.
- **History:** `7e1cc544`, `61751fa9` (channel hash fix), `c1b249b1`/`361b898b` (fix gating). The logic was moved into `team_autonomous.*` with no behaviour change (D-034).
- **App dependency:** `TelemetryMessage.parse`. The app treats phone byte `0xFF` as `isAutonomousDevice`. The app also exempts these beacons from its own-radio filter (MeshCore-TEAM `8c00617`, B-001).
- **Tests:**
  - **Firmware:** George `tests/firmware/test/test_team_autonomous`, 15 tests. They cover the payload against the same `#TEL:` vectors the app is pinned to, battery steps and limits, haversine, every send-decision rule, the 10 s floor, and the `millis()` wrap.
  - **App side:** `inband_telemetry_test.dart`.
- **Known issues:**
  - The battery byte wraps above 4273 mV, because there's no upper clamp: 4274 mV is sent as 2, 4300 mV as 4 (B-003; pinned as a known bug).
  - ~~An autonomous tracker never advertises and doesn't answer `#CAP:R:`~~ (B-001, firmware part): addressed by T-15 (F-002), which sends a flood advert in answer to `#CAP:R:`.
- **Merge watch:** `sendGroupMessage`, `searchChannelsByHash`, `encode_base64` linkage (base64.hpp is compiled once, by `BaseChatMesh.cpp`; `team_autonomous.cpp` only declares it), `board.getBattMilliVolts()`.

### T-08 · Autonomous mode drops incoming messages
- **What:** in autonomous mode the radio doesn't queue received direct or channel messages for an app, since there's no phone. Forwarding and ACKs happen before this point and are unaffected.
- **Where:** `MyMesh.cpp` start of `queueMessage` and `onChannelMessageRecv`.
- **History:** `71f86c86`.
- **App dependency:** after re-connecting to a tracker, no backlog of messages arrives.
- **Tests:** source guard (George `tests/firmware/guards`): both early returns must be present. The behaviour itself is checked on a device.
- **Known issues:** none. T-15 checks for a `#CAP:R:` naming this radio just **before** the channel-message drop.
- **Merge watch:** both callbacks' signatures and their position relative to ACK handling.

### T-09 · GPS fix tracking
- **What:**
  - `gps_has_fix` follows whether the GPS is on with a current valid location (`_location->isGpsOn() && _location->isValid()`): set in `loop()`, cleared when the fix is lost or GPS stops.
  - The fix is reported to the app as a telemetry switch next to the GPS position.
  - `start_gps()` returns early if GPS is already on (`_location->isGpsOn()`), so connecting a phone (the app re-sends `gps=1`) doesn't re-power and reset an existing fix.
  - `MyMesh::hasValidGpsFix()` gates the autonomous beacon.
- **Where:** `src/helpers/sensors/EnvironmentSensorManager.h/.cpp` (`gps_has_fix`, `start_gps`, `stop_gps`, `loop`, `querySensors`), `MyMesh.cpp` `hasValidGpsFix`.
- **History:** `0a8e31c0`, `361b898b`, `58900ac2` (**re-added after being lost in an upstream merge**), `8ca9884e` (fix kept on connect). Upstream `companion-v1.18.0`: GPS detection at boot (`initBasicGPS`, behind `hasGpsUnit()`) now polls Serial1 for up to ~5 s instead of once after 1 s, for slow cold-start modules; and upstream added its own `isGPSDetected()` (default `false`). TEAM keeps `hasGpsUnit()` alongside it (default: a location provider exists), since the CMD 204 GPS check (T-06) and the source guards use it. Upstream `companion-v1.19.0` moved GPS power into `LocationProvider` (`setGpsOn()`/`isGpsOn()`, an `NmeaGpsDriver` per board) and dropped the RAK branch of `loop()`; its `hasValidFix()` means "a fix was obtained at some point" and stays true after the fix is lost, so `gps_has_fix` follows `isValid()` instead, and TEAM's own `gps_active` flag was replaced by `isGpsOn()`. `setGpsOn(true)` always runs `begin()` + `reset()`, so the early return in `start_gps()` is still needed.
- **App dependency:** the app falls back to phone GPS when the companion reports no fix. Firmware `v1.17.1.6` or later is needed for that (MeshCore-TEAM release notes).
- **Tests:** source guards (George `tests/firmware/guards`) for every item in the merge watch below, plus the `gps_has_fix` member, `hasGpsUnit()` and `hasValidGpsFix()`. Each guard is proven to fail when its line is removed. The behaviour itself is checked on a device.
- **Merge watch:** **high.** This was already lost once in a merge. Check all of: the `gps_has_fix` assignment in `loop()` (it must follow `isValid()`, not `hasValidFix()`), `stop_gps`, the `start_gps` guard, and the `addSwitch` in `querySensors`; and whether upstream's `setGpsOn(true)` starts skipping the re-power when already on.

### T-10 · Name change triggers a hard reset
- **What:** when CMD_SET_ADVERT_NAME actually changes the name, the radio saves and hard-resets so the new BLE advertising name takes effect. On ESP32 it does a 1 ms deep sleep; other boards fall back to `reboot()`.
- **Where:** `MyMesh.cpp` `handleCmdFrame` (CMD_SET_ADVERT_NAME); `src/MeshCore.h` `MainBoard::hardReset()` (default calls `reboot()`); `src/helpers/ESP32Board.h` override.
- **History:** early TEAM work (2026-01/02).
- **App dependency:** the app renames with CMD_SET_ADVERT_NAME, waits 500 ms, then sends CMD_REBOOT itself (`ConnectionViewModel.confirmIdentityName`). The radio has usually already reset by then (it resets 100 ms after saving), so the app's reboot is a fallback.
- **Tests:** source guards (George `tests/firmware/guards`): the name-changed check, the `board.hardReset()` call, the `MainBoard::hardReset()` virtual and the ESP32 override. The reset itself is checked on a device.
- **Merge watch:** `MainBoard` virtuals in `src/MeshCore.h`; upstream changes to CMD_SET_ADVERT_NAME.

### T-11 · Persistence of TEAM settings
- **What:** `flood_max` and the autonomous settings are registered in `NodePrefs::structure()` so they survive reboots (`repeat.f_max`, `auto.{en,chan,int,dist,alias}`). `RepeatPrefs` and the new `AutonomousPrefs` get a parent pointer to reach those fields.
- **Where:** `src/helpers/CompanionNodePrefs.h` (was `examples/companion_radio/NodePrefs.h` before upstream `companion-v1.19.0`). It includes `../../examples/companion_radio/team_protocol.h` by relative path for `TEAM_AUTONOMOUS_ALIAS_MAX`, since no build puts `examples/companion_radio` on the include path.
- **History:** carried through upstream's move to `/prefs.json`, and its move of the file to `src/helpers` in v1.19.0 (storage format unchanged).
- **Tests:** **yes**: George `tests/firmware` `test_team_prefs` (round trip, defaults, and a prefs file from before `companion-v1.18.0`). They moved there from this repo's `test_companion_node_prefs` with the v1.18.0 merge: `NodePrefs` now needs `CommonRadioPrefs.cpp`, which drives the radio, so the repo's native env can't link it (upstream's own prefs test is `#if 0`). The George test stubs its two out-of-line methods. Upstream re-enabled this repo's `test_companion_node_prefs` in v1.19.0; it passes with the TEAM fields.
- **Merge watch:** upstream editing `CompanionNodePrefs.h`, especially un-commenting its own `f_max`; the `structure()` block order (`auto` sits after `comp`, before upstream's `custom`/`wifi`) and the constructor's member list.

### T-12 · On-device UI
- **What:**
  - The splash screen shows "MeshCore" / "Team Edition" / TEAM version / build date instead of the logo and website.
  - In autonomous mode, the home screen shows "AUTONOMOUS" (plus the BLE PIN when unpaired, so it can still be paired to switch the mode off), and message previews and haptics are suppressed.
- **Where:** `src/helpers/ui/companion-new/UITask.cpp`, `src/helpers/ui/companion-orig/UITask.cpp`, and the Heltec MeshPocket v2's own copy `variants/heltec_meshpocket_v2/ui-companion/UITask.cpp`. The preview suppression is the autonomous check at the top of `onMessageRecv` and `onChannelMessageRecv` in each. The TEAM version reaches the splash because companion `main.cpp` passes `TEAM_FIRMWARE_VERSION` to `ui_task.begin()`. `companion-tiny` has no TEAM changes.
- **History:** `d2fb717a`. Upstream `companion-v1.18.0` replaced `newMsg()`/`msgRead()` with `onMessageRecv()`, `onChannelMessageRecv()` and `onQueueSizeChanged()`; the check moved into both message callbacks. Upstream `companion-v1.19.0` moved the UIs to `src/helpers/ui/companion-*`, passes the version, build date and BLE PIN in through `begin()` (the PIN is `_task->getBLEPin()` / `_ble_pin`, no longer `the_mesh.getBLEPin()`), and gave the MeshPocket v2 its own UI. Git applied TEAM's `ui-new` changes to the MeshPocket copy and left `companion-new` without them; they were re-applied to `companion-new` by hand, and kept on the MeshPocket (user, 2026-12-11).
- **Tests:** none (display code; checked on device).
- **Merge watch:** upstream UI refactors (all three files above); after a merge, grep each for `AUTONOMOUS` and `Team Edition`, since git can put TEAM's changes in the wrong copy.

### T-13 · Board and build changes
| Change | Where | Why |
|---|---|---|
| **SEEED XIAO nRF52 GPS tracker** (`Xiao_nrf52_gps_fix` + companion BLE/USB + repeater envs): L76K GPS on D6/D7 with enable on D0, no I²C bus (`NO_I2C_BUS`), user button 30, buzzer 31, hold-to-wake 2 s, custom power tones | `variants/xiao_nrf52/*` | TEAM tracker hardware (`9b55f024`, `c3915c31`) |
| `NO_I2C_BUS` skips the I²C scan / RTC probe (probing a missing bus hangs) | `EnvironmentSensorManager.cpp`, `xiao_nrf52/XiaoNrf52Board.cpp`, `target.cpp` | same |
| `BUTTON_LONG_PRESS_TIME_MS` and buzzer start/stop songs overridable per variant | `src/helpers/ui/companion-orig/Button.h`, `src/helpers/ui/buzzer.h` | same |
| XIAO GPS build creates its GPS as `NmeaGpsDriver gps_driver(Serial1)` + `MicroNMEALocationProvider nmea(gps_driver, &rtc_clock)` (upstream v1.19.0 constructor), and its envs use `src/helpers/ui/companion-orig` | `variants/xiao_nrf52/target.cpp`, `platformio.ini` | same |
| Station G2 / G3 use the 16 MB partition table | `variants/station_g2`, `station_g3_esp32` | Team Edition no longer fits the default 1.25 MB app slot (`d9a993e6`) |
| `ststm32@19.7.1` pinned; `api/itoa.h` included when present | `platformio.ini`, `src/helpers/TxtDataHelpers.cpp` | wio-e5-mini build fix (`a83afdf2`) |
| Heltec T114 `*_companion_radio_ble_debug` env; T-Beam SX1276 `*_ble_debug` env | variant `platformio.ini` | debug builds (`07329414`, `f525da01`, `61751fa9`) |
| `-D ENV_INCLUDE_GPS=1` in `Heltec_t114_without_display_companion_radio_ble` and `_usb` | `variants/heltec_t114/platformio.ini` | without it the screenless T114 never starts its GPS, so it can't be a tracker (George B-025). Same two lines as the user's upstream PR `fix/t114-no-display-gps`; drop this row once upstream ships it |

- **Known issues (noticed, not changed):**
  - `heltec_t114/platformio.ini` turns `MESH_DEBUG=1` on in its regular (non-debug) environments.
  - ~~That file also removes upstream's `Heltec_t114_kiss_modem` environment.~~ Restored with the v1.19.0 merge (kept beside the TEAM debug env).
  - ~~The screenless `Heltec_t114_without_display_companion_radio_ble` leaves out `ENV_INCLUDE_GPS`, so it can't be a tracker.~~ Fixed in TEAM (row below), ahead of upstream (George B-025).
- **Not a TEAM board: LilyGo T3 STM32** (new in upstream v1.19.0). Its companion builds overflow the 224 KB app flash by 3.9 KB (`_usb`) and 7.2 KB (`_usb_ina219`) with TEAM's code, so the Team Edition isn't offered for it, and `.github/workflows/pr-build-check.yml` skips them (George B-029). The other STM32 companion builds fit, with the same 224 KB limit (2026-12-11, v1.19.0.6): wio-e5-mini 98.2 %, wio-e5 92.5 %, Tiny Relay 92.4 %, RAK3x72 92.4 %, Nucleo WL55JC 91.1 %. The upstream-update build checks include `wio-e5-mini_companion_radio_usb`, the tightest.
- **Tests:** build checks in the upstream-update procedure (George UPSTREAM.md §5): one env per platform, `Xiao_nrf52_gps_fix_companion_radio_ble`, `Heltec_t114_companion_radio_ble`, `Tbeam_SX1276_companion_radio_ble` and `wio-e5-mini_companion_radio_usb` (STM32, D-072); plus the fork's GitHub build check.
- **Merge watch:** variant `platformio.ini` files are the most frequent conflict.

### T-14 · Repository housekeeping
- **What and where:**
  - `README.md` *Team Edition* section (user-facing overview).
  - `RELEASE.md` tagging commands.
  - `.gitignore` adds `.*` and `.gradle`.
  - `.specstory/` holds a saved AI chat history from 2026-01-09: about 4,600 lines and the bulk of the diff.
- **Known issues (noticed, not changed):** `.*` in `.gitignore` ignores **every** dot-file and dot-folder for new files, including `.github/`. Files already tracked are unaffected.

### T-15 · Tracker identity: its own `#CAP:` and the `#CAP:R:` answer
- **What:** with autonomous mode on, the radio is a teammate of its own rather than part of the phone that set it up.
  - **Alias:** a tracker name stored on the radio (CMD 204, ≤ 24 bytes) and kept while autonomous is off. Blank means teammates see the radio name. The radio name itself is never changed.
  - **`#CAP:`:** `#CAP:2:<flags>:<first 6 bytes of its key, 12 hex>:-:<alias>` on the autonomous channel, sender = radio name, no app ID (`-`). Flags `0x0F` (custom firmware, forwarding, autonomous capable, autonomous enabled), plus `0x10` while `flood_max > 0`. The forwarding and autonomous-capable bits follow `teamCapabilityFlags()` (T-02).
  - **`#CAP:R:`:** a request on the autonomous channel whose radio name (after the first `": "`, trimmed) equals this radio's name gets a flood advert (default scope, `advert_loc_policy` as for CMD_SEND_SELF_ADVERT) and a `#CAP:`. The key prefix in the request is ignored, as in the app.
  - **When,** copied from the app's `CapabilityPublisher`:
    - change: 20 s after boot (if on), CMD 201 or CMD 204; restarts on each;
    - discovery: 2 min after a new contact; restarts on each;
    - request: 0–3 s random delay; requests within 10 s of a pending or sent reply share it;
    - periodic: hourly ±5 min.

    Everything due at once goes out as one `#CAP:`. A change or discovery `#CAP:` identical to the last one sent (same text, channel, radio name) is skipped; request and periodic always send. Disabling stops everything and forgets the last send.
  - **Phone connected:** nothing is sent. A due discovery, request or periodic is dropped (periodic is rescheduled); a due change goes out after the phone disconnects.
- **Where:**
  - The logic is in [`team_tracker.h/.cpp`](../examples/companion_radio/team_tracker.h): `teamTrackerCapFlags`, `teamBuildTrackerCap`, `teamIsCapRequestFor`, and the schedule (`teamTrackerOnSettingsChanged`, `…OnNewContact`, `…OnRequest`, `…SchedulePeriodic`, `…Tick`, `…ShouldSend`, `…MarkSent`). Pure C++, natively tested.
  - The alias frames are in `team_commands.*`: `teamParseAutonomousAlias`, `teamWriteAutonomousAlias`. `TEAM_AUTONOMOUS_ALIAS_MAX` is in `team_protocol.h`.
  - The wiring is in `MyMesh.cpp`: the constructor, `begin()`, `onDiscoveredContact`, `onChannelMessageRecv` (before the T-08 drop), CMD 201/203/204 in `handleCmdFrame`, and `runTrackerAnnouncements` (called from `loop()`), which sends.
  - `NodePrefs.h` holds `autonomous_alias`, persisted as `auto.alias`.
- **History:** F-002 (TEAM workspace D-039, D-040, D-043, D-044), branch `feat/tracker-identity`.
- **App dependency:** `CapabilityMessage.parse` / `CapabilityRequest.parse` (the strings above are pinned against `CapabilityMessage.encode()`). The app's Tracker sheet sends and reads the alias (F-002 app part). Older apps ignore the alias bytes in RESP 200.
- **Tests:**
  - **Firmware:** George `tests/firmware/test/test_team_tracker`, 20 tests: `#CAP:` text and flags, `#CAP:R:` matching, every trigger, merging, phone-connected rules, duplicate skipping, the `millis()` wrap. `test_team_commands` has 6 alias tests (blank, terminator, UTF-8, limits, the RESP 200 tail). `test_companion_node_prefs` round-trips `auto.alias`.
  - **Wiring:** source guards for every call above, and that the `#CAP:R:` check comes before the T-08 drop.
- **Known issues:** the alias is not checked for valid UTF-8 (the app sends valid UTF-8).
- **Merge watch:** `onChannelMessageRecv` (order relative to the T-08 drop), `onDiscoveredContact`'s `is_new`, `createSelfAdvert` / `sendFloodScoped`, `sendGroupMessage`, `searchChannelsByHash`.

---

## 4. Tests at a glance

| Function | Firmware tests | App-side tests (George workspace) |
|---|---|---|
| T-11 persistence | `tests/firmware` `test_team_prefs` (3, George) | n/a |
| T-01 protocol codes | `tests/firmware` `test_team_commands` | `ble_commands_test.dart` |
| T-02 capability | `tests/firmware` `test_team_commands` | `ble_responses_test.dart` |
| T-06 settings frames | `tests/firmware` `test_team_commands` (20 in all, George) | `ble_commands_test.dart`, `ble_responses_test.dart` |
| T-07 autonomous beacon | `tests/firmware` `test_team_autonomous` (15, George) | `inband_telemetry_test.dart` (same vectors) |
| T-03/T-04/T-05 forwarding | `tests/firmware` `test_team_forwarding` (22, George) | `forwarding_*_test.dart` (app policy) |
| T-15 tracker identity | `tests/firmware` `test_team_tracker` (20, George), alias tests in `test_team_commands`, `test_companion_node_prefs` | `capability_message` (repo), `ble_*_test.dart` (app part of F-002) |
| T-08, T-09, T-10 | `tests/firmware/guards` (source guards: hooks must be present) | n/a |
| Wiring of T-02..T-07, T-15 | `tests/firmware/guards` (MyMesh still calls each `team_*` function) | n/a |

Run the repo's firmware tests with `pio test -e native -e native_kiss_modem`. In the TEAM workspace,
`python scripts/test.py MeshCore` runs those plus the TEAM tests in `tests/firmware`, which compile this
repo's `examples/companion_radio/team_*.cpp`.

Build check used for TEAM changes (one per platform): `Xiao_nrf52_gps_fix_companion_radio_ble`,
`Heltec_t114_companion_radio_ble`, `Tbeam_SX1276_companion_radio_ble`.

---

## 5. Taking a new upstream release

The step-by-step procedure (pick an upstream `companion-vX.Y.Z` tag, move `stock`, merge on a branch, resolve
conflicts, run the tests and builds) is maintained alongside the TEAM workspace tooling. Whatever the tool, after
every upstream merge:

1. Walk every **Merge watch** above and confirm the function still behaves as described.
2. Confirm no upstream `CMD_`/`RESP_CODE_`/`PUSH_CODE_` value collides with section 2.
3. Run the firmware tests and build every TEAM environment in T-13.
4. Update section 1 (baseline) and add a change-log entry here.

---

## 6. Change log

| Date | Change | Commit / branch |
|---|---|---|
| 2026-12-07 | Catalogue created from `stock..dev` (`dev`@`4e3bc757`, base `companion-v1.17.1`) | `docs/team-firmware-changes` |
| 2026-12-07 | T-07 logic moved into `team_autonomous.*` (no behaviour change) with 15 native tests; corrected the low-battery encoding description | `docs/team-firmware-changes` |
| 2026-12-07 | T-03/T-04/T-05 logic moved into `team_forwarding.*` (no behaviour change) with 22 native tests | `docs/team-firmware-changes` |
| 2026-12-07 | TEAM command frames (CMD 201–204, RESP 200, capability byte) moved into `team_commands.*` (no behaviour change) with 13 native tests | `docs/team-firmware-changes` |
| 2026-12-07 | Source guards for the inline hooks (T-08/T-09/T-10) and for MyMesh's calls into `team_*` (no firmware change) | `docs/team-firmware-changes` |
| 2026-12-08 | T-15 tracker identity (F-002): alias in CMD 203/204, the tracker's own `#CAP:` and its `#CAP:R:` answer, with 26 native tests and source guards | `feat/tracker-identity` |
| 2026-12-09 | Upstream `companion-v1.18.0` merged (base `d9296435` → `81dbae59`). Conflicts resolved in MyMesh.cpp (T-04 public channel hash kept), NodePrefs.h (T-11 `auto` block kept next to upstream's `custom`/`wifi`), SensorManager.h / EnvironmentSensorManager.h (TEAM `hasGpsUnit()` kept beside upstream's `isGPSDetected()`), ui-new/UITask.cpp (T-12 check moved into the new message callbacks, also added to `onChannelMessageRecv` in both UI variants; ui-orig's autonomous PIN check uses upstream's `hasConnection()` in place of the removed `_connected`, which git merged silently and only the Xiao build caught). T-11 tests moved to George. Merge watch walked for T-01–T-15; T-01's note corrected (the TEAM suffix keeps counting) | `chore/upstream-v1-18-0` |
| 2026-12-11 | Upstream `companion-v1.19.0` merged (base `81dbae59` → `a2921870`, 301 commits). Conflicts resolved in MyMesh.cpp (upstream's `adc_multiplier` clamp kept beside the T-06 clamp and T-15 tracker start), EnvironmentSensorManager.h/.cpp (T-09 rebuilt on upstream's `LocationProvider::setGpsOn()`/`isGpsOn()`: `gps_has_fix` follows `isValid()` because `hasValidFix()` now keeps the last fix, `start_gps` guard on `isGpsOn()`, `gps_active` dropped), both UITask.cpp (T-12: upstream moved the UIs to `src/helpers/ui/companion-*` and passes the version through `begin()`; `main.cpp` passes `TEAM_FIRMWARE_VERSION`; TEAM's ui-new changes, which git had put in the MeshPocket v2 copy, re-applied to `companion-new` and kept on the MeshPocket; PIN via `_task->getBLEPin()`/`_ble_pin`), heltec_t114/platformio.ini (TEAM debug env moved to the new UI paths, upstream's `kiss_modem` env kept). Merged without conflict but fixed: `CompanionNodePrefs.h` (was NodePrefs.h) includes `team_protocol.h` by relative path; XIAO GPS envs use `companion-orig`, and its `target.cpp` the new `NmeaGpsDriver` constructor (only the XIAO build caught it). Source guard T-09 updated for the new code shape. Merge watch walked for T-01–T-15; app frames (SELF_INFO, DEVICE_INFO, contacts) byte-identical to stock | `chore/upstream-v1-19-0` |
| 2026-12-11 | LilyGo T3 STM32 (new in v1.19.0) declared not a TEAM board: its two companion builds overflow flash by 3.9 / 7.2 KB with TEAM's code, so the fork's build check skips them. The other STM32 companion builds measured (all fit; wio-e5-mini tightest at 98.2 %), and wio-e5-mini added to the upstream-update build checks (George B-029, D-072) | `fix/ci-skip-t3-stm32-companion` |
| 2026-12-11 | T-13: screenless T114 companion builds (`_ble`, `_usb`) get `ENV_INCLUDE_GPS=1`, so they can use their GPS and be trackers (George B-025); the same change is offered upstream as a PR | `fix/t114-no-display-gps-team` |
