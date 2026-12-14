# Architecture

`mideai` is built in layers, and each is tested on its own. A layer may use any layer below it, not only the
one right below: the entities read the protocol's `State` and `Capabilities` and build its `SetStateCommand`,
and they read the unit's state from the device core through the shell (`parent_->link().state()`). The
protocol's types are what the layers pass to each other. A layer may also use itself and the parts beside it:
one entity may use another, and one mapping another. A layer never uses one above it. Where a layer is split
into a plain C++ part and an ESPHome part, the plain part is the lower one: the device core does not use the
shell, and an entity's mapping does not use the entity classes. The reasons are in [DECISIONS.md](DECISIONS.md): D-005 and D-015 (protocol
layer), D-014 (frame reading), D-018 (how the device talks to the unit), D-020 (the device layer's core and
shell), D-006 (`midea` and the YAML) and D-022 (how the layers are checked).

```
  YAML configuration
          |
  4. Configuration     Python: schema, validation, code generation
          |
  3. Entities          climate entity, sensors, binary sensors, buttons, switches
          |
  2. Device            shell: UART, loop clock, logging (mideai)
                       core: frame reading, request sequence, timing (mideai_link)
          |
  1. Protocol          bytes <-> frames <-> State / Capabilities
```

## 1. Protocol layer

**What it is:** the Midea serial protocol as plain C++: frame layout, checksums, the commands the
component sends, and decoding of every response. It knows nothing about ESPHome, UARTs or time.

**In and out:**

- A command struct (`GetStateCommand`, `SetStateCommand`, ...) turns into a `Frame` of bytes to send.
- A whole, received frame goes into `parse_frame()`, which checks it and writes what it carries into one
  `State` struct (what the unit is doing) or one `Capabilities` struct (what the unit can do).

**Rules:**

- No ESPHome headers, not even `esphome/core/helpers.h`. It builds and runs on a laptop.
- No heap: fixed-size arrays and plain structs, no virtual functions.
- No logging, no timing, no state between calls. A function gets bytes and returns a result.
- It only sees whole frames. Finding frames in the stream of bytes from the UART is the device layer's job.

**Files:** `frame.h`, `command.h`, `response.h`, `state.h`, `capabilities.h`, `timer.h` and their `.cpp` files in
`esphome/components/mideai_protocol/`, namespace `esphome::mideai_protocol`. It is a component of its own only
because ESPHome compiles nothing else (D-015); it has no YAML.

**Tests:** C++ unit tests (gtest) in `tests/components/mideai_protocol/`, from real frames whose decoded values
are known. Each source of frames has its own files (D-013).

## 2. Device layer

**What it is:** the part that talks to the unit over the UART. It is written fresh against how `midea`
behaves, not ported from another library. It comes in two parts (D-020):

- **The core, `mideai_link`:** everything below, as plain C++. It is given the bytes that came in and the
  time, and hands the frames to write and what changed to a listener. It includes no ESPHome header but the
  frame reader.
- **The shell, `mideai`:** the ESPHome `Component` and `UARTDevice`. It moves bytes between the UART and the
  core, gives it the loop clock, logs frames and offers the raw actions.

**What it does** (D-018):

- Finds frames in the bytes from the UART with ESPHome's `LengthFrameReader` (D-014), with a length rule of its
  own: a frame is its length byte plus one. Only whole frames are passed to the protocol layer. A partial frame
  with no new byte for `line_quiet_ms` is given up, and the bytes after its start are searched again.
- Sends requests one at a time: waits for the answer (`timeout`, 1 s from the end of the sent frame,
  longer while an answer is coming in), retries (`num_attempts`), and leaves `frame_gap` (300 ms) between the
  end of a frame it sent and the next. A request of the user goes ahead of start-up and polling. Owns the
  message id counter.
- Does what Midea's Wi-Fi module does at start, so the unit treats it as one: the electronic id query (0x07)
  and the network status (0x0D) without waiting for an answer, the RAC serial query (0x65) and the appliance
  info query (0xA0). The network status goes out again every 2 minutes. The unit's network status query
  (0x63) is answered at once with the network status in a 0x63 frame, and the unit's notifications (0x05) are
  echoed back at once. The dongle asks for the electronic id; the unit does not.
- Asks for the capabilities (and the second page if there is one), then polls the state every
  `update_interval`, each group of data a sensor needs (1, 2, 3, 4, 5, 7, 11) every 30 s, one at a time
  beside the state poll, the properties a binary sensor needs (self clean, wind on me and off me) in one
  properties query every 30 s, and any query an entity asks for. A property a capability speaks for (wind on me
  and off me) is asked for only on a unit that lists it. A group, or the properties query, left unanswered three
  polls in a row is not asked for again until the next start (`dead_group_polls`).
- Builds the next set state on the last one queued while it waits for its answer, else on the unit's state
  (`set_state_base`), so two changes sent at once do not undo each other.
