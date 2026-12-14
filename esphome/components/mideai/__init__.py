# The device layer's ESPHome shell (D-020): the hub that owns the UART and drives mideai_link (D-018).
from esphome import automation
import esphome.codegen as cg
from esphome.components import (
    mideai_binary_sensors,
    mideai_buttons,
    mideai_selects,
    mideai_sensors,
    mideai_switches,
    uart,
)
import esphome.config_validation as cv
from esphome.const import (
    CONF_DATA,
    CONF_ID,
    CONF_NUM_ATTEMPTS,
    CONF_TIMEOUT,
    CONF_UPDATE_INTERVAL,
)

CODEOWNERS = ["@maiksprenger"]
DOMAIN = "mideai"
DEPENDENCIES = ["uart"]
AUTO_LOAD = [
    "mideai_protocol",
    "mideai_link",
    "sensor",
    "mideai_sensors",
    "binary_sensor",
    "mideai_binary_sensors",
    "button",
    "mideai_buttons",
    "switch",
    "mideai_switches",
    "select",
    "mideai_selects",
]

CONF_FRAME_GAP = "frame_gap"
CONF_LOG_FRAMES = "log_frames"
CONF_MIDEAI_ID = "mideai_id"
CONF_START_ON_BOOT = "start_on_boot"

mideai_ns = cg.esphome_ns.namespace("mideai")
Mideai = mideai_ns.class_("Mideai", cg.Component, uart.UARTDevice)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Mideai),
            # How long a request waits for its answer, from the end of the frame on the wire
            cv.Optional(CONF_TIMEOUT, default="1000ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(milliseconds=1)),
            ),
            # The quiet time between the end of one frame and the start of the next
            cv.Optional(
                CONF_FRAME_GAP, default="300ms"
            ): cv.positive_time_period_milliseconds,
            # How often a request is sent before it is given up
            cv.Optional(CONF_NUM_ATTEMPTS, default=3): cv.int_range(min=1, max=10),
            # How often the state is polled
            cv.Optional(CONF_UPDATE_INTERVAL, default="1s"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(milliseconds=1)),
            ),
            # Log every frame sent and received as hex
            cv.Optional(CONF_LOG_FRAMES, default=False): cv.boolean,
            # false, for developers only: only listen after boot, and send nothing until mideai.start. The
            # capabilities are not known at boot, so every entity and climate mode is shown (D-023)
            cv.Optional(CONF_START_ON_BOOT, default=True): cv.boolean,
        }
    )
    # Every sensor, created here (mideai_sensors), and energy_format
    .extend(mideai_sensors.HUB_SCHEMA)
    # Every binary sensor, created here (mideai_binary_sensors)
    .extend(mideai_binary_sensors.HUB_SCHEMA)
    # Every button, created here (mideai_buttons)
    .extend(mideai_buttons.HUB_SCHEMA)
    # Every switch, created here (mideai_switches), and supported_switches
    .extend(mideai_switches.HUB_SCHEMA)
    # Every select, created here (mideai_selects), and supported_selects
    .extend(mideai_selects.HUB_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

# Every Midea unit talks at 9600 baud, 8N1
FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "mideai",
    baud_rate=9600,
    require_tx=True,
    require_rx=True,
    framing=uart.Framing.F_8N1,
)


async def to_code(config):
    var = await uart.new_uart_component(config)
    cg.add(var.set_timeout(config[CONF_TIMEOUT]))
    cg.add(var.set_frame_gap(config[CONF_FRAME_GAP]))
    cg.add(var.set_num_attempts(config[CONF_NUM_ATTEMPTS]))
    if config[CONF_LOG_FRAMES]:
        cg.add(var.set_log_frames(True))
    if not config[CONF_START_ON_BOOT]:
        cg.add(var.set_start_on_boot(False))
    await mideai_sensors.to_code_for_hub(var, config)
    await mideai_binary_sensors.to_code_for_hub(var, config)
    await mideai_buttons.to_code_for_hub(var, config)
    await mideai_switches.to_code_for_hub(
        var, config, config[mideai_binary_sensors.CONF_BINARY_SENSORS]
    )
    await mideai_selects.to_code_for_hub(var, config)


def _raw_action_schema():
    return cv.maybe_simple_value(
        {
            cv.GenerateID(): cv.use_id(Mideai),
            cv.Required(CONF_DATA): cv.templatable(cv.ensure_list(cv.hex_uint8_t)),
        },
        key=CONF_DATA,
    )


# Bytes sent once as given, for experiments: the answer, if any, is logged and parsed
automation.register_apply_action(
    "mideai.raw_frame",
    _raw_action_schema(),
    automation.ApplyBytes(CONF_DATA, "send_raw_frame({})"),
)

# A query body: the message id and CRC-8 are added, and it waits for its answer like any request
automation.register_apply_action(
    "mideai.raw_query",
    _raw_action_schema(),
    automation.ApplyBytes(CONF_DATA, "send_raw_query({})"),
)


# Starts the communication with the unit (start_on_boot: false), or runs the start-up again
automation.register_apply_action(
    "mideai.start",
    cv.maybe_simple_value({cv.GenerateID(): cv.use_id(Mideai)}, key=CONF_ID),
    automation.ApplyCall("start()"),
)
