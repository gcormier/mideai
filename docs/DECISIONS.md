# Decisions

Each decision has a number, so that later changes can point back to it. Status is `accepted` unless stated.

## D-001: Goal is upstreaming into ESPHome

Everything is built so it can be submitted to `esphome/esphome` as a new component. ESPHome decides whether it
is accepted. Until then the repository is usable on its own through `external_components`.

**Consequences:** we follow ESPHome's own rules (D-003), keep the same file paths as upstream (D-002), and
avoid anything that upstream would reject, such as extra external libraries.

## D-002: Repository layout mirrors the ESPHome tree

Files live at the paths they will have in `esphome/esphome`:

- `esphome/components/mideai/` for the component (Python and C++)
- `esphome/components/mideai_protocol/` for the protocol layer (D-015)
- `tests/components/mideai/` and `tests/components/mideai_protocol/` for C++ unit tests and YAML build tests

Upstreaming is then a copy. `script/setup-dev` clones ESPHome's `dev` branch into `.esphome-dev/` (ignored by
git), sets up a Python 3.12 environment with `uv`, and symlinks our folders into it. This means we test,
lint and compile with ESPHome's own scripts (`script/cpp_unit_test.py`, `prek`, `clang-tidy`,
`script/test_build_components`) and never keep a second copy of their configuration.

## D-003: Follow ESPHome coding standards, with ESPHome's text as the authority

The rules are those in ESPHome's `AGENTS.md` and https://developers.esphome.io. If they disagree with this
repository, they win. Points that shape our code:

- Python formatted and linted with `ruff`; C++ with `clang-format` and `clang-tidy`, using ESPHome's configs.
- C++ naming: `lower_snake_case` functions and variables, `UpperCamelCase` types, `UPPER_SNAKE_CASE`
  top-level constants, trailing underscore on private and protected fields. Every `enum class` value is
  prefixed with the enum name (for example `Mode::MODE_COOL`), never a bare `OK` or `SUCCESS`.
- Fields are `protected` by default, `private` only where an invariant needs protecting.
- No heap allocation after `setup()`: prefer `std::array`, `FixedVector`, `StaticVector`, `StringRef`.
- C++ standard is gnu++20, as in ESPHome.
- Comments are short and say why, not what. Text is plain English.
- Unit test code is in the namespace `esphome::<component>::testing`, for example
  `esphome::mideai_protocol::testing`.
- New component rules: `CODEOWNERS` entry, YAML build tests for each supported platform, documentation PR to
  `esphome/esphome-docs`.

## D-004: Test-driven development, with two test layers

1. **C++ unit tests (gtest)** in `tests/components/<component>/*.cpp`, run with `script/test`. The protocol layer
   (D-005) is developed entirely this way: write a failing test from a known byte sequence, then the code.
2. **YAML build tests** in `tests/components/mideai/` (`test.<platform>.yaml`, `validate.*.yaml`) once the
   ESPHome glue exists, using the shared UART packages from `tests/test_build_components/common/`.

Test inputs are real frames: from the `MideaUART` and `msmart-ng` sources and, later, from captures of real
units. Tests that differ only in input are table-driven.

## D-005: A protocol layer with no ESPHome dependencies

The Midea serial protocol (frame format, checksums, commands, status parsing) is a self-contained C++ layer
that does not include any ESPHome header. It takes whole frames in and returns state out, and turns commands
into frames. Finding frames in the UART byte stream is not part of it (D-014). It is a component of its own,
`mideai_protocol` (D-015). The ESPHome parts (climate
entity, UART, scheduling, sensors) are a thin layer on top. The layers are described in
[ARCHITECTURE.md](ARCHITECTURE.md).

**Why:** it is testable on a laptop with no hardware, and it keeps ESPHome code small enough to review.

Protocol knowledge comes from `MideaUART` and `msmart-ng`. Their code is not copied. We use them as
documentation of the protocol and re-implement it. License of any text taken from them is checked first.

`msmart-ng` is the main reference, and its catalogue of commands and capabilities is followed. `MideaUART` is
what ESPHome's `midea` uses today, so it may be consulted freely, above all to see what `midea` does when in
doubt. Its code is not a design to follow.

