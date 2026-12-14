# Devices

Air conditioners that `mideai` has been run against, and what is known about them. Add a row when you try a unit,
whether it works or not. Failures are as useful as successes.

Status values:

- **Untested**: the unit is known, `mideai` has not been run on it yet.
- **Works**: the features listed under Notes were checked on the real unit.
- **Partial**: runs, but some features are wrong or missing. Say which in Notes.
- **Fails**: does not work. Say how in Notes.

| Brand | Model (indoor / outdoor) | Cooling / heating | Status | Interface | Reported by | Notes |
| ----- | ------------------------ | ----------------- | ------ | --------- | ----------- | ----- |
| Comfee | MSAF5-09HRDN8-QE-IU / MSAF5-09HRDN8-QE-OU | 8800 / 10000 Btu/h | Untested | SMLIGHT SLWF-01 Pro (ESP8266, UART) | [@maiksprenger](https://github.com/maiksprenger) | `authors_comfee_unit`. Traces are being captured from it. R32. Sold by Midea Europe GmbH. |
| Dimstal | SMND-12-QC ECO INF Ultra / SMND-12-QC5 ECO INF Ultra | 12000 / 13000 Btu/h | Partial | SMLIGHT SLWF-01 Pro v2.1 (ESP8266, UART) | [@maiksprenger](https://github.com/maiksprenger) | `authors_first_dimstal_unit`. In daily use since 2026-12-12: the climate entity and follow me from a room sensor work; sensors and actions are not written yet. Traces are being captured from it. Target 16 to 30 C (the capabilities, and set with the remote), and 8 C frost protection. Follow me takes -9.5 to 70 C; colder shows as -9 C, warmer as 70 C. The vertical louver select works, silently (the remote beeps). It lists horizontal swing (0x0215 = 1) and the horizontal louver position (0x000A) and takes and reports both, but its horizontal louvers do not move with either, and the remote has no button for them: disable the horizontal select in Home Assistant, and leave the climate entity's horizontal and both swing modes alone. R32. Imported by Simando GmbH & Co. KG, made by GD Midea Air-Conditioning Equipment. |

Interface is the dongle or board the unit is driven through, for example the UART port with an ESP8266 or ESP32, or a Wi-Fi
module.

## Wanted for testing

Units we would really like traces from, because `mideai` sends something there that none of our units can
check. If you have one, please open an issue.

- A unit with lower louvres (a second, lower horizontal swing) or humidity sensing (a target humidity in dry
  or smart dry mode). They would settle what set state byte 19 should be (C-24 in
  [CONFLICTS.md](CONFLICTS.md)).
- A unit that reminds of the filter (capability 0x0217, `filter_reminder` in the capabilities log), to try
  the `filter_reset` button: does the reminder clear? `mideai` sends set state byte 10 bit 7, as Midea's own
  code does; neither of our units has the capability, so the button is hidden on both. Most of what we built
  from Midea's code and the other projects worked on the first try, so we are hopeful. A unit with a fresh air
  filter would also show whether that filter needs byte 22 as well (C-28).
- A unit with an electric auxiliary heater (capability 0x0219 is 1, `aux_electric_heat` in the capabilities
  log): turn independent aux heat (heater only) on and off with the remote or the app, with `log_frames` on.
  Set state byte 22 bit 3 is independent aux heat to midea-lan and Midea's Lua, and the fresh air filter reset
  to midea-local and the Lua too (C-28): the frames would show which.
- A four-way cassette unit, whose louvres (guide strips) can be set one by one. `mideai` reads their state
  but does not support them yet (C-08).
