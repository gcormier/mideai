# mideai

> **Current state:** alpha, testing possible, you're welcome to contact @maiksprenger. Is running on the authors aircon fine. First version of layers are ready, with 400+ tests. Loads of tiny things to look at (see TODO.md) No promises of a stable API yet.

AI-built, feature-complete, native ESPhome component to drive Midea-built aircons, built and tested against hundreds of traces.

An alternative to ESPHome's `midea` component that does not depend on external libraries. It keeps every feature of
`midea`, but its YAML is laid out differently (see [TODO.md](TODO.md) for the migration notes still to write). The aim is to propose it to ESPHome. How it is built is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md),
and why in [docs/DECISIONS.md](docs/DECISIONS.md). How it is developed (tests first, protocol first, frames from other
projects and real units) is in [docs/APPROACH.md](docs/APPROACH.md). Units known to work are in
[docs/devices.md](docs/devices.md).

## Features

- 100% test coverage, CI, tested against hundreds of traces from other projects and our own
- native and modern ESPhome component
- iECO support
- all sensor data available (see below)
- Self clean: start it from Home Assistant with a button, and see when it runs
- Feed any room temperature to the aircon - they run more efficiently, the room actually gets to the desired temperature, and the compressor runs more steadily. It's called "Follow me" support, and this component can do it via the dongle, no infrared necessary!
- Support for the full temperature range, down to 16 °C where the unit allows it
- Great auto-configuration, no YAML needed: modes, presets, swing modes and the silent and turbo fan speeds come
  from what the unit reports, and the entities it lacks are hidden
- Anything missing? Create an issue!

### Sensors

```yaml
mideai:
  energy_format: binary  # bcd (the default), binary, mixed, binary_centi or bcd_energy_binary_power
```

| Sensor | What |
| ------ | ---- |
| `indoor_temperature` | Room temperature at the indoor unit, in tenths |
| `outdoor_temperature` | Outdoor temperature, in tenths |
| `humidity_setpoint` | Target humidity |
| `error_code` | The unit's error code |
| `power_on_timer`, `power_off_timer` | Minutes left on the on and off timers, as set with the remote |
| `compressor_frequency`, `compressor_target_frequency` | Compressor frequency, actual and target |
| `compressor_current`, `compressor_voltage` | Compressor current and voltage |
| `indoor_ambient_temperature`, `indoor_coil_temperature` | T1 and T2 |
| `outdoor_coil_temperature`, `outdoor_ambient_temperature` | T3 and T4 |
| `discharge_temperature` | Compressor discharge temperature (TP) |
| `indoor_fan_actual_speed`, `indoor_fan_target_speed` | Indoor fan speed, actual and target, in RPM |
| `outdoor_fan_actual_speed` | Outdoor fan speed, actual, in RPM |
| `outdoor_fan_target_speed` | Outdoor fan speed, target, in RPM |
| `energy`, `current_energy`, `power` | Total energy, energy of this run, power (`energy_format` picks the encoding) |
| `indoor_humidity` | Room humidity, on units with a sensor |
| `compressor_runtime`, `compressor_hours` | Compressor run time this run, and in total |
| `outdoor_unit_power` | Power of the outdoor unit |
| `horizontal_louver_angle`, `vertical_louver_angle` | Louver angles |

### Binary sensors

On or off: the flags the unit reports that the climate entity does not show already. Created the same way.

| Binary sensor | What |
| ------------- | ---- |
| `error` | The unit reports an error (the error code is not 0) |
| `filter_alert`, `fresh_filter_alert` | The filter, or the fresh air filter, needs cleaning |
| `display` | The unit's display is lit; hidden while the `display` switch is shown |
| `follow_me` | The unit uses the temperature it is sent (follow me) |
| `fahrenheit` | The unit's display shows Fahrenheit |
| `aux_heat`, `aux_heat_only` | Electric auxiliary heat is on, or heats alone |
| `ioniser` | The ioniser is on; hidden while the `ioniser` switch is shown |
| `power_saving`, `natural_wind`, `comfort_mode` | These functions are on, on units that have them |
| `dry_clean` | The unit's dry flag (byte 9, bit 2), meaning not checked yet |
| `compressor_running` | The compressor runs (its frequency is not 0) |
| `water_pump` | The condensate pump runs |
| `defrost` | The outdoor unit is defrosting |
| `self_clean` | Self clean runs (asked for every 30 s) |
| `wind_on_me`, `wind_off_me` | The airflow follows, or avoids, the person the unit sees; hidden on units that say they lack it |

### Buttons

| Button | What |
| ------ | ---- |
| `self_clean` | Starts self clean |
| `filter_reset` | Clears the unit's filter reminder |

A button is shown only on units whose capabilities offer it: self clean (capability 0x0039) and a filter reminder
(0x0217).

### Switches

