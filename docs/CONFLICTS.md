# Conflicts

Where the test sources disagree on a frame, both tests are usually kept, and the test says so in a comment
starting with `CONFLICT:` (D-013). Only if we think a test is wrong does it get removed. This is the one list of those disagreements. Each has an id that stays
the same once given, what each source says, the tests involved and the evidence so far.

A conflict is settled by a capture from a real unit, or by a decision made here. The decision is written
under the conflict, by the order of evidence in D-017; a conflict is never deleted, so its id stays valid.

Sources: msmart-ng, midea-lan and node-mideahvac (ported tests), and the community traces
(`community_traces.md`). MideaUART and midea-uart are named where they help, but they are not test
sources.

Status: **open** (undecided), **decided** (a decision, a default or an option, is written down), or
**settled** (a capture has decided it).

## Index

| Id | What | Status |
|---|---|---|
| [C-01](#c-01) | State response: temperature tenths in Fahrenheit | decided: tenths in both, as midea-lan |
| [C-02](#c-02) | State response: low target temperature extension | decided: byte 13 whenever set, as Midea's Lua |
| [C-03](#c-03) | State response: payload length for freeze protection | decided: 23, as midea-lan and Midea's Lua |
| [C-04](#c-04) | Capability `0x0216`: rate select or energy monitoring | decided: energy, as Midea's Lua and app |
| [C-05](#c-05) | Capability sound: by presence or by value | decided: value 1 only, as Midea's app |
| [C-06](#c-06) | Capability and property out silent: which values are on | decided: as Midea's app; 1, 2 or 3, on when not 0 |
| [C-07](#c-07) | Property `0x15`: indoor humidity decoded or not | decided: decode it, as midea-lan |
| [C-08](#c-08) | Property `0x0233`: fresh air or guide strip type | decided: guide strip type, as Midea's Lua and app |
| [C-09](#c-09) | Group 5 byte 8: outdoor fan speed in every layout or only one | settled |
| [C-10](#c-10) | Get state command: data bytes | decided: `41 81 00 ff` and zeros |
| [C-11](#c-11) | Group data query: length and message id | decided: 20 bytes and a message id |
| [C-12](#c-12) | Set state byte 1: control source bit 0x02 | decided: set |
| [C-13](#c-13) | Set state bytes 4 to 6 without timers | decided: flag clear, `7f 7f 00` |
| [C-14](#c-14) | iECO set without a number | decided: the unit's own number, sent back |
| [C-15](#c-15) | Queries: message id or not | decided: by command, none for B5 |
| [C-16](#c-16) | Frame header: protocol version | decided: by command, as the original module |
| [C-17](#c-17) | Frame header: byte 3 | decided: as the original module |
| [C-18](#c-18) | Capabilities query: `b5 01 00` or `b5 01 11` | decided: `b5 01 00` |
| [C-19](#c-19) | Set state byte 22 | decided: 0 |
| [C-20](#c-20) | Electronic id query: header | decided: the original module's frame |
| [C-21](#c-21) | Network status: CRC-8 or not | decided: no CRC-8, as the original module |
| [C-22](#c-22) | Follow me command: `41 23`, `41 21` or `41 81` | decided: set state with the flag, then `41 81` |
| [C-23](#c-23) | State response byte 9 bit 7 during follow me | decided: not decoded, meaning unknown |
| [C-24](#c-24) | Set state byte 19: target humidity bit 7 | decided, untested: as Midea's Lua |
| [C-25](#c-25) | A0 queries: frame type 0xA0 or a 0x03 query | decided: frame type 0xA0, short and long |
| [C-26](#c-26) | Display toggle: byte 1 and the beep | decided: `41 61`, no beep option |
| [C-27](#c-27) | State response: payload length for target humidity | decided: 21, as smart dry and Midea's Lua |
| [C-28](#c-28) | Set state byte 22 bit 3: fresh air filter reset or not | decided: not sent for a filter reset |
| [C-29](#c-29) | Property `0x0032`: is 2 wind off me | decided: yes, as Midea's Lua |
| [C-30](#c-30) | Leaving dry mode: fan speed and the dry flag | decided: fan auto, the dry flag kept |
| [C-31](#c-31) | Set state below 17 C: byte 2 | open |
| [C-32](#c-32) | Replies with CRC-8 00 | decided: accepted after message id 00 |

## Responses

### C-01

**State response: temperature tenths in Fahrenheit.** midea-lan adds the tenths (byte 15) to the indoor
and outdoor temperatures whatever the unit. msmart-ng adds them only in Celsius; in Fahrenheit it rounds to
the half degree when the tenths are 5 or more.

- Tests: `MideaLanStateTest.Temperatures`, `OwnCapturesAuthorsFirstDimstalUnitTest.TemperaturesInFahrenheit`.
- msmart-ng took its rule from MideaUART (2022). Neither says why; no Fahrenheit frame with tenths was found
  in their issues. Midea's 2024 Lua plugin adds the tenths whatever the unit, but to the half degree:
  (byte - 50) / 2 + tenths / 10.
- authors_first_dimstal_unit and authors_comfee_unit, about 520 state frames in Celsius: a byte of x.5 comes with tenths 5 to 9, x.0 with
  0 to 4. So the tenths replace the half degree (20.7 °C, not 20.5 + 0.7), as midea-lan, msmart-ng and
  MideaUART read them in Celsius; the Lua's sum would be wrong.
- authors_first_dimstal_unit, 2026-12-11: with the Fahrenheit bit set for a minute, bytes 11, 12 and 15 were the same as in
  Celsius (indoor 20.5 °C, outdoor 0.6 to 0.8 °C). The temperatures stay Celsius with tenths; the bit only
  changes the display. MideaUART's rule would drop the tenths in Fahrenheit.
- Decided: the whole degree and the tenths in both units, as midea-lan.

### C-02

**State response: low target temperature extension.** Byte 13's low 5 bits are an alternative target,
minus 12. midea-lan uses it only when the standard target is 17 or 17.5; msmart-ng whenever it is not 0.

- Tests: `MideaLanLowTemperatureTest` (the 18.0 case, and `LuaRangeBelowThirteen`),
  `MideaLanDeviceAcTest.Model220F4047StandardDecoding`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.FrostProtection`.
- Midea's 2024 Lua plugin uses byte 13 whenever it is not 0: values 1 to 25 are 13 to 37 C, 26 to 31 are
  7 to 12 C. msmart-ng's code notes that range as a TODO. It sends set state byte 18 the same way: the target
  minus 12 from 13 C up, the target plus 19 below (its app never sends below 10 C, C-31).
- authors_first_dimstal_unit, 2026-12-15, in heat: set state byte 18 = 26, 27, 28 or 31 (byte 2 temperature bits
  0) set it to 30 C, its maximum; 25 (37 C) did too, and 1 (13 C) or 0 set it to 16 C, its minimum. So it reads
  byte 18 as the value plus 12 throughout (38 to 43 C for 26 to 31), not as the Lua's 7 to 12 C, and a target
  below 13 C sent either way made it heat at full power. Since
  [#3](https://github.com/maiksprenger/mideai/pull/3), `mideai` clamps set state targets to 13 to 37.5 C, which
  every reading agrees on (`OwnCapturesAuthorsFirstDimstalUnitTest.SetStateByte18`). The state response still
  reads 26 to 31 as the Lua does; no unit was seen to report them.
- authors_first_dimstal_unit and authors_comfee_unit, about 460 state frames, and every state frame in our tests but the one
  below: byte 13 always agrees with byte 2, or is 0. 16 C comes as byte 2 = 17, byte 13 = 4. The 18.0 case, where they disagree,
  is made up for midea-lan's test; no unit was seen to send it.
- authors_first_dimstal_unit, 2026-12-11: frost protection (8 C heating, switched on with the remote below 16 C) leaves the
  target bytes at 16 C and sets byte 21 bit 0x80 (C-03). So the 7 to 12 C range is not how this unit
  reports it; it may be other models'.
- A real capture where they disagree: model 220F4047, subtype 8
  ([midea_ac_lan#998](https://github.com/wuwentao/midea_ac_lan/issues/998),
  `MideaLanDeviceAcTest.Model220F4047StandardDecoding`) sends byte 2 = 16.5 C and byte 13 = 23.5 C. Its indoor
  and outdoor temperatures are encoded in a way of its own too (midea-lan decodes them per model), so it does not
  show which byte the target is in.
- A Bosch Climate 7000i ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) reports 16 C the same way,
  byte 2 = 17 and byte 13 = 4 (`CommunityTracesBoschG103Test.SetStateSixteen`).
- Decided: Midea's Lua. The made-up case now expects 16.0, as msmart-ng and the Lua read it.

### C-03

**State response: payload length for freeze protection** (byte 21 bit 7). msmart-ng reads it once the
payload has 22 bytes, midea-lan once it has 23 (24 counting the CRC-8, as midea-lan does).

- Tests: `MideaLanStateTailTest`, `OwnCapturesAuthorsFirstDimstalUnitTest.FrostProtection`.
- Midea's 2024 Lua plugin reads byte 21 bit 0x80 as "8度制热", 8 C heating, once the data has 23 bytes.
- The payload ends with the message id, which counts up with every frame. In a 22-byte payload byte 21 is
  that id, and an id of 0x80 or more would read as frost protection on.
- authors_first_dimstal_unit, 2026-12-11: frost protection switched on and off with the remote sets and clears byte 21 bit
  0x80, in 24-byte payloads.
- Decided: 23, as midea-lan and the Lua.

### C-04

**Capability `0x0216`.** midea-lan reads it as a count of rate select levels; msmart-ng as energy
monitoring (`energy_stats` for 2 to 5, `energy_setting` for 3 and 5).

- Tests: `OwnCapturesAuthorsComfeeUnitTest.Capabilities`, `OwnCapturesAuthorsComfeeUnitTest.GroupFourEnergy`.
  midea-lan's `test_message_query_b5_electricity_reports_rate_level_count` is not taken.
- Midea's 2024 Lua reads `0x0216` as `b5_electricity` and rate select from its own id, `0x0048`
  (`b5_rate_select`). Midea's app plugins name it "QUERYB5ELECTRICITY" and show energy monitoring for 2 to 5
  (`isHaveElectricity`), as msmart-ng's `energy_stats`. They do not split out `energy_setting` (3 and 5) or
  `energy_bcd` (2 and 3); those are msmart-ng's.
- Evidence: our Comfee unit (`authors_comfee_unit`) reports `0x0216 = 1` and still answers group 4 with an energy
  counter that matches the Shelly metering its supply (2587 kWh against 2687 kWh), so 1 does not mean
  "no energy stats" there (`OwnCapturesAuthorsComfeeUnitTest.GroupFourEnergy`). The counter is BCD.
- A Bosch Climate 7000i ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) reports `0x0216 = 0` and
  answers group 4 with a binary energy counter that moves with the energy per mode it reports in properties 0x009C and
  0x009D (`CommunityTracesBoschG103Test.GroupFourEnergy`, `TODO.md`).
- Decided: energy monitoring, as Midea's Lua and app and msmart-ng. midea-lan's raw `electricity` value is
  dropped. The capability does not rule out energy readings: the device layer should try group 4 even when
  it says no (see `TODO.md`).

### C-05

**Capability sound.** midea-lan supports it when the entry is there; msmart-ng only for the value 1.

- Tests: `MideaLanCapabilitiesTest.SoundByPresence`.
- Midea's 2024 Lua plugin passes the value on as `b5_sound`. Midea's app plugins (msmart-ng
  `reference/0xAC`, T0xAC 2.1.240126 Q14 and 3.5.260526 Q11) decide `isHaveB5Sound = value == 1`; they read
  display control as 1, 2 or 100, as we do.
- Four capability frames in our tests have the entry, all with the value 1. authors_first_dimstal_unit and authors_comfee_unit do not
  report it.
- Decided: the value 1 only, as Midea's app and msmart-ng.

### C-06

**Capability and property out silent.** midea-lan keeps the raw value and reads anything but 0 as on;
msmart-ng takes only 3 as on.

- Tests: `MideaLanOutSilentTest`, `MideaLanOutSilentValueTest`, `MideaLanCapabilitiesTest.OutSilentSupported`.
- msmart-ng wrote it for PortaSplit units, with a TODO about three levels. ESPHome's `midea_portasplit` does
  not handle 0x00CD.
- Midea's app plugin (T0xAC 3.5.260526 Q11, `b5_mute`): the capability is 1 indoor unit, 2 outdoor unit, 3
  both ("Super Silent"); to switch on it sends the capability's value; the switch shows on whenever `mute`
  is not 0.
- One capability frame in our tests has the entry, with 3. authors_first_dimstal_unit and authors_comfee_unit do not report it.
- Decided: as Midea's app. Supported for 1, 2 or 3, on is the capability's value, and any value but 0 reads
  as on. msmart-ng's tests (3 on, 0 off) still hold.

### C-07

**Property `0x15`, indoor humidity.** midea-lan decodes it; msmart-ng does not.

- Tests: `MideaLanPropertiesTest.Notification`, `MsmartNgPropertiesTest.Parses`.
- Decided: decode it. msmart-ng's own frame in `MsmartNgPropertiesTest.Parses` carries `0x0015 = 43`, a
  plausible humidity; msmart-ng only leaves it out, it does not read it differently. The value is stored as
  sent, 0 included, as group 5 does: 0 means the unit has no sensor.

### C-08

**Property `0x0233`.** Fresh air in midea-lan, guide strip type in msmart-ng.

- Tests: `MideaLanPropertiesTest.Notification` (the 0x0233 entry), `GuideStripsTest`.
- Midea's 2024 Lua reads `0x0233` as `guide_strip_type`, one byte, in property replies and capabilities.
  Fresh air is `0x004B` (power, fan speed, temperature). Midea's app plugins name it
  `QUERYB5GUIDESTRIPTYPE` and fresh air `FRESHAIR` (`0x004b`); a commented-out line calls `0x0233` a marker
  of one Midea product line. msmart-ng has the guide strip type on the same id.
- Guide strips are the separately driven louvres of four-way cassette units: four on the main unit
  (`0x0230`) and four on a twin's second unit (`0x0231`), one byte each. The app takes 102 as a strip that
  swings and 0 as one that stands still; other values are not known.
- midea-lan and midea-local read `0x0233` as `fresh_air_1`, on when the first byte is 2. No capture or issue
  backs this. In midea-lan's captures, units without guide strips answer the id with no value.
- Decided: as Midea's Lua and app. `0x0233` is not fresh air. Guide strips are not supported: a unit that
  reports them (`0x0230`, `0x0231` or `0x0233` with a value in a property reply, or a byte not 0 in its
  capabilities) sets `State::guide_strips` or `Capabilities::guide_strips`, and the device layer warns.
  A cassette unit would settle it ([devices.md](devices.md#wanted-for-testing)).

### C-09

**Group 5 byte 8.** msmart-ng reads it as the outdoor fan speed in every group 5 layout. midea-lan uses the
diagnostic fields only in one layout: header `c1 21 01 45`, a 21-byte payload (22 with its CRC-8, as
midea-lan counts) and a valid CRC-8.

- Tests: `MideaLanDiagnosticLayoutTest`, `MsmartNgGroupDataTest.Defrost`, `OwnCapturesAuthorsFirstDimstalUnitTest`,
  `OwnCapturesAuthorsFirstDimstalUnitGroupThreeTest`.
- Evidence: every real group 5 frame with data, msmart-ng's included, is in the 21-byte layout. The
  authors_first_dimstal_unit unit (2026-12-10, `own_captures.md`) answers in it too. Switched to heat, its byte 8 went from 0
  to 100 (800 RPM) in one step and stayed there for 12 minutes, while group 3 byte 10 ramped 15, 96, 99 and
  stayed at 99: byte 8 behaves as the target, group 3 byte 10 as the actual speed. Byte 13 counted in 64 s
  steps, as midea-lan's compressor runtime.
- Settled by the capture: midea-lan's model. Byte 8 is `outdoor_fan_target_speed`, read only in the 21-byte
  layout; the actual speed is `outdoor_fan_actual_speed` from group 3. msmart-ng's `outdoor_fan_speed` is
  gone, so no byte feeds two fields. The indoor fan fields follow the same names
  (`indoor_fan_target_speed`, `indoor_fan_actual_speed`). `MsmartNgGroupDataTest.Defrost` checks the target
  in msmart-ng's frames: 0 while defrosting, 776 RPM otherwise. Open: bytes 4 to 14 of this unit's group 5
  reply equal its group 4 reply, so the compressor hours (bytes 14 and 15) are not verified.

### C-23

**State response byte 9 bit 7 during follow me.** The Bosch Climate 7000i set it together with byte 8
bit 7 while follow me was active; the XtremeSave Blue in the hvacshark captures kept it at 0, and so did
authors_first_dimstal_unit (2026-12-10): with the flag and each of the three forms, and with `41 21` alone, without the flag,
as MideaUART sent it to the Bosch. Follow me is read from byte 8 bit 7, which all three units set.

What the sources call it:
- Midea's own app plugin of 2018 (in msmart-ng's `reference/0xAC/0xAC.zip`, `T0xAC/view/js/AC_MSG.js`)
  reads it from the state response as 本机随身感, "this unit's own follow me", next to 随身感 (follow me) in
  byte 8 bit 7. It only reads it; its set state writes byte 8 bit 7 alone. A second parser in the same
  plugin (`T0xAC/core/hardware-driver/ACDriver.js`), marked "old protocol", has the byte 8 flags in byte 9:
  follow me in bit 7, smart eye in bit 6, turbo in bit 5.
- node-mideahvac and midea-uart read it as `selfFeelOwn`, meaning not given; the name is most likely from
  that plugin. msmart-ng has it commented out as `temp_unit`; Midea's 2024 Lua plugins
  (`reference/0xAC/T_0000_AC_*.lua`) read byte 9 bit 7 as the temperature unit only in the unit's A0
  reports, which have another layout, and take it from byte 10 bit 2 in the state response.
- In set state, byte 9 bit 7 is eco (msmart-ng, node-mideahvac). A set state built by copying the state
  response's bytes, as MideaUART does, would ask the Bosch for eco while follow me is active.

- Tests: `CommunityTracesMideaUartPr60Test.FollowMeState` (set, not checked),
  `OwnCapturesAuthorsFirstDimstalUnitTest.FollowMeActive` and `OwnCapturesAuthorsFirstDimstalUnitTest.FollowMeWithoutFlag` (0).
- Decided: not decoded, as its meaning is not known. If it is ever decoded, it must not feed `follow_me`
  or be written back into set state.

### C-29

**Property `0x0032`: is 2 wind off me.** midea-lan reads `0x0032` (wind straight, wind on me) as on only when it
is 1, and `0x0033` (wind avoid, wind off me) as on when it is not 0. It says on purpose that it does not decode a
2 in `0x0032`.

- Tests: `MideaLanPersonCapabilitiesTest.LiveFlags`, `MideaLanPersonCapabilitiesTest.WindOffMeInWindOnMe`.
- Midea's 2024 Lua (`T_0000_AC_00000Q1B_2024013001.lua` in msmart-ng's `reference/0xAC`) reads a 2 in `0x0032`
  as wind avoid on (`yb_wind_avoid`), and 0 as both off; `0x0033`, when it comes, sets wind avoid again, on for 1
  or 2. It writes wind avoid as 2 in `0x0032` for five SN8s (the YB series), as `0x0033` otherwise, and asks
  those units for `0x0032` instead of `0x0033`.
- Decided: as the Lua. A 2 in `0x0032` is wind off me, a later `0x0033` in the same answer has the last word.
  midea-lan's tests pass unchanged: a unit with both ids reports both. Writing wind off me as 2 in `0x0032` needs
  the SN8, which `mideai` does not know; it writes `0x0033`.

## Commands

### C-10

**Get state command: data bytes.** msmart-ng and node-mideahvac send `41 81 00 ff 03 ff 00 02`, zeros
and `03`; midea-lan sends `41 81 00 ff` and zeros.

- Tests: `MsmartNgCommandTest.FramesGetStateCommand`, `MideaLanCommandTest.GetState`,
  `NodeMideahvacCommandTest.GetState`, `OwnCapturesAuthorsFirstDimstalUnitTest.GetStateModuleForm`,
  `OwnCapturesAuthorsComfeeUnitTest.GetStateModuleForm`.
- Midea's own Wi-Fi module sends `41 81 00 ff` and 16 zeros, then the message id and CRC-8, in all 170 of
  its state queries in the captures (channel `wifiBrown`,
  [blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer)).
  Midea's 2024 Lua plugin (msmart-ng `reference/0xAC/T_0000_AC_*_2024013001.lua`, a query with no type)
  builds the same.
- Midea's 2018 plugin (msmart-ng `reference/0xAC/0xAC.zip`, `T0xAC/view/js/AC_MSG.js`) sets bytes 4, 5
  and 7 to `03 ff` and `02`, the form msmart-ng, MideaUART (ESPHome's `midea`) and node-mideahvac send,
  with a `03` in byte 20. msmart-ng names byte 7 the temperature type (indoor 2, outdoor 3) but only ever
  sends indoor.
- Both of our units answer both forms with the same full C0 state (2026-12-11).
- Bosch's own Wi-Fi module for its Midea-built units, the IP-Gateway G10-3, sends msmart-ng's form, `41 81 00 ff 03 ff
  00 02`, 12 zeros, the message id and CRC-8, every 7 s
  ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)).
- Decided: `41 81 00 ff` and 16 zeros, as the original module. `GetStateCommand` has no temperature type.

### C-11

**Group data query: length and message id.** midea-lan and node-mideahvac send `41 21 01 4g 00 01` and
the CRC-8, with no message id. msmart-ng sends 20 bytes, a message id and the CRC-8.

- Tests: `MsmartNgCommandTest.GroupDataPayload`, `MideaLanGroupQueryTest`,
  `MideaLanCommandTest.GetGroupOneExact`, `NodeMideahvacCommandTest.GetPowerUsage`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.QueriesModuleForm`.
- Midea's own Wi-Fi module sends `41 21 01 44` and `41 21 01 45`, 16 zeros, a message id that changes and
  the CRC-8, in all 162 of its group queries ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer)). Midea's 2024 Lua plugin (msmart-ng `reference/0xAC/T_0000_AC_*_2024013001.lua`) builds
  the same for groups 4 and 5, with a random message id.
- Both of our units answer that form, echoing the message id (2026-12-11).
- Decided: 20 bytes, a message id and the CRC-8, as the module.

### C-12

**Set state byte 1: control source bit 0x02.** msmart-ng and node-mideahvac set it; midea-lan does not,
and neither does the wall controller's bus adapter in the hvacshark captures.

- Tests: `MideaLanSetStateTest.Defaults`, `MideaLanSetStateTest.AllFields`, `NodeMideahvacSetStateTest`,
  `CommunityTracesHvacsharkTest.SetStateFollowMeFlag`.
- Midea's own Wi-Fi module sets it: byte 1 is `43` (power, beep, `02`) in 69 of its 71 set state frames,
  `03` and `42` in the others (channel `wifiBrown`, [blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer)).
- Decided: set, as the module.

### C-13

**Set state bytes 4 to 6 without timers.** msmart-ng sends `7f 7f 00`; midea-lan, node-mideahvac and the
hvacshark bus adapter send `00 00 00`.

- Tests: `MideaLanSetStateTest.Defaults`, `MideaLanSetStateTest.AllFields`, `NodeMideahvacSetStateTest`,
  `CommunityTracesHvacsharkTest.SetStateFollowMeFlag`, `OwnCapturesAuthorsFirstDimstalUnitTest.TimerSurvivesSetState`.
- Byte 3 bit 7 is the timer flag. midea-lan sets it with its timers and `7f 7f ff` to cancel them; its code
  says `00 00 00` without the flag clears a timer.
- Midea's own Wi-Fi module sets the flag in every set state, with `7f 7f ff`: no timers. So it cancels a timer
  unless it copies the unit's timers into each set state first (not visible in the captures, which have no
  timers).
- authors_first_dimstal_unit, 2026-12-11: an off timer of 60 minutes set with the flag, then set state without the flag in
  both forms, `7f 7f 00` and `00 00 00`, each changing the target. The unit took the target and kept the
  timer both times. So without the flag the unit ignores bytes 4 to 6, and midea-lan's comment is wrong.
- Decided: the flag is never set and bytes 4 to 6 are `7f 7f 00`, what the unit reports with no timer. A
  timer set with the remote survives, with no need to copy it back. Writing timers is out of scope: Home
  Assistant users automate them there. Timers are read from the state. midea-lan's tests that write timers, by
  set state or by the timer properties, are not kept.

### C-14

**iECO set without a number.** midea-lan sends gear 1; msmart-ng sends the number as given (0).

- Tests: `MideaLanSetPropertiesTest`.
- Decided: the number is not a setting. It names the unit's iECO variant: midea-lan derives it from the
  capability (8 for ECOMaster, 3, or 1) and the unit reports it in property `0x00E3`. A write replaces the whole
  value, so the number is sent back as the unit gave it. The protocol layer sends 1 when it is given as 0
  (midea-lan); the device layer fills it from the unit's last report, else `Capabilities::ieco_number()`, and
  callers only switch iECO on or off. Neither of our units has iECO (no `0x00E3` in their capabilities), so this
  is untested on a real unit.

### C-18

**Capabilities query.** node-mideahvac sends `b5 01 11`; msmart-ng and midea-lan send `b5 01 00`.

- Tests: `NodeMideahvacCommandTest.GetCapabilities`, `MideaLanCommandTest.GetCapabilities`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.QueriesModuleForm`.
- Midea's own Wi-Fi module sends `b5 01 00`, and `b5 01 01 01` for the second page, with no message id
  (C-15). Midea's 2024 Lua plugin (msmart-ng `reference/0xAC/T_0000_AC_*_2024013001.lua`) has both as fixed frames, `aa 0e ac … 03 03 b5 01 00 4d 3d`
  and `aa 0f ac … 03 03 b5 01 01 01 21 66`.
- authors_comfee_unit answered `b5 01 11`, `b5 01 00` and `b5 01 01 00` with the same page (2026-12-10). authors_first_dimstal_unit and
  authors_comfee_unit answered the module's frames (2026-12-11).
- The Bosch G10-3 ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) asks for the second page with `b5 01
  01` and a message id (C-15). So the Midea module's `b5 01 01 01` may be the same, with 01 as its message id.
- Decided: `b5 01 00` and `b5 01 01 01`, as the module.

### C-19

**Set state byte 22.** node-mideahvac always sets 0x80; msmart-ng and midea-lan send 0.

- Tests: `NodeMideahvacSetStateTest`.
- Midea's own Wi-Fi module sends 0 in all 71 of its set state frames.
- The Bosch G10-3 sends 0 in all 36 of its set state frames
  ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)).
- Decided: 0, as the module. Bits 0x01 (comfort mode) and 0x08 (independent aux heat) are midea-lan's.

### C-22

**Follow me command.** Three forms, each with byte 4 = 1 and byte 5 = temperature × 2 + 50:

| Source | Bytes | Accepted by a unit |
|---|---|---|
| msmart-ng | `41 23 00 ff 01 T` (control source bit) | authors_first_dimstal_unit |
| MideaUART at maiksprenger/MideaUART@7e58943 | `41 21 00 ff 01 T` | Bosch Climate 7000i and authors_first_dimstal_unit, on the UART |
| hvacshark: wall controller bus adapter, blaueis-libmidea | `41 81 00 ff 01 T` | XtremeSave Blue (R/T bus and UART), authors_first_dimstal_unit |

- Evidence, how to switch it on and off:
  - [dudanov/MideaUART#60](https://github.com/dudanov/MideaUART/pull/60): `41 21` alone switches follow me
    on, without the set state flag, on authors_first_dimstal_unit (even after a power cycle) and on the Bosch. Without a new
    temperature the unit goes back to its own sensor after about 7 minutes; resent every 60 s it holds.
  - In the same thread, voidpointertonull: the official way is to set the temperature source with set state
    (0x40) first. fabcoded, from the stock Wi-Fi stick and the wall controller: they send set state with the
    follow me flag (byte 8 bit 7), then the temperature. The reply to set state still shows follow me off;
    the temperature turns it on. Set state without the flag ends it within about 1 s. A set state that
    changes the mode, flag still set, comes back with the flag cleared, and the unit uses its own sensor
    again; the stick takes the flag for its next set state from the reply, so follow me stays off.
  - authors_first_dimstal_unit, 2026-12-10 (`own_captures_authors_first_dimstal_unit.cpp`): set state with the flag, then each of the three
    forms. All three turned follow me on within 1.5 s. Set state without the flag ended it within about
    1 s each time, and a mode change to auto with the flag set ended it as fabcoded describes.
- Tests: `MsmartNgCommandTest.FollowMePayloadLayout`, `CommunityTracesMideaUartPr60Test.FollowMeFrame`,
  `CommunityTracesHvacsharkFollowMeQueryTest`, `OwnCapturesAuthorsFirstDimstalUnitTest.FollowMe*`.
- Decided: the official way, as Midea's own devices do it. Set state with the follow me flag, then
  `41 81 00 ff 01 T`: the state query with the temperature, as the wall controller sends it, so the
  temperature and the state poll are one frame. Resend it every 60 s. Set state without the flag switches it
  off. Set state takes the flag from the unit's last state, so a mode change ends follow me as on the stick,
  and the state shows it. All three forms work on authors_first_dimstal_unit, so the others are not a fallback we need.
- When, from fabcoded's analysis of the wall controller
  ([analysis_follow_me_serial.md](https://github.com/fabcoded/blaueis-hvacshark/blob/1f0eb4f3d168bdbd632a9d4c4337d267cff48582/protocols/midea/analysis/analysis_follow_me_serial.md),
  §3.5): the temperature goes out right after each set state with the flag and with each report of the wall
  controller, about every 3 minutes; plain state queries in between, gaps of up to 143 s, did not end follow me.
  The unit's 0xC0 echoes the temperature it uses every cycle, but that is the unit answering, not the
  controller sending.
- Revised 2026-12-11 (the author): the 3 minutes spare the remote's battery and IR LED, which a wire does not
  need. `mideai` sends the temperature right after the flag, on each change the unit can see (half degrees),
  at most every 15 s (`follow_me_min_gap`; a change sooner waits and the latest value goes out), and at least
  every 3 minutes (`follow_me_interval`). It always goes out as the state poll, so it costs no extra frames.
- Also decided: follow me is on whenever the climate entity has an `external_sensor` with a value; the author
  wants it always, so a unit that drops it (a mode change) gets the flag again at once, and every set state
  carries it. A unit that never takes it gets the flag again every `follow_me_interval` only. Without a value
  (the sensor unavailable) it is ended with set state without the flag, so the unit does not run on a stale
  temperature for 7 minutes. Follow me switched on by someone else is left alone while ours is not configured.
  Nothing is sent before the unit has reported its state, since set state is built from it.
- Tested on authors_first_dimstal_unit, 2026-12-12 (own_captures.md). Switched on again from off, follow me
  stayed off until the next retry: set state with the flag only arms it, and the unit dropped it when off.
  So the temperature now follows every set state with the flag, the climate entity's too.
- Range: the byte reaches -25 to 102 C (0xFF is no temperature). authors_first_dimstal_unit uses -9.5 to 70 C as
  sent; above, it shows 70 C, and below, -9.0 C, not -9.5 C (2026-11-24 with the stock firmware, and
  2026-12-12 with mideai, byte by byte at the edges). The same T * 2 + 50 in both, so no off-by-one. `mideai` clamps to -20 to 99 C, leaving room for units that take more, and clamps
  before rounding, so a huge value cannot overflow. NAN and infinity are no temperature: follow me ends, as
  when the sensor is unavailable.

### C-24

**Set state byte 19: target humidity bit 7.** msmart-ng sends the target humidity masked to 7 bits; midea-lan
leaves the byte 0. Midea's own Wi-Fi module sends `9e` in all 71 of its set state frames: bit 7 and 30.

- Tests: none. node-mideahvac's "humidity 40 %" set state case was removed: it checked only its own encoder,
  not a unit.
- Midea's 2024 Lua plugin: bits 0 to 6 are the smart dry target humidity, sent only in dry and smart dry
  mode (30 to 101 %). Bit 7 is `swingLRUnderSwitch`, "this command sets the lower horizontal swing", with
  byte 20 bit 7 as on or off; it is set only when that swing changes. node-mideahvac also calls bit 7 a swing
  bit.
- MideaUART (what ESPHome's `midea` sends), midea-lan and midea-local always send 0. node-mideahvac and
  midea-uart echo the unit's own byte 19. msmart-ng sends the target in every mode, default 40.
- The module's `9e` does not follow the Lua: it is sent in every mode, with byte 20 mostly 00, and on a unit
  with lower louvres it may switch them off. Its own unit reports 00 in bytes 19 and 20 in all 247 state
  replies.
- The Bosch G10-3 sends 00 in bytes 19 and 20 in all 36 of its set state frames, dry mode included
  ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)). Its unit lists target humidity (0x021F = 3) and
  reports 00 there too. In dry mode mideai would send 40 there, its default when the unit reports none.
- authors_first_dimstal_unit does not support a target humidity (capability 0x021F is 0); authors_comfee_unit does not report it. Both
  report 00 in bytes 19 and 20. No unit of ours can show a difference, so this was not tested.
- Decided, untested: as the Lua. The target humidity in dry and smart dry mode only, bit 7 never set, as we
  do not support a lower swing. A unit with lower louvres or humidity sensing would settle it
  ([devices.md](devices.md#wanted-for-testing)).

### C-25

**A0 queries.** midea-lan has two kinds: an appliance info query, frame type 0xA0 with 19 zero bytes, and a
"state report" query, frame type 0x03 with the payload `a0 a7` (short) or `a0` and 19 zeros (long), each with
a message id and CRC-8.

- Tests: `MideaLanApplianceInfoTest.Query`, `FrameTest.ApplianceInfoAsTheOriginalModule`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.ApplianceInfo`. midea-lan's `TestMessageA0Query` is not kept.
- Midea's 2024 Lua plugin (msmart-ng `reference/0xAC/T_0000_AC_*_2024013001.lua`) has `a0_query`, the whole
  frame `aa 0a ac 00 00 00 00 00 03 a0 a7`: frame type 0xA0, no payload, `a7` the frame checksum; and
  `a0_query_long`, frame type 0xA0 with 20 zero bytes. midea-lan's "state report" query reads the Lua's last
  two bytes as a payload.
- Midea's own Wi-Fi module sends exactly the Lua's two frames, as a pair ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer),
  sessions 1, 11 and 12). Its unit answered neither in those sessions.
- authors_first_dimstal_unit, 2026-12-11: the long frame and midea-lan's 19-zero frame get the appliance info (device type
  0xAC, sub type 8); the short frame gets no answer. midea-lan's 0x03 queries get a short frame of type 0x00
  with no state. authors_comfee_unit answers none of them.
- Decided: Midea's two frames, short and long (the default, which authors_first_dimstal_unit answers), as
  `GetApplianceInfoCommand`. midea-lan's 0x03 queries are dropped.

### C-26

**Display toggle, byte 1.** msmart-ng and midea-lan send `41 02 00 ff 02 00 02` and zeros, or `41 42 …` to
beep. Midea's 2024 Lua plugin sends `41 61 …`, also when the buzzer is off; MideaUART sends the same.

- Tests: `MideaLanCommandTest.ToggleDisplay`, `FrameTest.ToggleDisplayAsTheOriginalModule`.
- Midea's own Wi-Fi module sends `41 61 00 ff 02 00 02` and zeros ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer),
  sessions 1 and 12).
- authors_first_dimstal_unit, 2026-12-11: `41 61` switched the display off without a beep, and on again with a beep. With the
  display on, set state beeped with its beep bit and was silent without. With the display off, set state with
  the beep bit was silent: the unit mutes it, as it does for the remote.
- authors_first_dimstal_unit, 2026-12-13, with the unit off: the unit answers `41 61` with its state, still off,
  and the display flag (state byte 14) still on; the display switch stays on, and switching it on again sends
  nothing. Seen by eye: the display goes dark when the unit is switched off, the toggle changes nothing, and
  the display is lit again when the unit is switched on. The unit ignores the toggle while off and does not keep
  it for later; the display flag is the setting, not whether the display is lit. So `mideai` sends no toggle
  while the unit is off, and logs why.
- Decided: `41 61`, with no beep option. The unit decides when to beep.

### C-27

**State response: payload length for target humidity** (byte 19, low 7 bits). We read it once the payload has
20 bytes, as msmart-ng. Byte 19 of a 20-byte payload would be the message id (C-03); smart dry, the same byte,
needs 21.

- Tests: `MideaLanStateTest.TargetHumidityNeedsMessageId`.
- msmart-ng's payload keeps the message id, and it reads byte 19 from 20 bytes and byte 21 from 22: the same
  flaw as in C-03.
- Midea's 2024 Lua plugin reads byte 19 (bit 7 as `swingLRUnderSwitch`) once the data has 21 bytes, as it
  needs one byte past each field it reads. midea-lan reads smart dry, byte 19, from 22 bytes counting the
  CRC-8, so 21 here.
- Decided: 21.

### C-28

**Set state byte 22 bit 3: fresh air filter reset or not.** midea-local sets it with byte 10 bit 7 to reset the
filter (`fresh_filter_reset`). midea-lan reads and writes it as independent aux heat, and node-mideahvac names it
`windBlowing`.

- Tests: `MideaLocalSetStateTest.FilterReset`, `MideaLanSetStateTest.AllFields`.
- Midea's 2024 Lua writes both into it: `fresh_filter_reset` (0x08) and `independent_ptc`. Byte 10 bit 7
  (`common_filter_reset`) is the filter reset in Midea's Lua and midea-local, and node-mideahvac's
  `cleanFanTime`, set when the filter warning is acknowledged.
- Decided: the filter reset sends only byte 10 bit 7. Byte 22 bit 3 stays independent aux heat, as the unit
  reported it. A unit with an electric aux heater would show what byte 22 bit 3 does there, and one with a fresh
  air filter whether it needs byte 22 (docs/devices.md).

### C-30

**Leaving dry mode: fan speed and the dry flag.** On a change of mode, midea-lan clears the dry flag (set state byte
9 bit 2) and, when the unit was in dry mode, sends fan auto (midea-lan `test_set_attribute_mode_change_from_dry`,
from midea-local [#422](https://github.com/midea-lan/midea-local/pull/422)). midea, msmart-ng and Midea's Lua send
both as the unit reported them.

- Tests: `MideaLanDeviceAcClimateTest.ModeChangeFromDry`, `MideaLanDeviceAcClimateTest.DryFlagKept`.
- Evidence: [esphome/issues#6003](https://github.com/esphome/issues/issues/6003): Senville, MDV, Midea, MrCool and
  Inventor units stay in dry mode, with `midea`, when they entered it with a manual fan speed. Users found that
  setting the fan to auto first lets them leave it. Nobody reported that the dry flag matters.
- Midea's 2024 Lua keeps the dry flag through a mode change: it is a function of its own (`dry`), sent as reported.
- Decided: leaving dry or smart dry for another mode sends fan auto, whatever fan the same call asks for (a later
  call sets it). The dry flag stays as the unit reported it, as Midea's Lua: what it does is open (`TODO.md`).

### C-31

**Set state below 17 C: byte 2.** msmart-ng and midea-lan put the target minus 12 in byte 18 and leave the
temperature bits of byte 2 at 0, which a unit that reads only byte 2 takes as 16 C. The Bosch G10-3 puts 17 in
byte 2 (low nibble 1) and 4 in byte 18.

- Tests: `EdgeCasesCommandTest.SetStateTargetOutsideByteTwo`, `MideaLanSetStateTest.LowTemperatureExtension`,
  `CommunityTracesBoschG103Test.SetStateSixteen`.
- Evidence: the G10-3 on a Bosch Climate 7000i ([mideai#11](https://github.com/maiksprenger/mideai/issues/11),
  `04_soll_16`), 16 C in heat: `40 03 81 66 …`, byte 18 `04`. The unit took it and reported 16 C as it always does,
  byte 2 = 17 and byte 13 = 4 (C-02). Every other set state the module sent, one per app action, is ours byte for byte
  (`CommunityTracesBoschG103SetStateTest`).
- The module's form mirrors what units report, and a unit that ignores byte 18 would get 17 C, not 16 C.
  Midea's Lua is not checked yet.
- Open: [#16](https://github.com/maiksprenger/mideai/issues/16), with #3 and the Schlafhaus unit's minimum.

## Framing

### C-15

**Queries: message id or not.** node-mideahvac's queries have no message id: the CRC-8 follows the data
(its set state has one). msmart-ng sends one in every command; midea-lan in most (not in the group data
query, C-11).

- Tests: the `NodeMideahvacCommandTest` queries, `MideaLanCommandTest.GetCapabilities`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.QueriesModuleForm`.
- Midea's own Wi-Fi module and its 2024 Lua plugin put a message id in the `41` queries (state, group data)
  and in the B1 properties query, but none in the B5 capabilities queries: they are fixed frames, the
  CRC-8 right after the data. Both of our units answer the B5 queries without one (2026-12-11).
- The Bosch G10-3 ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) puts a message id in every query, B5
  included: `b5 01 00 01 e5` and `b5 01 01 02 c3`, ids 01 and 02 after mains on, followed by the state query with 03.
  Its unit answered both.
- Decided: by command, as the module. A message id in the `41` and B1 queries; none in B5. The electronic
  id query and the network status have neither a message id nor a CRC-8 (C-20, C-21).

### C-16

**Frame header: protocol version** (byte 8). msmart-ng and midea-uart send 0 in every command.
node-mideahvac sends 3 by default and 0 for get state; the MideaUART trace has 8. midea-lan's and msmart-ng's
captured responses have 2, 3 or 8, which is what the unit sends, not what it needs.

- Tests: `NodeMideahvacCommandTest.GetState`, `CommunityTracesMideaUartPr60Test.FollowMeFrame`.
- Evidence, other sources: midea-lan sends 0 in its first query (0xA0) and then the version the unit put in
  its reply; MideaUART sends 0 until the unit has sent a frame, then the unit's version. midea-uart sends 0
  or 3 depending on the command.
- Evidence, the original Midea module ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer)), to a unit that answers with 2:
  0 for 0x40, 0x41 (state, group data, 0x61) and 0xB1; 3 for 0xB5 and 0xA0; 2 for 0xB0 and the network
  status (0x0D, 0x63); 0 for 0x07 and 0x65 (device type 0xFF). The unit puts 2 in every reply, whatever it was
  sent. Whether the 2s are fixed or the unit's version cannot be told from a unit with version 2.
- Evidence, our units (2026-12-10, `raw_frame`, docs/UART-TESTS.md): capabilities (`b5 01 00`), its second
  page (`b5 01 01 00`) and the state query, each sent with version 0, 2 and 3. authors_first_dimstal_unit (answers with 2) and
  authors_comfee_unit (answers with 3) gave byte-identical replies for every version, apart from live sensor bytes;
  authors_comfee_unit also answered state queries with byte 3 = 0 and with the XOR. So on these units the version
  does not change the reply.
- Evidence, the Bosch G10-3 ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)), to a unit that answers
  with 8: 0 for the state query (`41 81`); 2 for group data (`41 21`) and the network status; 3 for set state (0x40),
  0xB1, 0xB5, 0xA0 and 0x90. Its unit put 8 in every reply. So two original modules differ in all but B5, A0 and the
  network status.
- Decided: as the original module, by command (`header_protocol_version` in `frame.h`): 0 for 0x40, 0x41
  and 0xB1; 3 for 0xB5 and 0xA0; 2 for 0xB0 and the network status; 0 for the electronic id query. Fixed
  values, not the unit's: the module sends 0 and 3 to a unit with version 2, and our units do not mind.
  The global setting `frame_settings()` is gone (D-016).

### C-17

**Frame header: byte 3.** MideaUART sends the frame length XOR the device type (`0x19 ^ 0xAC = 0xB5`);
msmart-ng, midea-lan and node-mideahvac send 0. midea-lan and midea-local have the XOR in their code,
commented out. midea-uart sends 0, and the XOR in its electronic id query.

- Evidence: [blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer) logged an original Midea Wi-Fi module, paired with the Midea
  app, talking to a Midea XtremeSaveBlue over UART (sessions 1, 4 and 6 to 13). The module sends 0 in every
  command and query (0x02, 0x03) and the XOR in its own frames: the electronic id query (0x07), the network
  status (0x0D), its answer to the unit's network status query (0x63) and 0x65. The unit always sends 0.
  Units answer both forms: the module's 0 on that unit, msmart-ng's and midea-lan's 0 over LAN, MideaUART's
  XOR on every ESPHome install, our two units included. So units ignore it.
- The Bosch G10-3 ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) does the same: 0 in its commands and
  queries, the XOR in the network status (`aa 1e ac b2`).
- Decided: as the original module (`header_byte3` in `frame.h`). The `byte3_mode` setting is gone.

- Tests: `CommunityTracesMideaUartPr60Test.FollowMeFrame`.

### C-20

**Electronic id query: header.** node-mideahvac sends `aa 0b ff 00 00 00 00 00 03 07 00 ec`; midea-uart
sends `aa 0b ff f4 00 00 01 00 00 07 00 00`, its last byte a placeholder for the checksum (`fa`) it fills in
before sending.

- Tests: `NodeMideahvacCommandTest.GetElectronicId`, `FrameTest.ElectronicIdAsTheOriginalModule`.
- Evidence: the original Midea Wi-Fi module sends `aa 0b ff f4 00 00 01 00 00 07 00 fa`
  ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer), session 4), midea-uart's frame byte for byte. Byte 3 is the length XOR
  the device type (C-17), byte 6 is 1, the version 0 (C-16).
- Decided: the module's frame. `build_frame` sets byte 6 for this frame type.

### C-21

**Network status: CRC-8 or not.** A node-mideahvac fixture has one, and MideaUART (ESPHome's `midea`)
appends one; node-mideahvac's network status command and midea-uart send none.

- Tests: `NodeMideahvacResponseTest.NetworkStatusFrame`, `NodeMideahvacCommandTest.NetworkStatus`,
  `OwnCapturesAuthorsFirstDimstalUnitTest.NetworkStatus`.
- Evidence: the original Midea Wi-Fi module sends it **without** a CRC-8: `aa 1e ac b2 … 02 0d`, 20 data bytes,
  then the checksum, every few minutes and in answer to the unit's query (0x63)
  ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces/tree/67a66c21686ec1319ae7fdbc31097099cbcf8a35/Midea-XtremeSaveBlue-logicanalyzer), sessions 4 and 6 to 13). midea-uart and node-mideahvac's command copy
  that form. MideaUART's form, with the CRC-8, is accepted too: both of our units get it every 2 minutes
  and show the Wi-Fi symbol.
- The Bosch G10-3 sends it without a CRC-8 too, every few minutes and in answer to the unit's 0x63
  ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)).
- Data bytes: the module, connected to the cloud, sends `01 01 04 <ip> ff 00 00 00 00 01 00 09 00 03 00 00 00`:
  router connected, cloud connected, no local client, and in the reserved bytes 12 to 16 `01 00 09 00 03`,
  meaning unknown (while it is still connecting: router `02`, cloud `01`). MideaUART sends cloud connected
  and no local client too; node-mideahvac and midea-uart send cloud not connected and one local client.
  The byte meanings are node-mideahvac's (https://github.com/reneklootwijk/node-mideahvac/blob/c6c8f800bd78a19e7834b469d7d2443d5a9d4a9a/lib/serialbridge.js#L305-L392).
- Decided: no CRC-8, as the original module. The data bytes are node-mideahvac's, which describe a local LAN
  bridge truthfully; the Wi-Fi symbol does not follow the cloud and LAN bytes. `NetworkStatusCommand` in
  `command.h` documents each byte. To check: that the Wi-Fi symbol stays on with our component (`TODO.md`).

### C-32

**Replies with CRC-8 00.** We reject a reply whose last payload byte is neither its CRC-8 nor its checksum,
as msmart-ng does. Properties responses are not checked.

- Tests: `CommunityTracesBoschG103Test.ZeroCrcAccepted`, `CommunityTracesBoschG103Test.ZeroCrcNeedsZeroMessageId`,
  `CommunityTracesBoschG103Test.ZeroCrcOneBytePayload`, `CommunityTracesBoschG103Test.Capabilities`.
- Evidence: a Bosch Climate 7000i ([mideai#11](https://github.com/maiksprenger/mideai/issues/11)) ends 129 of the 2444
  replies in its captures with message id 00 and CRC-8 00, the frame checksum right. Every kind of reply: state, group
  data, properties, an A3 report, and both capabilities pages after mains on. They come in runs, four or five replies
  in a row over about 3 s, about once a minute. The Bosch G10-3 took them and asked for nothing again.
- Why not transmission errors: the frame checksum, which covers the zeros, is right on all 128 (a garbled
  byte breaks it); the line is clean otherwise (1 bad frame in 4999, cut off at the end of a file); it is always
  `00 00` in those two places; the rest of the reply matches the good replies around it; and the runs come on
  a schedule. Not ruled out: a tool rewriting the bytes and the checksum before the zip.
- Rejected, they cost a reply in twenty on that unit, and the capabilities when they come like this at boot
  (D-023: every entity is then shown).
- Decided: a CRC-8 of 00 is accepted when the message id before it is 00 too. The frame checksum is still
  checked, so a garbled reply still needs the right checksum and two zero bytes in exactly those places to get
  through.
