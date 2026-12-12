# Release Notes — unreleased

Firmware release notes for the MeshCore Team Edition (companion radio). New entries go under *unreleased*. When
`dev` is merged into `main`, this heading becomes the release version (see *Versioning* in [RELEASE.md](RELEASE.md)).
The maintenance record of every TEAM change is the change log in [docs/TEAM.md](docs/TEAM.md).

## Based on upstream MeshCore v1.19.0
- The Team Edition now builds on upstream MeshCore companion **v1.19.0** (previously v1.17.1, by way of v1.18.0). All Team features carry over unchanged; the firmware version reads `v1.19.0.x`.
- From upstream v1.19.0: reworked GPS handling (a GPS guard against spoofed positions, optional periodic GPS to save power, automatic GPS baud-rate detection), an optional clock and date on the home screen, a custom Bluetooth name, a battery-reading calibration setting, new boards including the Heltec MeshPocket v2, and a KISS modem build for the Heltec T114. See upstream's v1.19.0 release notes for the full list.
- The **LilyGo T3 STM32**, new in upstream v1.19.0, has no Team Edition firmware: the Team features don't fit in its memory. Use upstream MeshCore on it. Other STM32 boards (Wio-E5, RAK3x72 and others) are not affected.
- On the MeshPocket v2 the Team screens work as on the other boards: the Team Edition splash, and in tracker mode the AUTONOMOUS screen with the Bluetooth PIN and no message pop-ups.
- **GPS detection at power-on is more reliable.** The radio now waits up to about 5 seconds for the GPS module to start talking, instead of checking once after 1 second. Slow-starting GPS modules were sometimes missed, so the radio reported "no GPS" and couldn't be set up as a tracker.
- From upstream: support for more boards (including ThinkNode M4/M8 and Muzi Base), Bosch BME/BMP environment sensors found at either I²C address, radio settings such as CAD and the interference threshold now saved across reboots, a time zone setting, and Wi-Fi settings stored on the radio for Wi-Fi builds. See upstream's v1.18.0 release notes for the full list.

## Autonomous trackers
- A radio in autonomous mode now announces itself to the team as its own member, under a **tracker name** stored on the radio, instead of borrowing the name of the phone that set it up. If no tracker name is set, teammates see the radio name. The radio name itself is never changed.
- Teammates can now add a tracker they have never met through a phone: when a teammate's app asks the tracker to identify itself, it replies with a signed advert. Previously a tracker that was set up away from the group couldn't be added at all.
- The tracker repeats its announcement after a settings change, two minutes after it meets someone new, and about once an hour, the same way the app does. It stays silent while a phone is connected to it.
- The tracker name is set from the app's Tracker sheet, which arrives in a coming app update. Older apps keep working with this firmware, and the new app keeps working with older firmware.
- **Heltec T114 without display:** its firmware now uses the GPS, so a screenless T114 with a GPS module can report its position and be set up as a tracker. Before, it reported no GPS and refused tracker mode.
