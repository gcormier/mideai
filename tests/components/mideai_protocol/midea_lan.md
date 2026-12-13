# Tests from midea-lan

The files `midea_lan_*.cpp` and `midea_lan_helpers.h` in this folder are derived from midea-lan (see
docs/DECISIONS.md, D-013). midea-lan continues midea-local.

- Project: midea-lan, https://github.com/wuwentao/midea-lan
- Taken from: `tests/devices/ac/message_ac_test.py`, `tests/devices/ac/device_ac_test.py` and
  `tests/devices/ac/person_capabilities_test.py` at commit `e8f0cc352231a3ca39bdb46de55a80e89685f06f`
- License: MIT. The copyright notice is in `THIRD_PARTY_NOTICES.md` at the root of this repository.

What was taken: the frames and payloads, and the values they decode to or are built from. The test code
is written fresh in C++. Each test names the midea-lan test it comes from, and the model or issue a captured
frame came from where midea-lan names it.

## Payloads

midea-lan reads a response's body as the frame without its header and last byte (the frame checksum), so
on a real frame its body ends in the CRC-8, and its length limits count that byte. This holds on the LAN
too: the LAN wraps the same frame as the UART, CRC-8 included, and midea-lan's captured frames carry
valid ones. The payloads here, as in msmart-ng, have no CRC-8, so a midea-lan limit of n bytes is a
payload of n - 1 bytes, and the tests that check a limit give payload lengths, with midea-lan's number in
the comment.

midea-lan's tests build a response as a header and a body and strip the body's last byte. For a captured
payload given with its CRC-8, that byte is the CRC; for a synthetic body, it is a placeholder.
`parse_body()` strips it the same way (`visible()` in `midea_lan_helpers.h`), so what reaches the parser
is a payload without CRC-8.

Where midea-lan reads a byte at its shortest length, that byte is the CRC on a real frame (sensor report
humidity, group 2 water pump, group 5 defrost); the tests here do not expect a value from beyond the
payload.

Each test changed for this after it was ported says so in a comment starting with `CHANGED:`, with
midea-lan's original value.

Sub-protocol responses (0xBB) carry no frame CRC-8: their body ends in the sub-protocol's own CRC-8 and
checksum, which midea-lan keeps. Their tests are unchanged.

Captured frames go through `parse_frame` whole. A few captured frames do not validate as given (their length
byte or checksum does not match); they are read as payloads, with a comment in the test.

## Device tests

`device_ac_test.py` and `person_capabilities_test.py` test midea-lan's device layer. Their frames and what
they check are ported to the layer of `mideai` that does the same job, each file with the `midea_lan` prefix:

- `midea_lan_person_capabilities.cpp` (here): wind on me and wind off me, property 0x0032 and 0x0033. 0x0032
  = 2 is wind off me, as Midea's Lua, where midea-lan reads both flags off (C-29).
- `midea_lan_device_ac.cpp` (here): the decoding tests of the device, the set state built from a state, and
  the timers. The 220F4047 capture keeps the target temperature of byte 13 (C-02).
- `tests/components/mideai_link/midea_lan_device_ac_test.cpp`: the capabilities pages, the properties asked
  for only where the capabilities list them (midea-lan PR #111), a set state built on the one still waiting
  (midea-local#495), and the outdoor unit's power over group 4's (midea-lan issue 318).
- `tests/components/mideai/climate/midea_lan_device_ac_test.cpp`: leaving dry mode with fan auto (C-30),
  the modes, presets and swing modes the capabilities give, and the temperature range.

Not taken from them:

- The model-keyed quirks (220F4047's C0 temperatures, 22013279's 0x7e temperatures, the Q1B and Q1F display
  and power): they need the unit's SN8, which the UART does not give.
- midea-lan's customize options (overriding capabilities, the power format), and the Home Assistant side
  (attribute names, `set_attribute`, the LAN connection).
- Setting wind on me and off me: the binary sensors show them, a switch is open (TODO.md).
- Aux heat modes and the comfort and power saving presets as midea-lan offers them: `mideai` keeps midea's
  presets (D-006).

## Changes from the original

- midea-lan checks only that some attributes are decoded (`hasattr`). Here the value is checked, worked out
  from the comment on each byte.
- midea-lan reads an unknown value as `None`. Here it is the field's unknown value (`NAN`, 0, or a constant
  such as `DEFROST_PHASE_UNKNOWN`), or the field is left as it was; each test says which.
- midea-lan's attribute names are mapped to `State`, for example `boost_mode` to `turbo`, `anion` to
  `purifier`, `full_dust` to `filter_alert`, `indirect_wind` to `breeze_away` and `compressor_power` to
  `outdoor_unit_power`.
- midea-lan's log checks are left out; the protocol layer does not log.
- `test_message_b5_notify2_0x7e_temperature_parse_fallback_invalid` uses a 55-byte status payload, one zero
  short of the others. It is kept as it is.

Not taken:

- Python internals: the message id counter, `NotImplementedError`, `BodyParser`, `MessageRequest`.
- The Toshiba tests.
- Which properties to query and when (`TestTagDatasets`, `TestFormatPropertyTags`,
  `TestCollectCapabilityProperties`, `TestPropertiesQueryExposesTags` and the batch constants). That is
  polling policy, for the device layer.
- `TestMessageA0Query` (C-25): its 0x03 queries are not what Midea sends; the appliance info query is.
- `test_message_query_b5_electricity_reports_rate_level_count` (C-04): it reads id 0x0216 as a count of
  rate select levels. Midea's Lua and app read it as energy monitoring; rate select is id 0x0048.
- Reading id 0x0233 as fresh air (`fresh_air_1`, C-08): Midea's Lua and app read it as the guide strip type.
  `test_message_notify2_b0` keeps the entry and checks it is not fresh air.
- Writing timers (C-13): the `TestCountdownTimers` tests of set state, of the timer properties and of the
  encoder. The timer decoder tests are kept.

## Conflicts

Where midea-lan disagrees with another source, the test says so in a comment starting with `CONFLICT:`.
The conflicts are listed in `docs/CONFLICTS.md`: midea-lan is part of C-01 to C-15 and
C-24 to C-27, C-29 and C-30.
