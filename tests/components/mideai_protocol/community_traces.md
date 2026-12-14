# Community traces

The files `community_traces_*.cpp` in this folder hold traces people shared from their own units: in
issues and pull requests, or in their own analyses (see docs/DECISIONS.md, D-013). Each file is one trace
or one set of traces, and is listed here with where it came from.

Rules (D-013): each trace names its source, personal data is removed before it is added, and a trace is
removed if its author asks. Traces are raw device bytes; where a trace comes from a project with a
license, that license's notice is in `THIRD_PARTY_NOTICES.md`.

What is taken: the bytes, the unit, and what the author saw the unit do. Where a trace shows only part of
a frame, the tests use only that part and say so.

## Traces

### `community_traces_mideauart_pr60.cpp`

- Source: comment by WookyDO on dudanov/MideaUART#60,
  https://github.com/dudanov/MideaUART/pull/60#issuecomment-7524323329 (2026-12-08)
- Unit: Bosch Climate 7000i CL7000iU W 35 E, Midea display board EU-KFR35G/BP3N8Y-OPBU(R), on its UART,
  with an ESPHome dongle in place of the Bosch gateway, running MideaUART at maiksprenger/MideaUART@7e58943.
- Shows: the start of the follow me frame that unit accepted, and the state response bytes that change
  while follow me is active (byte 8 and byte 9 to 0x80, byte 11 to the follow me temperature).
- Not taken: the capabilities the unit reported, given as names without bytes; the timing (resent every
  60 s, held more than 10 minutes), which is for the device layer.

### `community_traces_bosch_g10_3.cpp`

- Source: WookyDO in maiksprenger/mideai#11, https://github.com/maiksprenger/mideai/issues/11 (2026-12-13),
  and the zip attached to it, `bosch-7000i-g10-3-traces.zip`.
- Unit: Bosch Climate 7000i CL7000iU W 35 E, Midea display board EU-KFR35G/BP3N8Y-OPBU(R), one of three indoor
  units on one outdoor unit, talking to its stock Bosch Wi-Fi module, the IP-Gateway G10-3, on the UART. Logic
  analyzer captures of 2026-12-11, one file per action in the Bosch app: mains on, power, modes, setpoints, fan
  in percent, swing, 8 C heating, turbo, sleep, ioniser, timers and the app's energy page.
- Shows: the unit's capabilities in two pages; the module's set state for every app action, which is ours byte
  for byte but at 16 C (C-31); the unit's state replies to them; its unasked frames (0x04 A1 and A3, 0x05 A0 and
  B5); group data while heating; group 4 as a binary energy counter, and the energy per mode in properties
  0x009C and 0x009D, not decoded yet (TODO.md); replies that end in message id 00 and CRC-8 00, now accepted (C-32).
- Also used as evidence for C-02, C-04, C-10, C-15 to C-19, C-21 and C-24 in `docs/CONFLICTS.md`: the G10-3 is a
  second original module, next to Midea's own.
- Not taken: the answers to the module's `90 01 00` query, which hold the unit's serial number and were redacted
  in the zip; the network status, which holds a private IP address; the module's polling order and timing, for
  the device layer (TODO.md). The timers set in the app send nothing to the unit: the module sends a plain set
  state at the time.

### `community_traces_hvacshark_follow_me.cpp`

- Source: fabcoded/blaueis-hvacshark, `protocols/midea/analysis/analysis_follow_me_serial.md` at commit
  `1f0eb4f3d168bdbd632a9d4c4337d267cff48582`, MIT, https://github.com/fabcoded/blaueis-hvacshark
- Unit: Midea XtremeSave Blue, logic analyzer captures (sessions 1 to 15) of the R/T bus between a KJR-120M
  wall controller's bus adapter (MFB-X) and the display board.
- Shows: set state with and without the follow me flag, state responses with follow me active and off,
  the indoor temperature byte with follow me on and off, and the follow me temperature sent in the plain
  status query (`41 81 00 ff 01 T`).
- The R/T bus frames its messages differently from the UART: an address byte after the start byte
  (`aa bc 22 ac ...`), and replies start with 0x55. Only the payloads are used.
- Not taken: the R/T and XYE framing, the polling cycle and timing, and the findings marked as hypotheses
  (for example that the state reply directly after a mode change reports follow me off). They are for the
  device layer and worth reading when it is written.

### Original Midea Wi-Fi module (no test file of its own)

- Source: fabcoded/blaueis-hvacshark-traces, `Midea-XtremeSaveBlue-logicanalyzer/`, sessions 1, 4 and 6 to 13,
  at commit `67a66c21686ec1319ae7fdbc31097099cbcf8a35`, CC0, https://github.com/fabcoded/blaueis-hvacshark-traces
- Unit: Midea XtremeSave Blue, logic analyzer on the UART between the original Midea Wi-Fi module (paired with
  the Midea app) and the display board.
- Shows: the header bytes the module sends per frame type (byte 3, byte 6, protocol version), its network
  status without a CRC-8, its electronic id and RAC serial queries, its state, group data, capabilities, properties and set
  state frames, and the unit's replies.
- Used in: `FrameTest.Byte3AsTheOriginalModule`, `FrameTest.ProtocolVersionAsTheOriginalModule`,
  `FrameTest.CapabilitiesQueryAsTheOriginalModule`, `FrameTest.QueriesAsTheOriginalModule`,
  `FrameTest.ElectronicIdAsTheOriginalModule`, `FrameTest.RacSerialAsTheOriginalModule`,
  `FrameTest.RacSerialAnswerIsAccepted` (frame_test.cpp), and as evidence for C-10 to C-13, C-15 to C-21
  and C-24 in `docs/CONFLICTS.md`. The module's IP address is not taken.

## Conflicts

Where a trace disagrees with a source, the test says so in a comment starting with `CONFLICT:`. The
conflicts are listed in `docs/CONFLICTS.md`: the traces are part of C-02, C-04, C-10 to C-13, C-15 to C-26,
C-31 and C-32.
