# Release Notes — unreleased

Firmware release notes for the MeshCore Team Edition (companion radio). New entries go under *unreleased*. When
`dev` is merged into `main`, this heading becomes the release version (see *Versioning* in [RELEASE.md](RELEASE.md)).
The maintenance record of every TEAM change is the change log in [docs/TEAM.md](docs/TEAM.md).

## Autonomous trackers
- A radio in autonomous mode now announces itself to the team as its own member, under a **tracker name** stored on the radio, instead of borrowing the name of the phone that set it up. If no tracker name is set, teammates see the radio name. The radio name itself is never changed.
- Teammates can now add a tracker they have never met through a phone: when a teammate's app asks the tracker to identify itself, it replies with a signed advert. Previously a tracker that was set up away from the group couldn't be added at all.
- The tracker repeats its announcement after a settings change, two minutes after it meets someone new, and about once an hour, the same way the app does. It stays silent while a phone is connected to it.
- The tracker name is set from the app's Tracker sheet, which arrives in a coming app update. Older apps keep working with this firmware, and the new app keeps working with older firmware.
