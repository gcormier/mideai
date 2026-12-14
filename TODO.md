# TODO

## Docs

## Tests


## Features

- More entities to hide when the unit says it lacks them (D-023), once we are sure of the capability: the
  louver angle sensors (0x0009, 0x000A), the fresh air filter alert (0x004B), the filter alert (0x0217) and
  the energy sensors (0x0216, after the group 4 items below).

- Switches for wind on me and wind off me (property 0x0032 and 0x0033, set with the properties command): the
  binary sensors show them. Lua sets 0x0032 to 1 or 2 by series (wind off me on the YB
  series); check on a unit which one it takes.

- The louver selects on authors_first_dimstal_unit (own_captures.md, 2026-12-14): the vertical one works,
  silently. The horizontal one does nothing, though the unit lists 0x000A and takes and reports every value. So
  0x000A is not enough to know a unit moves its horizontal louver. Horizontal swing does not move it either,
  though the unit lists it (0x0215 = 1) and reports it on: the unit lists both without having either, so the
  climate entity offers horizontal and both swing that do nothing. Decide on an option to hide what a unit
  lists wrongly (see "override capabilities" below). Until then, owners disable the select in Home Assistant. The remote's five
  positions are the selects' five values, and the select follows them. Still open: Greg Cormier's Senville
  (dudanov/MideaUART#42, prompt tone on, no position reported).

- The Schlafhaus unit (2026-12-14) steps both louvers with its remote, one step a press, and swings both ways,
  but lists neither louver position (0x0009, 0x000A), so its selects are hidden. Forced with supported_selects,
  set properties (0xB0) went unanswered, as does the properties poll (0xB1); after a step with the remote its
  state (C0) and group 11 did not change. Hard to believe the UART has no way: its frames carry protocol version
  3 in byte 8 where ours carry 0 or 2, so try 0xB0 and 0xB1 with 3 there, look for the step in set state, and
  capture its original Wi-Fi module or app moving a louver, if it has one.

- A louver select keeps the last position when the unit reports 0, which it does while the louver swings, after
  the swing is switched off again, and before any position was set (authors_first_dimstal_unit, 2026-12-14). So
  after a swing it shows a position the louver is not in. Consider an option for "no position", or clearing the
  select's state, once we know what a unit does with 0 sent (midea-lan sends it as "off").

- The display switch sends no toggle while the unit is off, as authors_first_dimstal_unit ignores it then (C-26).
  Check on another unit that it does the same, and does not keep the toggle for when it is switched on.

- `supported_switches` lets an owner show a switch the unit does not list. Buttons may need the same, if self
  clean turns out to work on a unit that does not list it (authors_comfee_unit, below).

- The properties query asks for every property an entity needs in one frame. midea-lan PR #111 saw units reset
  or answer empty with 12 ids or more: cap a query at 11 and split the rest.

- Check whether comfort mode and power saving end the other presets on the units that have them, as midea-lan
  does; `mideai` keeps them through a preset change for now.

- Model quirks midea-lan keys on the SN8 (220F4047, 22013279, Q1B, Q1F): the UART gives no SN8. If a unit
  shows one of them, find a sign in its frames instead, or an option in the YAML.

- An option to override capabilities a unit lists wrong (midea-lan's customize), once a unit needs it.

- `Mideai::set_poll_power()` is only called by the shell's tests: `add_poll_group(4)` does the same for the
  power sensors. Remove it, or say why it stays.

- Make the device layer as quick as the units allow (D-018). `frame_gap` starts at 300 ms, a
  guess from the original module's timing (`timeout` is 1 s, since Schlafhaus needed it, D-018), and fixed thresholds like these add delay: MideaUART's 1 s between
  frames is noticeable. Measure on authors_first_dimstal_unit and authors_comfee_unit with `log_frames` how soon each unit answers and
  how soon it takes the next frame, then try a much shorter gap and a timeout taken from the reply times seen
  (for example a few times the slowest), and send a user command at once when nothing is waiting for an
  answer. The aim is that a change in Home Assistant reaches the unit as fast as the unit can take it.

- Keep the frames of the first flash as tests (`own_captures.md`, 2026-12-11): the electronic id answer of
  all `FF`, the B5 notification `B5 01 10 06 01 0x` (what is capability 0x0610, and why 01 then 02?), and the
  all-zero A3 report after a power cycle. The Bosch Climate 7000i sends the same 0x0610 notification, 01 and 02,
  after setpoint and fan changes, an all-zero A3 after every power on and off, and `B5 02 A5 00 01 05 48 00 01
  64 00` right after mains on (`CommunityTracesBoschG103Test`, [#11](https://github.com/maiksprenger/mideai/issues/11)).

- Group 4 on units without energy monitoring: authors_first_dimstal_unit reports 0x0216 = 0 and answers group
  4 with group 5's bytes 4 to 14 (`own_captures.md`, 2026-12-12), so its energy sensors show junk. Watched for
  7 minutes, its "total" (bytes 4 to 7) did not move while the Shelly counted 0.04 kWh, "this run" (bytes 12
  to 15) stepped once a minute with group 5's runtime byte, and bytes 5 and 6 went down from `4e 19` to `44 36`
  in two days: not an energy counter. Idea: no group 4 when 0x0216 is 0 (authors_comfee_unit reports 1 and
  has a real counter). Open: the louver angles (group 11 byte 12 `f0`).
- Clarify smart dry against dry. `State::smart_dry` is set when state byte 19 (the target humidity in dry and
  smart dry mode, as Midea's Lua) is not 0, so it is a dehumidifying mode with a target, not a flag of its own.
  The drying of the indoor coil after switching off, with the fan running on, may be the dry flag (state byte 9,
  bit 2, midea-lan's `dry`, the `dry_clean` binary sensor). Check on a unit: switch coil drying on and off with
  the remote or the app and watch the flag, and whether the indoor fan runs on after switching off. Then name the
  binary sensor after what it is, and consider a switch (set state has the same bit).
- More from the properties (fresh air, iECO, breezeless): the link polls them since self clean, so
  a flag is one line in `binary_sensor_mapping.cpp`. The sub-protocol (fresh filter, humidify) and PMV need
  queries the link does not send yet. Smart eye comes only in unrequested reports.
- Check that a mode change and switching on with the remote keep follow me on (C-22). From Home Assistant
  they do (own_captures.md, 2026-12-12).
- Find out whether the follow me temperature can carry tenths: the byte is T * 2 + 50 everywhere, and no
  captured frame has a byte for tenths, as the state has. Try a spare byte of 41 81 00 ff 01 T on a unit and
  watch whether the indoor temperature in the state answer shows them.

- Investigate energy readings thoroughly: total energy, energy of this run and real-time power (group 4, and
  the 0xC1 power formats), and which format each unit uses (the BCD or binary choice). authors_comfee_unit reports
  `0x0216 = 1`, so Midea's app hides energy, yet it answers group 4 with a total that matches its Shelly
  (C-04): find out what else works there, so `mideai` can offer energy on units whose capabilities deny it.
  The Shelly 1PMs metering the authors_first_dimstal_unit and authors_comfee_unit supplies give a reference: compare a run's power and
  energy against them, as `OwnCapturesAuthorsComfeeUnitTest.GroupFourEnergy` did for the total.
  also look at https://github.com/esphome/esphome/issues/21607
  - Energy per mode, from the Bosch Climate 7000i traces in [#11](https://github.com/maiksprenger/mideai/issues/11)
    (`community_traces_bosch_g10_3.cpp`). Its stock module asks every 30 s for properties 0x009D and 0x009C, one per
    B1 query (`b1 01 9d 00`), both listed in the unit's capabilities (0x009C = 2, 0x009D = 0). The values are 4-byte
    big endian fields in 0.01 kWh, after one byte (00 or 01, then 02 in 0x009C) at value offset 0, so from payload
    byte 7.
    - 0x009D, electricity, 9 fields, at the end of the captures `4, 606, 1, 0, 5, 1, 3, 0, 0`. WookyDO reads
      field 1 as cool, 2 heat, 4 dry, 5 fan, and their sum matched the app's yearly total, 6.16 kWh. But 1, 2, 4
      and 5 make 6.15; with field 3 (0.01, which went from 0 to 1 around the cool and dry captures) it is 6.16.
      So maybe fields 1 to 5 are in mode order but cool, heat, auto, dry, fan; 6 and 7 are unknown. Check against
      the app on a unit, one mode at a time.
    - 0x009C, heat produced: field 2 went from 20.44 to 20.69 kWh while heating (against 6.06 kWh of electricity
      for heat, a COP of 3.4), field 3 and 4 were 0.09 and 0.18. Then two bytes, 0 when off and up to 0x0616
      while heating, maybe the heat output now; 9 more zero bytes.
    - Group 4 on that unit is binary in 0.01 kWh and 0.1 W (`binary_centi`): `03 1b` is no BCD. Its total went
      from 7.95 to 8.00 kWh over the captures, step for step with the sum of all 0x009D fields (6.15 to 6.20),
      so it counts the same energy, from another start (not the app's total). This run went 0 to 0.04 kWh,
      power 3.0 W off and up to 468.5 W heating. The unit reports 0x0216 = 0 (no energy, C-04), so a unit's
      capabilities do not tell whether it has group 4, nor its format.
    - Idea: sensors for energy per mode (heat, cool, the rest) and heat produced, from 0x009D and 0x009C, on
      units that list them; the link would poll them as it polls the other properties. And find out what
      0x009C = 2 and 0x009D = 0 in the capabilities mean, as both answer.

- Accept replies that end in message id 00 and CRC-8 00 (C-32). The Bosch Climate 7000i sends about one in
  twenty like that, both capabilities pages included, and mideai drops them: on that unit the capabilities may
  not be known at boot, and every entity is shown.

- Sleep on the Bosch Climate 7000i ([#11](https://github.com/maiksprenger/mideai/issues/11)): set with byte 10 bit 0
  alone, the unit answers with byte 8 bit 3 (midea-lan's power saving) and byte 9 bit 6 set as well, so mideai shows
  power saving on while sleep is on, and sends it back in the next set state (D-018). Find out whether byte 8 bit 3 is
  power saving or part of sleep on units that have both, and what byte 9 bit 6 is.

- C-31: send 16 C (and below 17) with 17 in byte 2 as well as the target minus 12 in byte 18, as the Bosch
  G10-3 does? Try it on our units, and check Midea's Lua. Also look at Schlafhaus with it (below).

- The Bosch G10-3's polling, for the device layer (D-018): one property per B1 query about every 0.6 s, in
  turn (0x42, 0xA7, 0x8D, 0x8E, 0x95, 0x8F, 0x010C, 0xAB, 0xA5, and 0x9C and 0x9D every 30 s), the state every
  ~7 s, groups 1 to 5 in turn. Its `A0 A7 00 …` every 30 s is never answered.

- Investigate iECO on units whose capabilities say they lack it (no `0x00E3`, as authors_comfee_unit): send the iECO
  commands anyway and see whether the unit takes them, so `mideai` might unlock it there.

- Guide strips in the device layer (C-08): when `Capabilities::guide_strips` or `State::guide_strips` is
  set, log a warning once: "This unit reports separately driven louvres (guide strips), which mideai does not
  support yet. If you have such a unit, please open an issue, we'd love traces from it."

- iECO in the device layer: offer only on and off, and fill the iECO number from the unit's last report, else
  from `Capabilities::ieco_number()` (`docs/CONFLICTS.md`, C-14).

- Investigate PortaSplit support.

- Investigate error codes: is that new, or just wasn't surfaced before?

- Run the self clean test on authors_first_dimstal_unit (on a mild day: it stops the heating for up to an hour):
  flash, check the `self_clean` binary sensor reads off, press "Start self clean" with `log_frames`, and note what
  the state shows while it runs (mode, power, the climate entity), how long it runs, whether the unit takes it
  while on or only while off, and how to stop it (set state off, or 0x0039 = 0). Keep the frames as tests.
- Later: try self clean on a unit whose capabilities do not list it (authors_comfee_unit lists no 0x0039).
  `mideai` sends it only when the capabilities list it; if such units take it anyway, offer it there too.
- Investigate Schlafhaus AC: mideai shows 16 degrees, but the unit doesn't accept anything lower than 17 degrees for heat

## Stretch goals

- Make Wi-Fi display and Wi-Fi display behavior available as entity.
- Give the unit the dongle's real address and Wi-Fi signal in the network status it gets (`Link::set_network_status`,
  from ESPHome's Wi-Fi component when it is there). This is for the air conditioner, not Home Assistant: the unit
  shows its Wi-Fi symbol from it, and Home Assistant gets no entity from it (ESPHome's own `wifi_signal` sensor
  does that). Today the unit is sent 127.0.0.1 and full signal, and shows the symbol anyway, so it is cosmetic.
  Needs: a tested mapping of the IP (check the byte order) and of dBm to 0 to 4, the values read from the Wi-Fi
  component under `USE_WIFI`, and `set_network_status` called from `Mideai` when they change.

## Release
- Tidy and complete the Thanks section in `README.md` by hand: check names and links, add the people who
  shared logs, and add new sources as tests are taken from them.

- Write the migration from `midea` for users (D-006): the hub layout, which option moves where, the
  `midea_ac.*` actions renamed to `mideai.*`, and what `transmitter_id` and `display_control: IR` become (D-010).
  Most users run ready-made firmware and never see YAML, so keep it short and say so.

- Review the YAML entity names (the author tidies them by hand).

- Check the contributing standards again: https://developers.esphome.io/contributing/code/

- announce broadly
  . reddit
  . discord
  . notify a few people i spoke to

## Research

- Check if the Wi-Fi light is still on when we first flash our component (C-21: we send the network status
  without the CRC-8, as the original module; our units have so far only had MideaUART's form, with it).

- Check our parser and commands against Midea's own plugins systematically (D-017). The conflicts were
  checked one by one; the rest was not. Sources: the 2024 Lua plugins in msmart-ng's `reference/` folder
  (`reference/0xAC/T_0000_AC_<model>_<date>.lua`, one per model code, with model quirks), the older app bundles
  in the zips (the 2018 `AC_MSG.js`) and the app's JavaScript plugins. Go through every byte and bit we decode
  or send (C0, C1, A0, B5, B1, set state) and note where Midea's code names, reads or writes it differently.
  Midea's code has no license: read and cite it, copy nothing.
- Review midea-uart and other projects' issues and PRs for useful traces or useful code improvements.
- Review https://github.com/tuxbox78/midea-ieco.
- Only if needed: ask WookyDO (dudanov/MideaUART#60) for whole frames: the follow me command, the state
  responses before and during follow me, and the capabilities responses.
