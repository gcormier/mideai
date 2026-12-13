# UART tests on a real unit

How to send frames to a real unit and capture what it answers, to settle a conflict
([CONFLICTS.md](CONFLICTS.md)) or fill a gap in the test frames ([APPROACH.md](APPROACH.md), "Our own
captures"). Both units in [devices.md](devices.md), `authors_first_dimstal_unit` and `authors_comfee_unit`, are set up for it.
This page is the maintainer's setup; how anyone captures their own unit and sends it in is
[CAPTURING.md](CAPTURING.md).

## Setup

The unit is driven by an SMLIGHT SLWF-01 Pro (ESP8266) on its UART, running `mideai` with the capture additions of
[CAPTURING.md](CAPTURING.md). The firmware config lives in the maintainer's Home Assistant config repository, not here:

- **`log_frames: true`** logs every frame in both directions as hex, one line per frame. `>>>` is sent by the
  dongle, `<<<` is received from the unit.
- **API action `raw_query`** (`data`, a list of bytes) sends any query body. `mideai` appends the message id and
  CRC-8, builds the frame and queues it ahead of its own polling, so it never collides with it, and waits for the
  answer, which is logged and decoded.
- **API action `raw_frame`** (`data`, a list of bytes) writes a whole frame exactly as given, header to checksum, for
  tests of the header bytes. It goes through the same queue, but is not waited for; an answer is logged and decoded.
- **API action `start`** and the **Start mideai** button run the start-up (again); with `start_on_boot: false` the
  dongle only listens after boot until then.

`mideai` keeps polling on its own: the state every second, every group of data every 30 s and the properties the
entities need. Those frames are in the log too.

Units, offsets and the dongle's address are in the Home Assistant config repository. Do not put MAC
addresses, IP addresses or Wi-Fi details into this repository.

## Sending a frame

From Home Assistant, call the device's action, `esphome.<node name>_raw_query`:

```yaml
action: esphome.<node name>_raw_query
data:
  data: [0x41, 0x21, 0x01, 0x45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x04]
```

From Claude, the same goes through the Home Assistant MCP (`ha_call_service`, domain `esphome`).

Group data queries use the layout of MideaUART's power query, which every unit that reports power already
answers: `41 21 01 4N`, 17 zero bytes, `04`. Only the group byte `4N` changes.

| Query | `data` |
|---|---|
| Group 3 | `41 21 01 43` + 17 × `00` + `04` |
| Group 4 (power, as MideaUART sends it) | `41 21 01 44` + 17 × `00` + `04` |
| Group 5 | `41 21 01 45` + 17 × `00` + `04` |

## Reading the log

The dongle runs ESPHome's `web_server`, whose event stream carries the log. Capture it to a file for as long
as the test runs:

```bash
curl -s -N -m 600 http://<dongle address>/events > capture.log
```

Keep only the frames:

```bash
grep '^data: ' capture.log | sed 's/\x1b\[[0-9;]*m//g' | grep -E '\[mideai:[0-9]+\]: (>>>|<<<)'
```

`esphome logs <config>.yaml` or the ESPHome Device Builder show the same lines. The log has no wall-clock time;
write down when each step started, or use the `id:` lines of the event stream, which count milliseconds since
boot.

## Flashing a change

`mideai` needs a newer ESPHome than Home Assistant's Device Builder has, so the firmware is built with this
repository's dev checkout (`script/setup-dev`), from the config repository next to it:

```bash
.esphome-dev/venv/bin/esphome compile ../homeassistant-config/esphome/<config>.yaml
.esphome-dev/venv/bin/esphome upload ../homeassistant-config/esphome/<config>.yaml --device <dongle address>
```

A flash has no undo. Compile first, so a build error never reaches the dongle. Ask the owner before flashing
and before switching the unit on.

## Writing up a test

- Note the unit, the date, what was sent and what the unit was doing (off, heat, cool, defrost).
- Turn the useful frames into tests named after the test, with the frame as hex and a comment that says it
  comes from our own unit (`devices.md`). Add the result under the conflict in `CONFLICTS.md`.
- Leave the unit as it was found.
