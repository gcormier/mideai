# Own captures

The files `own_captures_*.cpp` in this folder hold frames captured from our own units
(`docs/devices.md`), the third source of test frames in `docs/APPROACH.md`. How they are captured is in
`docs/UART-TESTS.md`. Each file is one unit; each test says what the unit was doing.

Frames are kept as received. Personal data does not occur in them; the dongle's addresses stay out, except the authors_first_dimstal_unit dongle's
private LAN address in the network status frame, kept as captured.

## Captures

### `own_captures_authors_first_dimstal_unit.cpp`

- Unit: `authors_first_dimstal_unit` in `docs/devices.md`, through an SMLIGHT SLWF-01 Pro on the UART.
- 2026-12-10, for C-09: group 3 and group 5 queries, first with the unit off, then every 3 s for 12 minutes
  after switching to heat at 30 C (room 21 C, no defrost). The full log is not kept; the tests hold the
  frames where something changed.
- Shows: group 5 in the 21-byte layout, its byte 8 at its final value at once while group 3 byte 10 ramps up
  to just below it, byte 13 counting in 64 s steps.
- 2026-12-10, unit off: the capabilities replies to `b5 01 11`, `b5 01 00` (the same reply) and
  `b5 01 01 00`. No iECO, no energy monitoring, no humidity.
- 2026-12-10, from the C-09 log: the network status ESPHome's midea component sends every 2 minutes,
  with a CRC-8. The unit shows the Wi-Fi symbol with it; we send it without, as the original module (C-21).
- 2026-12-10, for C-22 and C-23: follow me in heat at 21 C (room 24.5 C), with the `raw_frame` and
  `raw_query` test actions. Set state with the follow me flag, then the temperature in each of the three
  forms (`41 81`, `41 21`, `41 23 00 ff 01 T`), then set state without the flag; and once a mode change to
  auto with the flag still set. All three forms worked. The tests hold the replies where something changed.
  Then `41 21` alone, without the flag, as MideaUART sends it: follow me on, byte 9 still 0 (C-23).
  Two of the set state frames were lost when they went out right after the dongle's own state query; they
  were resent.