- Once the unit sent its outdoor unit report (0xA5), keeps its power over group 4's; group 1 with the compressor
  stopped sets it to 0.
- Parses the reports the unit sends unasked (0x04: A1, A2, A3, A5, A6) into the state.
- Keeps the current `State`, `Capabilities` and appliance info and tells the entities what changed, by the
  type of response that came in. The state counts as known, so set state can be built from it, once the unit
  has answered with its whole state (C0); its unrequested state report (A0) lacks too much of it.
- Can log every frame as hex (`log_frames`) and offers `mideai.raw_query` and `mideai.raw_frame` actions,
  so the first firmware is a test tool on its own (docs/UART-TESTS.md).

**Rules:** follows ESPHome's rules for components (D-003): no heap after `setup()`, no blocking, timing from
the main loop. The request queue is a fixed array.

**Tests:** written before the code (D-020). The core's tests in `tests/components/mideai_link/` drive it with
their own clock and a fake unit that answers what the link sends, after a delay the test chooses; real frames
from authors_first_dimstal_unit where we have them. Every test runs twice, the second time from shortly before the 32-bit
millisecond clock wraps. The shell's tests in `tests/components/mideai/` use a mock UART and ESPHome's loop
clock (`LoopBlockingGuard`), as ESPHome's ld2450 tests do. Line and branch coverage is 100% (D-019).

## 3. Entity layer

**What it is:** what the user sees in Home Assistant. Maps `State` and `Capabilities` to the ESPHome
climate entity (modes, fan modes, swing modes, presets, custom presets and fan modes), to sensors, binary
sensors, buttons and switches. Turns user requests into commands for the device layer. Follow me is not an action but
the climate entity's `external_sensor`: the entity hands its temperature to the hub. The only actions are the
hub's raw ones (`mideai.raw_frame`, `mideai.raw_query`) and `mideai.start`.

**Rules:** behaves like `midea` for every mode, preset and action `midea` has (D-006). New features are
additions.

**How:** each entity is split like the device layer. Its mapping (`climate/climate_mapping.h`,
`sensor_mapping.h`, `binary_sensor_mapping.h`) is plain functions over the protocol's types: no shell, no core,
no logging, and no ESPHome header but the climate values the climate mapping translates to. The entity class
wires the mapping to the hub. `climate/climate_mapping.h` holds plain functions
between `State`, `Capabilities` and `SetStateCommand` on one side and ESPHome's climate values on the other.
`MideaiClimate` only wires them up: it takes its traits from the capabilities as the hub decided them at boot
(`Mideai::capabilities_used`, D-023), hears the hub's response callbacks, publishes the unit's state, and
sends set state built from the unit's last state (or the set state still waiting, `Link::set_state_base`) plus
the call, so nothing else changes. Leaving dry mode sends fan auto (C-30). Fan speeds are read by range, as units
report speeds between midea's steps. The state comes every second; the entity is
published the first time and then only when something it shows changed.

**Tests:** C++ unit tests of the mapping and of the entity against the hub and a mock UART
(`tests/components/mideai/climate/`), pytest tests of the YAML, and YAML build tests per platform.

The sensors are created by the hub itself, with no YAML of their own (D-021): `mideai_sensors`, a component the
hub loads, makes one sensor per value: the state's (indoor and outdoor temperature, humidity setpoint, error
code, the on and off timers), group 1's (compressor frequency, target frequency, current, voltage, T1 to T4,
discharge temperature), group 2's and 3's (fan speeds), group 4's (energy, energy of this run, power;
`energy_format` on the hub picks the encoding), group 5's (indoor humidity, outdoor fan target, compressor run
times), group 7's (outdoor unit power) and group 11's (louver angles). The technical ones start disabled in Home
Assistant (`DEFAULTS` in `mideai_sensors/__init__.py`). `sensor_mapping.h` says for each which field it shows,
which responses carry it and which group it needs; every sensor makes the hub poll its group, and the link
stops asking for a group the unit leaves unanswered three polls in a row. A sensor is published only when a
response that carries its value comes in, so a group the unit does not answer leaves its sensors unknown, not 0,
and only when the value changed, since the state comes every second.

The binary sensors are made the same way (D-021): `mideai_binary_sensors`, also loaded by the hub, makes one
binary sensor per flag the climate entity does not show already: the state's (error, filter alerts, display,
follow me, Fahrenheit, auxiliary heat, ioniser, power saving, natural wind, dry clean, comfort mode), group 1's
(compressor running, from the frequency), group 2's (water pump), group 5's (defrosting) and the properties'
(self clean, wind on me and off me). `binary_sensor_mapping.h` says for each which flag it shows, which responses
carry it and which group or property it needs. Wind on me and off me are hidden when the unit says it lacks
them (`binary_sensor_offered`, D-023).
A binary sensor sends only what changed by itself, so it is handed every response that carries its flag.