## D-006: Component name is `mideai`; it covers what `midea` does, with a YAML of its own

`mideai` is built to take over from ESPHome's `midea`: every feature of `midea` is kept, and new features are
additions. It is not a drop-in replacement. Its YAML is laid out as ESPHome's hub components are, which
`midea`'s is not (revised 2026-12-11, D-018):

- A `mideai:` block holds the UART and the device options.
- The climate entity, the sensors and later switches are platforms that point at it with `mideai_id`.

**Why not a drop-in:** most users run a dongle with ready-made firmware (SMLIGHT's, for example) and never
touch the YAML, so a migration in YAML costs few people little. The hub layout keeps the device layer apart
from the entities in the YAML as in the code (ARCHITECTURE.md), lets the device run with no climate entity
(the first firmware to flash has none) and gives later entities (iECO, energy) a natural home.

**Revised 2026-12-11: `midea` is a floor, not a ceiling.** Everything `midea` offers stays, but where a unit
can do more (more modes, a wider temperature range, finer fan speeds), `mideai` offers it, from the
capabilities or from what the protocol can send. Where `midea`'s choices limit that, ours win; the migration
notes say what differs. Fan only and sleep, for one, are offered on every unit with `autoconf`: no capability speaks
for them, and every unit has them (msmart-ng and midea-lan always offer fan only, midea-lan sleep). `midea` needs
them in the YAML. The unit's capabilities are the source: the YAML lists only add what a unit does not report,
and the README does not recommend them.

**Behaviour** still follows `midea` where `midea` has it: the same climate modes, presets and custom modes
(`SILENT`, `TURBO`, `FREEZE_PROTECTION` in the YAML; Home Assistant gets "Silent", "Turbo" and "Freeze
protection", written as it writes its own modes, so they look alike in its pickers) and the same actions under the `mideai.` prefix (`mideai.follow_me`,
`mideai.display_toggle`, `mideai.swing_step`, `mideai.beeper_on`, `mideai.beeper_off`, `mideai.power_on`,
`mideai.power_off`, `mideai.power_toggle`). Options keep `midea`'s names where they mean the same.

**Consequence:** the migration from `midea` is written up for users (TODO.md): which option moves where.

## D-010: No infrared support

`mideai` does not send infrared. In `midea`, IR is only needed for follow-me, and `mideai` sends follow-me over
UART instead. Consequences: no `remote_transmitter` dependency and no `midea_ir` use.

`midea`'s `transmitter_id` and `display_control: IR` have no counterpart; the migration notes say so (D-006).

## D-011: Work is always pushed

Every change is committed and pushed to `origin/main` when done. No work is left only on a local machine.

## D-007: Stretch goal: Midea PortaSplit

ESPHome has a separate `midea_portasplit` component with a different protocol. We support it later, behind the
same protocol-layer design (D-005) so the shared parts are reused. It must not affect the main scope.

## D-008: No external library; the protocol is part of the component

`midea` pulls in the unmaintained `MideaUART` via `cg.add_library`. `mideai` has no such dependency. All
protocol code lives in `esphome/components/mideai_protocol/`. This is the main reason for the project.

## D-012: CI runs on GitHub Actions

`.github/workflows/ci.yml` runs on every push to `main` and every pull request: `script/setup-dev`, then
`script/lint` (ruff, clang-format) and `script/test` (C++ unit tests). CI uses the same scripts as local
development, so a failure can be reproduced by running the same command. Compile tests and `clang-tidy` are
added when the ESPHome glue code exists.

## D-013: Test sources, one file prefix per source, with attribution

Protocol tests come from several sources. They live in `tests/components/mideai_protocol/`. Each source has
its own file prefix (`<source>_*.cpp`), its own attribution file (`<source>.md`) and its own namespace under
`esphome::mideai_protocol::testing`, so it is always clear where a test came from and a source can be updated
or removed on its own:

| Source | Prefix | License |
|---|---|---|
| `msmart-ng` (`mill1000/midea-msmart`) | `msmart_ng` | MIT |
| `midea-lan` (`wuwentao/midea-lan`), which continues `midea-local` | `midea_lan` | MIT |
| `node-mideahvac` (`reneklootwijk/node-mideahvac`) | `node_mideahvac` | MIT |
| `midea-local` (`chemelli74/midea-local`): only its filter reset, the rest is in midea-lan | `midea_local` | MIT |
| `midea_ac_lan` (`wuwentao/midea_ac_lan`) | `midea_ac_lan` | MIT |
| Traces shared by the community: in issues and pull requests, or in their own analyses | `community_traces` | per trace, see below |
| Logs captured by the maintainer | `own_captures` | same as this repository |

Rules:

- **Attribution:** every source has a `<source>.md` naming the project, its URL, the commit the tests were
  taken from, and its license. Every file derived from a source says so in a header comment. Copyright notices
  required by a source's license are kept in the repository's `THIRD_PARTY_NOTICES.md`.
- **Device tests:** a source's tests of its device layer go to the test folder of the `mideai` layer doing the
  same job (`tests/components/mideai_link/`, `tests/components/mideai/`), with the same prefix; the source's
  `<source>.md` stays in `tests/components/mideai_protocol/` and lists them.
- **What is taken:** frame byte sequences and the values they should decode to or be built from, as table-driven
  C++ tests. Test code is rewritten in C++ and not translated line by line.
- **Community traces:** traces are taken wherever they are found: issues, pull requests, forums, other
  projects' analyses. Each is listed in `community_traces.md` with where it came from: the link, or the
  project and commit. A trace is removed if its author asks. Personal data in traces (for
  example Wi-Fi details, MAC addresses or serial numbers) is removed first. Traces are raw device bytes, so
  no separate agreement is required; a trace from a project with a license keeps that license's notice.
  One file per trace or set of traces, so each can be removed on its own.
- **Disagreements:** where sources disagree on a frame, both tests are usually kept, each says so in a
  `CONFLICT:` comment, and the disagreement is listed in [CONFLICTS.md](CONFLICTS.md) with an id. Real captures
  or a decision written there settle it (D-017). Only if we think a test is wrong does it get removed; the
  source's `.md` lists it as not taken.
- **Licenses:** nothing is copied from code without a compatible license. Projects with no license, or with a
  license not compatible with this repository, are read for behaviour only and never copied. This applies to
  Midea's own Lua and app plugins (D-017), `pirsasha/esp32-midea-ac`, `SaschaKP/esphome-midea-direct` and `uncle-yura/esphome-midea-ac`.
- **MideaUART:** declares MIT in its `library.json` but has no license file. It may be consulted freely (D-005).
  It has no tests of its own (its `test/` files are empty), so it is not a test source.
- **Why prefixes, not folders:** ESPHome's runner reads every sub-folder of a component's test folder as a
  platform domain (`get_platform_components` in `script/build_helpers.py`) and fails the build for any other
  name.

## D-014: Frames are found in the byte stream by ESPHome's frame reader, in the device layer

Bytes from the UART arrive in pieces: half a frame, two frames at once, noise before a frame. Something has to
find the start byte, read the length, collect the rest and recover from bad input. This is done in the device
layer with ESPHome's frame reader (`esphome/core/frame_reader.h`), not in the protocol layer. The protocol
layer only ever sees whole frames.

**Why:** ESPHome's rules ask components to use the shared bus helpers instead of their own loops, so upstream
reviewers are likely to ask for it. The protocol layer keeps its rule of no ESPHome headers (D-005), and we do
not keep a second frame reader.

**Consequences:** finding frames is tested with the device layer, not with the protocol tests. The Midea length
byte counts every byte after the start byte, which none of the reader's ready-made length rules matches
exactly, so the device layer gives `LengthFrameReader` a small length rule of its own: the whole frame is the
length byte plus one (D-018).

## D-015: The protocol layer is its own component, `mideai_protocol`

The protocol layer (D-005) lives in `esphome/components/mideai_protocol/`. It has no YAML of its own; `mideai`
loads it with `AUTO_LOAD`. Its tests are in `tests/components/mideai_protocol/`.

**Why:** the protocol code has nothing to do with ESPHome, and we would rather keep it outside the `esphome/`
tree. That is not possible without giving up something we decided: ESPHome only builds C++ from `esphome/core/`
and from component folders, and a plain sub-folder of a component is not compiled. A folder outside `esphome/`
would have to become an external library (against D-008) or be copied in by a script (against D-002, and
`external_components` users would not get it). A separate component is the closest we can get, and it lands
upstream as it is.

**How the separation is enforced:**

- `script/test` builds each component's tests on their own. The protocol tests build without `mideai`, so a
  protocol file that includes anything from `mideai` does not compile.
- `script/check_layers.py`, run by `script/lint`, fails if a protocol file includes an ESPHome header, and if the
  device layer in `mideai/` includes one of its entity platforms (D-022 has the full rules).

**Consequences:** the protocol's C++ namespace is `esphome::mideai_protocol`, as ESPHome names namespaces after
components. Both components need a `CODEOWNERS` entry upstream. If the protocol code is ever wanted outside
ESPHome, it can be lifted out as it is, since it already includes nothing from ESPHome.

## D-016: Frame building and validation

- `validate_frame` checks, in order: too short (fewer than 11 bytes, or fewer than the length byte says),
  start byte (`FRAME_ERROR_START`), too long (more than the length byte says, its own error), checksum,
  device type. The frame reader already finds frames by the start byte (D-014); the check is defence in depth
  and keeps the contract simple: `FRAME_ERROR_NONE` means a well-formed frame for this device type.
- `build_frame` returns an empty frame (size 0) when the payload does not fit. Every command payload is
  bounded, so this should not happen; the device layer treats size 0 as "not sent".
- The header bytes sources disagree on are filled as the original Midea Wi-Fi module fills them, from its
  traces: byte 3 (C-17, `header_byte3`), the protocol version by command (C-16, `header_protocol_version`)
  and byte 6 of the electronic id query (C-20). Units ignore them, as far as we can tell; copying the module
  is the choice least likely to be wrong on a unit we have not seen.

**Consequence:** the protocol layer keeps no state. An earlier global setting for these bytes,
`frame_settings()`, was removed once the module's traces and our units' tests had settled them.

## D-017: How a conflict is decided: Midea's own behaviour first

The libraries `mideai` takes its tests from each reverse engineered the protocol on their own, and they often
disagree (C-01 to C-27). Where they do, the evidence is weighed in this order:

1. **Our own captures** from a real unit (`own_captures`): what the unit answers, does or shows.
2. **Midea's original Wi-Fi module**, logged talking to its unit
   ([blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces)): what Midea itself sends.
3. **Midea's own plugins**: the 2024 Lua plugins in msmart-ng's `reference/` folder and the JavaScript of
   Midea's app. They show how Midea names, reads and writes each byte.
4. **The libraries**: msmart-ng, midea-lan, node-mideahvac, MideaUART and the others.

A higher source wins over a lower one. Where the module and the plugins disagree, both are written down and
the unit's behaviour decides if it can (C-24). A decision no unit of ours can check says "untested", and the
unit that would settle it is listed in [devices.md](devices.md#wanted-for-testing).

**Consequences:** `mideai` sometimes disagrees with every library; each such place names its conflict.
Midea's plugins have no license: they are read and cited for behaviour, never copied (as D-013 says for
other code without a license).

## D-018: How the device layer talks to the unit

How the other projects do it was compared on 2026-12-11: MideaUART (what `midea` runs), midea-uart,
node-mideahvac, msmart-ng and midea-lan, and Midea's own Wi-Fi module from its logic analyzer captures
(blaueis-hvacshark-traces, cold boot in session 4, timing over 12 sessions in
`data-analysis/midea/uart/timing-analysis.md`). The module wins where it is known (D-017).

**YAML:** a hub (D-006). The values shown are the defaults, except `log_frames`, which is off by default:

```yaml
mideai:
  id: authors_first_dimstal_unit
  uart_id: ac_uart        # 9600 baud, 8N1, checked at validation
  timeout: 1000ms
  frame_gap: 300ms
  num_attempts: 3         # 1 to 10
  update_interval: 1s
  log_frames: true
  start_on_boot: true     # false: only listen after boot, send nothing until mideai.start

esphome:
  on_boot:
    then:
      # Sent once as given; the answer, if any, is logged and parsed
      - mideai.raw_frame: [0xAA, 0x0B, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00]
      # A query body: message id and CRC-8 added, waits for its answer
      - mideai.raw_query: [0x41, 0x21, 0x01, 0x45]
      # Starts the communication (start_on_boot: false), or runs the start-up again
      - mideai.start: authors_first_dimstal_unit

climate:
  - platform: mideai
    mideai_id: authors_first_dimstal_unit
    name: authors_first_dimstal_unit
```

With `start_on_boot: false` the hub only listens after boot: it logs and parses what the unit sends and sends
nothing, not even the answers to 0x63 and 0x05, until `mideai.start`. That shows what a unit sends on its own after
its boot, and lets a test connect to the log before the start-up runs; the dongle boots with the unit, so the log
misses the first seconds otherwise.

**Start-up**, in the module's order (session 4):

1. Electronic id query (0x07), once. Nothing waits for an answer: the module's unit never answers it
   (authors_first_dimstal_unit does, with all `FF`).
   midea-uart sends it every second until the unit answers, which would hang on that unit.
2. RAC serial query (0x65), as the module sends it next. Its unit answers with its device type.
3. Appliance info (0xA0), long form: authors_first_dimstal_unit answers only that one (C-25).
4. Network status (0x0D), then every 2 minutes.
5. Capabilities (0xB5), and the second page if the first says there is more. The module does not ask at boot,
   but every library does, and `autoconf` needs it.
6. Then polling: the state every `update_interval`; group 4 every 30 s when an energy or power sensor
   is configured, as MideaUART does. Other queries (properties, group 5) are added by the entities that need
   them.

**Frames from the unit:**

- The unit's network status query (0x63) is answered at once, outside the queue: the module answers within
  ~35 ms.
- Notifications (0x05, an A0 state report or a B5 capabilities report) are echoed back byte for byte at once,
  outside the queue, as the module does within ~55 ms. midea-uart does the same; MideaUART does not.
- Everything else the unit sends unasked (0x04 reports A1, A2, A3, A5, A6) is parsed into the state and not
  answered. MideaUART ignores them.

authors_first_dimstal_unit sends none of these to ESPHome's midea component: a cold boot, 25 minutes idle and running, and
a change with the IR remote brought nothing unasked (`own_captures.md`, 2026-12-11). Changes arrive only by
polling, so polling every `update_interval` stays. The first flash of mideai showed why: the unit sends unasked
only while no module talks to it, each frame 6 times every 3.0 s (0x63 queries and 0x05 B5 notifications from a
running unit, an 0x04 A3 report after a power cycle), and stops once it is talked to (`own_captures.md`,
2026-12-11). Answering 0x63 and echoing 0x05 stay, as they cost nothing.

**Sending:** one request at a time, as every project does. A request waits up to `timeout` for its answer,
is sent again up to `num_attempts` times, then given up. A user command goes ahead of polling, as in
MideaUART.

**Timing:** `frame_gap` defaults to 300 ms and `timeout` to 1 s. MideaUART waits 2 s and leaves 1 s between frames;
the others wait 2 s. The module's unit starts every reply 50 to 60 ms after the end of the query, and the
module sends its next frame 116 ms (median) and at least 80 ms after the end of its last one, and waits 300 ms
for an answer to its appliance info query (blaueis-hvacshark's spec). 300 ms was the first default for `timeout`, but
the Schlafhaus unit (13 requests in 6 minutes given up on after 3 attempts, one reply about 2 s late, 2026-12-13) needs
more; 1 s cleared the warnings on it and costs nothing on units that answer at once, only a lost frame takes
longer to give up on: about 3 s.

- `timeout` counts from the end of the sent frame (its last byte leaves 1.04 ms per byte after the write),
  not from the write. While a reply is coming in, the wait is extended until the frame is whole or the line
  goes quiet: a full 256-byte frame takes 267 ms to arrive.
- `frame_gap` counts from the end of the last frame we sent. Answers to 0x63 and echoes of 0x05 do not
  wait for it.
- The device logs the reply time of every request at verbose level, so units slower than the module show up.

## D-019: 100% line and branch coverage, measured

The protocol layer and the device layer are covered by their tests to 100% of lines and branches. Coverage is
measured, not assumed: `script/coverage` builds the C++ unit tests with `--coverage` through ESPHome's
runner and reports with gcovr on our own source files only, and fails below 100%. CI runs it, with gcc.

gcc counts more branches than clang: each part of `a && b` and each `?:` in an expression. Both reach 100%
(clang on macOS, gcc 16 from Homebrew with `CC=gcc-16 CXX=g++-16 script/coverage`); CI's gcc decides. A line
run by any copy of its function counts (`--merge-lines`): template instances, and the two constructors gcc
emits on macOS, of which only one is called.

**Why:** the device layer has many paths that real units rarely take (a lost reply, a frame cut in two, a
command while a poll is in flight), and the tests are mostly written by us rather than ported, so nothing but
a measurement shows what they miss.

**Exceptions** are marked in the code (`// GCOVR_EXCL_LINE` and its kin) with the reason, for example a
branch the compiler adds that no input can take, and listed in review. There are these: the branch gcc adds to `switch (this->step_)` in
`mideai_link/link.cpp` for a value outside the enum, and the one ESP_LOGCONFIG without arguments adds to
`MideaiSensors::dump_config()` and `MideaiBinarySensors::dump_config()` (whether its text holds a `%`, fixed at
compile time).

**What is measured:** each component with its own tests. The hub's run (`mideai`) also measures the climate
platform (`mideai/climate/`), the sensors (`mideai_sensors/`), the binary sensors (`mideai_binary_sensors/`) and
the buttons (`mideai_buttons/`), the switches (`mideai_switches/`) and the selects (`mideai_selects/`), whose tests run with it (`MEASURED` in
`script/coverage.py`).


## D-020: The device layer is a core without ESPHome and a thin shell, written tests first

The device layer (D-018) is split in two:

- **`mideai_link`**, its core, a component of its own like `mideai_protocol` (D-015): the start-up, the request
  queue, timeouts, retries, the gap between frames, polling, answering 0x63, echoing 0x05, and finding frames in
  the byte stream. It is given the bytes that came in and the time, and hands the frames to write and what
  changed to a listener (`Link`, `LinkListener` in `link.h`). It never reads a clock or a UART itself.
- **`mideai`**, its shell: the `Component` and `UARTDevice` that moves bytes between the UART and the link, gives
  it the loop clock, logs frames (`log_frames`) and offers the raw actions. It holds no protocol logic.

**Why:** most of what can go wrong is timing: a lost reply, a reply cut in two, a frame from the unit while a
request waits, the millisecond clock wrapping. With the clock and the bytes in the test's hands, each of these is
a few lines of test, and every test runs twice, once from shortly before the clock wraps. The shell is small
enough to test with ESPHome's mock UART and the loop clock, as ESPHome's own components are.

**The frame reader** (D-014) is ESPHome's, but plain C++: `esphome/core/frame_reader.h` uses nothing but the
C++ standard library. The core uses it, so the core also knows when an answer is half in, which the timeout
needs (D-018). It is the one ESPHome header the core may include.

**How the split is enforced,** as for the protocol (D-015): `script/check_layers.py` fails if `mideai_link` includes
an ESPHome header other than the frame reader, the protocol's and its own, and if the protocol or the link
include anything in angle brackets but a C++ standard header (no Arduino, ESP-IDF or FreeRTOS). `script/test`
builds each component's tests on their own, so the link's tests do not compile if it uses the shell.

**Tests first:** the tests of the whole device layer up to the first flash are written before the code, against
an interface whose functions do nothing yet. They fail until each part is implemented, and CI and the coverage
gate (D-019) fail with them; the failing tests are the to-do list. Up to the first flash that is: start-up,
sending and timing, polling, frames from the unit, the raw actions and frame logging. Then a minimal climate
entity, then the first flash on authors_first_dimstal_unit.

**The network status gets no answer to wait for**, as the electronic id query: authors_first_dimstal_unit never answered it in
two days of logs (`own_captures.md`). The unit's network status query (0x63) is answered with the network status
data in a frame of type 0x63, as the original module (C-16, C-17) and midea-uart do.

## D-021: Every sensor, created by the hub; dead groups are dropped

`mideai:` creates every sensor, binary sensor, button, switch and select itself (`mideai_sensors`, `mideai_binary_sensors`,
`mideai_buttons`, `mideai_switches`, `mideai_selects`); there is no `sensor: platform: mideai` or the like, and no key for them in the YAML. The everyday sensors start enabled in Home Assistant, the technical ones disabled; users
rename, enable and disable them there. Every group a sensor needs is polled every 30 s. A group the unit leaves
unanswered `dead_group_polls` (3) polls in a row, each with every attempt, is not asked for again until the next
start, and the shell logs it once.

**Why:** whether an entity is enabled lives only in Home Assistant's entity registry; the device is never told
and keeps sending every state. So the firmware cannot poll only what is shown, and configuring sensors in the
YAML would only add a second place to decide what Home Assistant already decides. Polling every group costs
about 6 frames every 30 s; a group the unit does not answer costs 3 attempts of a timeout each, which is why it
is dropped. Which groups a unit answers is not in the capabilities, so it is found out by asking.

**What it costs:** RAM for 28 sensors, 17 binary sensors and two buttons on every unit, about 2 to 3 KB (an ESP8266 build stays near 40 %), and
sensors that stay unknown on units without the value. `midea` lists each sensor in the YAML; this is one of the
places where `mideai`'s YAML differs.

## D-022: The layers are checked by a table and by clang-tidy

A layer may use itself, the parts beside it (one entity another, one mapping another) and any layer below it,
not only the one right below, and never one above it. The plain C++ part of a split layer is the lower one: the
device core does not use the shell (D-020), and an entity's mapping does not use the entity classes.
`script/check_layers.py` holds the rules as one table, layer by layer: the folders
of ours it may include, the ESPHome headers it may include, the C++ standard headers it may include, and the
tokens it must not contain outside comments and strings. It has its own tests (`tests/script/`), one per rule,
each with a file that breaks it and one that keeps it, and a test that this repository keeps them all.
`script/clang-tidy` runs clang-tidy with ESPHome's `.clang-tidy` over the components and their tests, in CI.

**Why:** the entities need the protocol's types to say anything about the unit, so forbidding layer skips would
only add copies of `State` in the shell. What matters is that nothing points up. The earlier `script/check-layers`
grepped for `esphome/` includes only, so a relative include (`"../mideai_link/link.h"`) or a header such as
`<cstdio>` or `<vector>` passed it, and a rule that broke went unnoticed since the script had no tests. A table
with tests, and a check that every file belongs to a layer, close both holes. clang-tidy is what ESPHome runs
on every component upstream, so running it here finds now what a review would find later.

**How clang-tidy runs:** ESPHome's own `script/clang-tidy` only sees files its git checkout tracks and builds a
PlatformIO tidy environment for every library ESPHome uses. Ours instead takes the compile command of the C++
unit test build of the hub (which `script/test` has made, with the defines our components need), drops the
sanitizer and precompiled header flags, adds ESPHome's tidy warnings, and reads our headers from this
repository first. Libraries such as googletest are passed as system headers (`-isystem`), as ESPHome's own
script does, so findings inside their macros (`TEST()` expands to a `goto` and a global) are not reported.
Findings in our components and their tests count, headers included, as ESPHome's script counts every header
in its repository. Where gtest needs a name ESPHome's naming rules refuse (`PrintTo`), the line says so with
`NOLINTNEXTLINE`, as ESPHome's own tests do.

**Not checked:** the Python side. The shell's `__init__.py` imports the entity components, which is the one
dependency that points up, as D-021 needs.

## D-023: Entities a unit does not offer are hidden, decided at boot

An entity can name what it needs from the unit's capabilities (`Mideai::add_entity_condition`). With
`start_on_boot` (the default) the hub holds the boot (`can_proceed`) until the link's start-up is done, the
capabilities included, and hides every entity whose condition fails (`EntityBase::set_internal`): Home Assistant
never sees it. The boot waits at most `CAPABILITIES_WAIT_MS` (10 s); a silent unit ends the start-up sooner, as each
request is given up after its attempts. Capabilities not known by then (no capabilities answer, the start-up not
done in time, or `start_on_boot: false`, which skips the wait) show every entity, each offering everything it can
(`Mideai::capabilities_used` is false).

- **Buttons** are shown only when the unit lists what they do: self clean (0x0039) and filter reset (a filter
  reminder, 0x0217). A button that does nothing is no use.
- **Switches** are shown only when the unit lists what they do: the display (display control, 0x0224) and the
  ioniser (0x021E). Units have switches they do not list (authors_first_dimstal_unit switches its
  display, C-26, without 0x0224), so the hub's `supported_switches` shows the ones it lists whatever the unit
  reports: the owner knows better. While a switch is shown, the binary sensor of the same flag is hidden, as the
  switch shows the same; with the capabilities not known, both are.
- **Selects** are shown only when the unit lists the louver position they move: vertical (0x0009) and
  horizontal (0x000A). The hub's `supported_selects` shows the ones it lists whatever the unit reports, as for
  the switches.
- **Sensors and binary sensors** are hidden only when the unit reports the capability that speaks for them and
  says it lacks it; one it does not mention keeps them (`Capabilities::reported`). Hidden so far: the humidity
  setpoint (0x021F as 0), the self clean binary sensor (0x0039), the ioniser (0x021E, msmart-ng's purifier)
  and aux heat and aux heat only (no electric heater, 0x0219, and no aux mode, 0x0214, as msmart-ng), and wind
  on me and off me (0x0032, 0x0033; the link asks for them only where offered). Only
  where we are confident: the rest stays, data shown too often being better than data missing.
- **The climate entity** (`autoconf`) adds the modes, presets and swing modes the unit reports, freeze
  protection, and silent and turbo fan (as msmart-ng: silent when 0x0210 says so, turbo, its MAX, only with
  custom speeds), to the YAML's, read from the hub once its decision is made: the entity is set up only after the
  hub's `can_proceed`, so the capabilities have come and gone by then, and a callback would miss them (it did:
  units offered no mode at all). Not known, it offers every mode, preset, swing mode and custom fan mode the protocol can send.

**Why:** a button that does nothing on the unit, or only logs a warning, is clutter at best and confusing at
worst. ESPHome tells Home Assistant which entities there are once, when it connects, and an entity can only be
hidden before that: `set_internal` documents that it must be decided during setup, and suggests holding setup
with `can_proceed()` for an answer from a device handshake. Remembering the capabilities in flash would avoid
the wait but show a change only after the next reboot. Units are known to have features they do not list
(TODO.md: self clean on authors_comfee_unit), so a sensor is hidden only on the unit's own word. `start_on_boot:
false` is for developers only, who want to see everything.

**What it costs:** Wi-Fi, and with it the API, starts a few seconds later, the length of the start-up (about
2 to 3 s on our units, at most 10 s). Entities are decided once per boot: a unit that sends its capabilities
too late shows every entity, and every climate mode, until the next boot, and the log says so (`Capabilities not
known`). The ids the
unit reported take 98 bytes of RAM (up to 48 ids; more are not kept, and their entities stay).

## D-024: We support every device that speaks the Midea protocol, and aim for all its features

`mideai` is not written for one model or one brand. Any air conditioner that speaks the Midea UART protocol
(Midea itself and the many brands that build on it) is in scope, and for each we aim to offer every feature
the unit has. The capabilities decide what a unit gets (D-023); a feature is never left out because we have
not seen it on a particular model.

Some features can only be added once there are real traces from a unit that has them: what the bytes mean, or
whether a unit takes a command at all, cannot be settled from other projects' code (D-017). Until then such a
feature is listed in `TODO.md` as open, and a unit that has it is welcome to send its frames (see
`docs/CAPTURING.md`).

**Why:** the protocol is shared, but units differ in what they offer and how they answer, and no one has every
model. Aiming at all of them, and asking owners for traces, is how the coverage grows without guessing.

**What it costs:** we implement a feature as early as we can. Documentation from other projects or from
Midea's own code is enough to start, and we say in the code and in `TODO.md` what is only documented and not
yet seen on a unit. Without documentation or traces it is not always possible: a feature nobody has described
waits for frames from a unit that has it, and is missing on that unit until then.