| Switch | What |
| ------ | ---- |
| `display` | The front display, switched with the display toggle; only while the unit is on, as it ignores it when off |
| `ioniser` | The ioniser (anion generator, msmart-ng's purifier) |

A switch shows what the unit reports, and moves once the unit has taken the change. It is shown only on units whose
capabilities offer it: display control (0x0224) and an ioniser (0x021E). While it is shown, the binary sensor of
the same name is hidden, as the switch shows the same.

Some units have a switch they do not list: the display toggle works on units that do not report display control.
If yours does, list it, and it is shown whatever the unit reports:

```yaml
mideai:
  supported_switches: [display]
```

### Selects

| Select | What |
| ------ | ---- |
| `vertical_louver` | Moves the louver up and down to one of five positions, from Up to Down, which stops its swing |
| `horizontal_louver` | The same left and right, from Left to Right |

A select is shown only on units whose capabilities list the louver position: vertical (0x0009) and horizontal
(0x000A). It shows the position as soon as it is sent, as not every unit reports it; a unit that does moves it
to what it reports, also after a change with the remote. While the louver swings, and after the swing is
switched off again, the unit reports no position, and the select keeps the last one. Some units list a louver
they cannot move (docs/devices.md): disable its select in Home Assistant. A unit that moves its louvers without
listing them gets them with:

```yaml
mideai:
  supported_selects: [vertical_louver, horizontal_louver]
```

## Entities the unit does not offer

To know what a unit offers, `mideai` waits at boot until it has sent its capabilities, a few seconds and at most
10, before Wi-Fi starts. Then it hides the buttons, switches and selects the unit does not list, and the sensors it says it lacks:

| Hidden | When the unit's capabilities say |
| ------ | -------------------------------- |
| `humidity_setpoint` | no humidity setting (0x021F is 0) |
| `self_clean` binary sensor | no self clean (0x0039 is not 1) |
| `ioniser` | no ioniser (0x021E is not 1) |
| `aux_heat`, `aux_heat_only` | no electric heater (0x0219 is not 1) and no aux mode (0x0214) |

A sensor the unit does not mention stays: better a sensor too many than one too few. The climate entity gets the
modes, presets, swing modes and silent and turbo fan the unit reports in the same way (`autoconf`). When the
capabilities are not known by then (the unit does not answer in time, or `start_on_boot: false`), every entity is
shown, and the climate entity offers every mode, preset, swing mode and fan speed `mideai` can send. This is decided once per boot.

`start_on_boot: false` is for developers only: the dongle only listens after boot and sends nothing until
`mideai.start` (see [docs/CAPTURING.md](docs/CAPTURING.md)). It skips the wait, so it shows everything, whether
the unit has it or not.

## Using it

`mideai` is not in ESPHome yet, so you pull it into your own ESPHome config straight from this repository with
[`external_components`](https://esphome.io/components/external_components.html). Nothing to install: ESPHome clones
it when you compile. It replaces `midea`, so do not use both for the same unit.

A complete example for the [SMLIGHT SLWF-01](https://smlight.tech/product/slwf-01) dongle (an ESP8266). Change the
names to yours:

```yaml
esphome:
  name: aircon

esp8266:
  board: esp12e

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

api:

logger:
  baud_rate: 0  # the hardware UART talks to the AC

external_components:
  - source: github://maiksprenger/mideai@main  # every component in it: mideai loads the ones it needs

uart:
  id: ac_uart
  tx_pin: GPIO12
  rx_pin: GPIO14
  baud_rate: 9600  # every Midea unit; checked at validation

mideai:
  uart_id: ac_uart
  energy_format: bcd  # the default; see Sensors above if the energy readings look wrong

# The room temperature for the unit to follow (optional), from any sensor
sensor:
  - platform: homeassistant
    id: room_temperature
    entity_id: sensor.living_room_temperature

climate:
  - platform: mideai
    name: Air conditioner
    external_sensor: room_temperature  # follow me, leave out if you do not want it
    beeper: false
```

Every sensor, binary sensor, button, switch and select in the tables above is created by the `mideai:` block with no further YAML,
and the technical ones start disabled in Home Assistant. The climate entity offers the modes, presets and swing modes the unit
reports at boot (`autoconf`, on by default), silent and turbo fan when it reports them, and fan only and sleep,
which every unit has: nothing to list. `supported_modes`, `supported_presets`, `supported_swing_modes`,
`custom_fan_modes` and `custom_presets` are there only for a unit that does not report everything it has: what they
list is added to what it reports.

The pins are those of the SLWF-01 Pro v2.1. With another ESP8266 or an ESP32 board, use the pins your unit is wired to.

To follow a branch or a release instead of `main`, change `@main` to `@<branch>` or `@<tag>`. While this is alpha,
pinning a commit (`@<commit>`) keeps a later change from surprising you. If something is off, or your
unit is not in [docs/devices.md](docs/devices.md) yet, [docs/CAPTURING.md](docs/CAPTURING.md) shows how to capture its
frames from boot and send them in an issue.

## Development

Needs `git` and [`uv`](https://docs.astral.sh/uv/).

```bash
script/setup-dev   # clone ESPHome into .esphome-dev/ and link this repository's files into it
script/test        # build and run the C++ unit tests with ESPHome's runner
script/coverage    # the same tests, measured: fails below 100% of lines and branches
script/format      # format C++ and Python as script/lint checks it: use this, not clang-format by hand
script/lint        # ruff and clang-format, using ESPHome's configs, and the layer rules (script/check_layers.py)
script/clang-tidy  # clang-tidy with ESPHome's checks, after script/test
```

Needs to be compiled against dev version of ESPHome, requires features that will only be released in the first 2027 release.
Runs on ESP32 (Arduino and ESP-IDF) and ESP8266.

## Standing on the shoulders of giants

This component stands on years of reverse engineering by other people. Thank you to:

- **[msmart-ng](https://github.com/mill1000/midea-msmart)** by Tucker Kern ([@mill1000](https://github.com/mill1000)),
  the main reference for the protocol and the source of most of our test frames. It continues
  [mac-zhou/midea-msmart](https://github.com/mac-zhou/midea-msmart) by Mac Zhou
  ([@mac-zhou](https://github.com/mac-zhou)), with earlier work by Colin Kuebler ([@kueblc](https://github.com/kueblc))
  and [NeoAcheron](https://github.com/NeoAcheron).
- **[midea-lan](https://github.com/wuwentao/midea-lan)** by Wentao Wu ([@wuwentao](https://github.com/wuwentao)),
  the second source of our test frames, with many captured from real units. It continues
  [midea-local](https://github.com/chemelli74/midea-local) and George Zhao's
  ([@georgezhao2010](https://github.com/georgezhao2010)) original midea_ac_lan.
- **[node-mideahvac](https://github.com/reneklootwijk/node-mideahvac)** and
  **[midea-uart](https://github.com/reneklootwijk/midea-uart)** by René Klootwijk
  ([@reneklootwijk](https://github.com/reneklootwijk)), for the UART handshake, the network status byte by byte,
  and test frames.
- **[MideaUART](https://github.com/dudanov/MideaUART)** and ESPHome's **`midea`** component by Sergey Dudanov
  ([@dudanov](https://github.com/dudanov)), which brought Midea air conditioners to ESPHome and define the behaviour
  `mideai` keeps.
- The projects these build on: [NeoAcheron/midea-ac-py](https://github.com/NeoAcheron/midea-ac-py),
  [andersonshatch/midea-ac-py](https://github.com/andersonshatch/midea-ac-py),
  [yitsushi/midea-air-condition](https://github.com/yitsushi/midea-air-condition).
- ESPHome's **`midea_portasplit`** component by [@Fexiven](https://github.com/Fexiven), for the PortaSplit protocol.
- **[blaueis-hvacshark](https://github.com/fabcoded/blaueis-hvacshark)** and
  **[blaueis-hvacshark-traces](https://github.com/fabcoded/blaueis-hvacshark-traces)** by Fabian Schwamborn
  ([@fabcoded](https://github.com/fabcoded)), for logic analyzer captures and their analysis. Its captures of an
  original Midea Wi-Fi module talking to its unit settled how `mideai` fills the frame header and the network
  status, where every library disagreed. His analysis of follow me in
  [dudanov/MideaUART#60](https://github.com/dudanov/MideaUART/pull/60), from the stock Wi-Fi stick and the wall
  controller, shapes how `mideai` switches follow me on and off.
- [@voidpointertonull](https://github.com/voidpointertonull), for pointing out in
  [dudanov/MideaUART#60](https://github.com/dudanov/MideaUART/pull/60) that the official way to start follow me is to
  set the temperature source with the 0x40 command first.
- [@WookyDO](https://github.com/WookyDO), for testing follow me on a Bosch Climate 7000i and sharing the frames
  ([dudanov/MideaUART#60](https://github.com/dudanov/MideaUART/pull/60)).
- Greg Cormier ([@gcormier](https://github.com/gcormier)), for the first pull requests from outside, and the
  first person brave enough to flash this.
- Everyone who posted frames and logs from their units in the issues of
  [midea-msmart](https://github.com/mill1000/midea-msmart/issues) and
  [midea-ac-py](https://github.com/mill1000/midea-ac-py/issues). Each test names the issue its frame came from.
- **[ESPHome](https://esphome.io)** and its maintainers, for the framework and the test and lint tooling we reuse.
- [smlight](https://smlight.tech/) for their amazing SLWF-01 dongle that got me hooked on all this.

[midea_ac_lan](https://github.com/wuwentao/midea_ac_lan), Wentao Wu's Home Assistant integration on midea-lan,
is the source of real group 5 frames from two units, thanked here with midea-lan.
[midea-local](https://github.com/chemelli74/midea-local), thanked above with midea-lan, was read for the frame
header (C-17), and its filter reset test is ported; the rest of its tests are in midea-lan.

Open work is listed in [TODO.md](TODO.md).

## License

Same as ESPHome: MIT for Python and other files, GPLv3 for C++. See [LICENSE](LICENSE).