The buttons are made the same way: `mideai_buttons` makes one per action. Self clean: the hub sends set
properties with self clean (0x0039) on, as midea-lan and msmart-ng do, and the self clean binary sensor shows
whether it runs. Filter reset: the hub sends set state as the unit last reported it, with byte 10 bit 7 (C-28).
Each button is shown only when the capabilities offer it (`button_supported`): the hub holds the boot until
the start-up is done and hides the others (D-023). The sensors and binary sensors that a capability speaks for
(`sensor_offered`, `binary_sensor_offered` in their mappings) are hidden the same way, but only when the unit
says it lacks them.

The switches are made the same way: `mideai_switches` makes one per flag that can be set, and each shows the
unit's state as a binary sensor would. Display: the hub sends the display toggle (C-26), which only flips the
display, so the link counts the toggles on their way (`Link::request_display`, `display_on_expected`) and sends
one only when the display will not be as asked once they are done, and only while the unit is on: off, it ignores
the toggle (C-26). Ioniser: the hub sends set state built on
`Link::set_state_base`, with byte 9, 0x20. Each switch is shown only when the capabilities offer it
(`switch_supported`), or always when the hub's `supported_switches` lists it; while it is shown, the binary
sensor of the same flag is hidden (D-023).

The selects are made the same way: `mideai_selects` makes one per louver, vertical and horizontal. The hub sends
set properties with the prompt tone off and the swing angle property (0x0009, 0x000A) as one of five values (1,
25, 50, 75, 100, msmart-ng's `SwingAngle`), and the select shows it at once, as not every unit reports it. The
properties poll asks for the angles on units that list them, and a reported value moves the select to the nearest
position; 0 (swinging) leaves it. Each select is shown only when the capabilities offer it (`louver_supported`), or
always when the hub's `supported_selects` lists it (D-023).
Tests with the shell's, in `tests/components/mideai/`, since the hub loads them.

## 4. Configuration layer

**What it is:** the Python side: the YAML schema, validation, and the code generation that creates and wires
up the C++ objects. A `mideai:` hub holds the UART and the device options and creates the sensors, binary
sensors, buttons, switches and selects; the climate entity is a platform that points at it with `mideai_id` (D-006, D-018, D-021).

Here one dependency runs the other way: the shell's `mideai/__init__.py` imports `mideai_sensors`,
`mideai_binary_sensors`, `mideai_buttons`, `mideai_switches` and `mideai_selects`, so the hub's schema can hold their options and its `to_code` can
create them (D-021). This is how ESPHome creates a hub's child entities, and it stays in Python: it decides what
gets built, not what the C++ uses. The shell's C++ knows none of the entities: they register with
`add_on_response_callback` and ask for the data they need with `add_poll_group` and `add_poll_property`.

**Tests:** YAML `validate.*.yaml` tests.

## Folders

```
esphome/components/
  mideai_protocol/      1. Protocol
  mideai_link/          2. Device: the core, without ESPHome
  mideai/               2. Device: the shell, files directly in this folder
    climate/            3. and 4. Climate entity: C++ and its Python schema
  mideai_sensors/       3. and 4. Sensors, created by the hub
  mideai_binary_sensors/ 3. and 4. Binary sensors, created by the hub
  mideai_buttons/       3. and 4. Buttons, created by the hub
  mideai_switches/      3. and 4. Switches, created by the hub
  mideai_selects/       3. and 4. Selects, created by the hub
tests/components/
  mideai_protocol/      protocol unit tests
  mideai_link/          device core unit tests
  mideai/               device shell unit tests and YAML build tests
```

The configuration layer has no folder of its own: ESPHome expects each `__init__.py` next to the C++ it
configures.

The layers are checked, not just a convention (D-022):

- `script/test` builds each component's tests on their own, so the protocol tests do not compile if a protocol
  file includes anything from `mideai_link` or `mideai`, nor the core's if it includes the shell.
- `script/check_layers.py` (run by `script/lint`, tested in `tests/script/`) holds the rules as one table:
  what each layer may include, which C++ standard headers the plain C++ layers may use, and what they must
  not contain (heap, logging, the clock; for the protocol also virtual functions and state between calls). It
  fails on an include of a layer above, on a relative include such as `"../mideai_link/link.h"`, and
  on a C++ file in a folder that belongs to no layer, so a new component has to be added to the table.
- `script/clang-tidy` (run in CI after `script/test`) runs clang-tidy with ESPHome's `.clang-tidy` over the
  components and their tests, with the headers and defines of the unit test build.

## Where things go

| Question | Layer |
|---|---|
| What does byte 13 of a state response mean? | Protocol |
| Is this frame complete? Is its checksum right? | Device finds the frame; protocol checks it |
| How long to wait for an answer, and how often to retry? | Device core |
| Where do the bytes come from, and what time is it? | Device shell |
| Which climate modes does this unit offer? | Entity, from `Capabilities` |
| Is `supported_presets` a valid option? | Configuration |
