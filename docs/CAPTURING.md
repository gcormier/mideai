# Capturing traces from your unit

`mideai` is tested against frames from real units. If yours is not in [devices.md](devices.md), or something does
not work on it, a trace of what the dongle and your unit say to each other lets it be supported without anyone
else having your unit. This page covers how to record one and send it in.

## What to send

Open an issue at https://github.com/maiksprenger/mideai/issues with:

- The unit: brand, the model of the indoor and the outdoor unit (from their labels), and what it is (split, portable,
  window, cassette).
- The dongle (for example SMLIGHT SLWF-01 Pro) and the ESPHome version.
- The log, as a file: the start-up, a few minutes of polling, and the steps below. Leave out anything that is not a
  `mideai` line (see [Before you send it](#before-you-send-it)).
- A note of what you did and when, with the time each step started: "21:04:10 heat 22 °C with the remote",
  "21:05:30 fan to high". Without it, the frames cannot be matched to what the unit was doing.
- What does not work, if anything, and what you expected.

## Firmware for a capture

Start from the example in the [README](../README.md#using-it) and add this. Keep your own `wifi`, `api` encryption
and so on.

```yaml
logger:
  baud_rate: 0   # the dongle's UART talks to the unit, not to a console
  level: DEBUG   # log_frames logs at DEBUG

mideai:
  id: ac
  uart_id: ac_uart
  log_frames: true      # every frame sent and received, as hex
  start_on_boot: false  # listen only after boot, send nothing until mideai.start

api:
  actions:
    # Starts the communication with the unit, or runs the start-up again
    - action: start
      then:
        - mideai.start: ac
    # A query body, without message id and CRC-8, which mideai adds; it waits for the answer like any request
    - action: raw_query
      variables:
        data: int[]
      then:
        - mideai.raw_query: !lambda "return std::vector<uint8_t>(data.begin(), data.end());"
    # A whole frame, header to checksum, sent once as given
    - action: raw_frame
      variables:
        data: int[]
      then:
        - mideai.raw_frame: !lambda "return std::vector<uint8_t>(data.begin(), data.end());"

button:
  - platform: template
    name: Start mideai
    on_press:
      - mideai.start: ac
```

`start_on_boot: false` is a setting for developers and captures only: the dongle does not wait for the unit's
capabilities at boot, so every entity and every climate mode is shown, whether the unit has it or not. With it the
dongle boots and only listens: it logs whatever the unit sends on its own, and
sends nothing, until you start it. That way the log can be running before the first frame goes out, so the start-up
is in it from the first byte: the dongle introduces itself, asks for the unit's capabilities, then polls. With the
default, `start_on_boot: true`, the start-up happens right at boot, before you can connect to the log.
`mideai.start` also runs the start-up again at any time.

## Recording

1. Flash the firmware above and wait until the dongle shows up in Home Assistant.
2. Start the log and save it to a file, for example:

   ```bash
   esphome logs your-config.yaml --device <dongle address> | tee capture.log
   ```

   The ESPHome Device Builder's log window shows the same; copy it out at the end. Keep it running through all the
   steps below.
3. Wait a minute with the unit untouched, so the log shows what the unit sends on its own.
4. Press **Start mideai** (or call the `start` action). Wait two minutes: the start-up, then every group of
   data `mideai` polls (each every 30 s).
5. Go through the unit's functions with the remote, one at a time, a few seconds apart, noting the time of each:
   on, each mode (cool, heat, dry, fan, auto), the target temperature up and down (also below 17 °C, if the remote
   allows it), each fan speed, the swing settings, turbo, eco, sleep, the display, and off. Then the same from Home
   Assistant, for what the climate entity offers.
6. Anything special your unit has: try it and note it (a function on the remote that `mideai` does not show, an
   error code, defrosting in winter).
7. Stop the log.

A log of 10 to 15 minutes is usually enough. Longer ones help for things that change slowly, such as energy
counters.

## Sending a query or a frame yourself

Sometimes a question is only settled by asking the unit something `mideai` does not ask. The actions above do
that from Home Assistant (Developer tools, Actions, then `ESPHome: <your node>_raw_query`):

```yaml
action: esphome.your_node_raw_query
data:
  data: [0x41, 0x21, 0x01, 0x45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
```

`raw_query` takes the body of a query (frame type 0x03). `mideai` adds the header, the message id, the CRC-8 and
the checksum, queues it ahead of its own polling, and waits for the answer. The answer is in the log and is decoded
like any other. Some bodies worth knowing:

| What | `data` |
|---|---|
| The state | `0x41, 0x81, 0x00, 0xFF` and 16 zeros |
| Group N of data (1, 2, 3, 4, 5, 7, 11; 11 is `0x4B`) | `0x41, 0x21, 0x01, 0x40 + N` and 16 zeros |
| Properties: `0xB1`, how many, then each id low byte first | `0xB1, 0x01, 0x39, 0x00` (self clean) |

`raw_frame` takes a whole frame, from the `0xAA` to the checksum, and sends it once, exactly as given, without
waiting for an answer (an answer is still logged and decoded). It is for experiments with the frame itself, the
header for example; for anything else use `raw_query`. The easiest way is to copy a frame from the log and change
it. The last byte is the checksum: 256 minus the sum of every byte after `0xAA`, modulo 256. The byte before it is
usually the CRC-8 of the payload (from byte 10 up to the CRC itself), which `mideai_protocol::crc8` computes.

Note the time of each query in your list of steps, like the remote steps.

## Reading the log

With `log_frames` every frame is one line, as hex:

```text
[D][mideai:101]: >>> AA 21 AC 00 00 00 00 00 00 03 41 81 00 FF 00 00 ...   sent by the dongle: the state query
[D][mideai:101]: <<< AA 23 AC 00 00 00 00 00 02 03 C0 01 83 66 7F ...      received from the unit: its state
```

A frame that fails its checks is logged as a warning, with the reason: keep those, they matter most. Byte 9 is the
frame type (03 a query and its answer, 02 a command, 04 and 05 sent by the unit on its own) and byte 10 says what it
is: `C0` the state, `C1` group data, `B5` capabilities, `B0` and `B1` properties.

## Before you send it

- Keep only the `mideai` lines, for example `grep mideai capture.log > mideai.log`. The other lines of an ESPHome log
  can show your dongle's IP address, network names and Home Assistant entity names.
- The frames themselves hold nothing personal: the network status the dongle sends the unit (frame type 0D) carries
  a fixed placeholder address (127.0.0.1) and signal, not your dongle's.
- Captures of another module (the unit's own Wi-Fi stick, with a logic analyzer) can hold the unit's serial
  number: the answer to the `90 01 00` query carries it in ASCII, twice. Replace that payload before you share
  it. `mideai` does not ask for it.
- Put the log in the issue as a file, not pasted into the text.

When you are done, set `start_on_boot: true` again (or remove the line) so the unit is driven after every boot,
and `log_frames: false` if you do not need the log.