- 2026-12-11, for C-10: the state query in both forms, `41 81 00 ff` and 16 zeros (the original module's)
  and `41 81 00 ff 03 ff 00 02`, zeros and `03` (msmart-ng's), twice each with `raw_query`. Every query got
  the same full C0 state. The test holds one query in the module's form and its reply.
- 2026-12-11, for C-13: an off timer of 60 minutes set with the timer flag, then set state without the flag,
  bytes 4 to 6 as `7f 7f 00` and as `00 00 00`, each moving the target by half a degree, then the timer
  cancelled. The unit kept the timer through both. One reply came in garbled (bad checksum); the test
  uses the next state instead.
- 2026-12-11, for C-11, C-15 and C-18: the capabilities queries without a message id (`b5 01 00`,
  `b5 01 01 01`) and the group 4 and 5 queries in the module's form, twice each with `raw_frame`, then 12 more
  group queries. All capabilities queries were answered. Of 16 group queries, 12 were answered with our
  message id. One answer was garbled when the dongle polled in the middle of it, and three queries went out
  back to back with the dongle's own state poll and got no answer, nor did the poll.
- 2026-12-11, for C-25: the A0 frames of Midea's Lua (frame type 0xA0, no payload and 20 zeros), midea-lan's
  (frame type 0xA0 with 19 zeros) and midea-lan's 0x03 "state report" queries, twice each with `raw_frame`.
- 2026-12-11, for C-26, listening at the unit: set state with the beep bit beeps with the display on and is
  silent with it off; without the beep bit it is silent. The display toggle `41 61` switches the display off
  silently and on with a beep. Frames not kept as tests: the beep is only heard.
- 2026-12-11, for C-01: set state with the Fahrenheit bit, a minute of state frames, then back to Celsius.
  `TemperaturesInFahrenheit` keeps one frame from each.
- 2026-12-11, for C-02 and C-03: state frames logged while frost protection was switched on with the remote
  (by lowering the target below 16 C) and off again (target 20 C). Nothing was sent. `FrostProtection` keeps
  one frame from each.
- 2026-12-11, for D-018: a cold boot with ESPHome's midea component and `uart: debug:`. The unit was in heat,
  switched off through Home Assistant, a minute later cut off at the Shelly for 30 s, then left idle for
  5 minutes, switched back to heat, and run for 20 minutes. Later, 22 C to 21 C with the IR remote and back.
  The dongle restarts with the unit, so the first 9 s after power-on are not in the log. Nothing else was
  sent; the dongle polled the state every second and group 4 every 30 s. Shows: the unit sends nothing
  unasked, no 0x63, no 0x05 and no 0x04, also not after the change with the remote, which showed up in the
  next poll only. It answers the first poll without any start-up, and never the 0x0D network status. Replies
  come 80 to 96 ms after the request, as the dongle logs them. Frames not kept as tests: none is new.
- 2026-12-11, for D-018 and D-020: the first flash of mideai, `log_frames: true`, read live from the dongle's
  `/events`. With `start_on_boot: false` the dongle listened first; `mideai.start` then ran the start-up. The
  unit was heating at 21 C, follow me lapsed. Then off with the IR remote, a minute later 10 s without power at
  the Shelly, listening again, start, and on with the remote (heat at 22 C). Shows:
  - The start-up in the module's order took 2 s; every request was answered, 88 to 104 ms after the request
    as the dongle logs it, no retries. The unit answers the electronic id query (0x07), which the module's
    unit never did, with all `FF`: `AA 2A AC 00 00 00 00 00 02 07` and 32 `FF`.
  - While no module talks to it the unit sends unasked, each frame 6 times every 3.0 s, and stops once it is
    talked to. From a running unit after the flash: the 0x63 network status query
    `AA 1E AC 00 00 00 00 00 02 63` + 18 zeros + `C0 CA 47`, then the 0x05 notification
    `AA 12 AC 00 00 00 00 00 02 05 B5 01 10 06 01 01 C0 AD 00`, and 13 s later the same with `01 02`
    (`... 06 01 02 C0 F8 B4`). After the power cycle: nothing for about 50 s, then the 0x04 report
    `AA 19 AC 00 00 00 00 00 02 04 A3 05` + 12 zeros + `5F 2E`, then nothing for over a minute.
  - So midea's polling from boot is why the cold boot above showed nothing unasked.
  - The unit lit its Wi-Fi icon after the network status (0x0D), while still off.
  - Power off and on with the remote showed in the next poll.
  Frames not kept as tests yet (TODO.md).
- 2026-12-11, the climate entity's first test: mideai with `climate: platform: mideai`, driven from Home
  Assistant, the unit heating at 16 C (set with the remote just before) with follow me still on. Autoconf
  offered 16 to 30 C, heat/cool, cool, heat and dry, swing both ways, boost, eco and freeze protection. Each
  change went out as set state and was answered in 90 to 100 ms, and the next poll agreed: 21.5 C (`95`),
  fan low (40), swing vertical (`3C`), boost (turbo bit), no preset, off (the unit also dropped follow me),
  heat at 16 C in one call (sent as `80`, answered `81` with byte 13 = 4), then 22 C, fan auto, swing off.
  No warnings.
- 2026-12-12, for C-22: follow me with `external_sensor`, fed from a test number in Home Assistant, the unit
  heating at 21 C with follow me already on from the stock module. On start-up the temperature went out
  right after the first state answer, with no flag needed. A change of half a degree went out at once, the
  next one 15 s later, and 22.6 C after 22.5 C not at all. Unchanged, it went out again after exactly 3 min.
  -40 C went out as -20 C (`0a`) and the state showed -9.0 C (`20`), 150 C as 99 C (`f8`) and the state
  showed 70.0 C (`be`). No value (NAN) and infinity each sent one set state without the flag, follow me was
  off within a second, and no temperature went out; a value back sent the flag, then the temperature, and
  follow me was on. A mode change (heat to heat/cool and back) came back with the flag cleared; the flag went
  out again within a second, then the temperature, and follow me was on. A target change kept it on. Off
  dropped it, and the flag and temperature sent again were ignored; switched on, follow me stayed off until
  the next retry 3 minutes later. Fixed with `Link::request_set_state`, which sends the temperature right
  after any set state with the flag: switched on again, follow me was on within a second.
- 2026-12-12, for C-22 and C-01: follow me temperatures at the edges, sent with raw_query. -10 C (`1e`) was
  shown as -9.0 C, -9.5 C (`1f`) as byte 32 (-9.0) with tenths 5, 70 C (`be`) as sent, 70.5 C (`bf`) as
  70 C. So the tenths replace the half degree below zero too.
- 2026-12-12, the sensor test run: heat, compressor at 25 Hz, every group polled every 30 s for 2.5 minutes.
  Every group was answered (1, 2, 3, 4, 5, 7, 11). Group 4 is not an energy reply: bytes 4 to 14 equal group
  5's (`00 44 36 30 64 00 00 00 00 28 6a`) and the rest is 0, so read as energy it gave 4436 kWh total and 0 W
  against the Shelly's 2432 kWh and 411 W. The capabilities say as much (0x0216 = 0). Group 7's outdoor unit
  power read 372 to 377 W beside the Shelly's 411 W for the whole unit. Group 5 byte 13 counted in 64 s steps
  (2560, 2624, 2688 s) and bytes 14 and 15 gave 3690 compressor hours. Group 11 byte 12 was `f0` (240), as in
  msmart-ng's frame; what it means is open.
- 2026-12-14, the louver selects (PR #12), heating at 21 C, swing off: the properties poll reported both louver
  positions as 0. Set properties with the prompt tone off, then vertical 50, was taken (result 0 for both
  entries) and answered with the angle; then horizontal 1 and vertical 1, the same. The poll reported each.
  With vertical swing switched on from the climate entity, the poll reported vertical 0 and horizontal still
  1; with swing off again, vertical stayed 0. Watched at the unit: the vertical louver went where asked, with
  no beep (the remote beeps). The horizontal louver did not move, though the unit took and reported every
  value; its remote has no button for it. Horizontal swing from the climate entity, in heat and again in fan
  only at high fan, was taken and reported in the state, and the horizontal louvers did not move either.
- 2026-12-14, the vertical louver with the remote, heating, fan auto: swing on with the remote cleared both
  positions to 0 (the horizontal 1 set before too); then the remote's five positions, top to bottom, were
  reported as 1, 25, 50, 75 and 100, and the select followed each within a poll.
- 2026-12-15, for C-02 and #3, heating at 21 C, follow me on: targets outside the climate entity's range sent
  through ESPHome (a test action calling the climate, which HA refuses outside 16 to 30 C), by firmware from
  before #3. 5, 8, 6 and 11 C went out as byte 18 = 25, 28, 26 and 31 and set the unit to 30 C; 45 and 12 C as 1
  and 0, which set it to 16 C. Put back to 21 C after about 75 s. `SetStateByte18`.

### `own_captures_authors_comfee_unit.cpp`

- Unit: `authors_comfee_unit`, the Comfee in `docs/devices.md`.
- 2026-12-10, unit in heat with the compressor most likely idle: the capabilities reply (one page, the same
  for all three queries), group 5 in the 20-byte all-zero layout, group 3 answered with `43`, and group 4 with an energy
  counter, compared against the Shelly metering the unit's supply.
- 2026-12-11, for C-10: the same test as on authors_first_dimstal_unit, with the same result.
- 2026-12-11, for C-11, C-15 and C-18: the same capabilities and group queries as on authors_first_dimstal_unit. All were
  answered.
- 2026-12-11, for C-25: the same A0 frames as on authors_first_dimstal_unit. None was answered.
