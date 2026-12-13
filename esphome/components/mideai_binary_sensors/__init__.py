# The binary sensors (layer 3): every flag the unit reports that the climate entity does not show, self clean, and
# wind on me and off me (binary_sensor_mapping.h), created by the mideai hub with no YAML of their own, as the sensors (D-021). The
# technical ones start disabled in Home Assistant. Loaded by mideai.
import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_DISABLED_BY_DEFAULT,
    CONF_NAME,
    DEVICE_CLASS_PROBLEM,
    DEVICE_CLASS_RUNNING,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

CODEOWNERS = ["@maiksprenger"]
DOMAIN = "mideai_binary_sensors"
DEPENDENCIES = ["mideai"]
AUTO_LOAD = ["binary_sensor"]

CONF_BINARY_SENSORS = "binary_sensors"
CONF_MIDEAI_BINARY_SENSORS = "mideai_binary_sensors"

mideai_binary_sensors_ns = cg.esphome_ns.namespace("mideai_binary_sensors")
MideaiBinarySensors = mideai_binary_sensors_ns.class_(
    "MideaiBinarySensors", cg.Component
)
BinarySensorType = mideai_binary_sensors_ns.enum("BinarySensorType", is_class=True)


def _diagnostic(icon=None, device_class=None):
    kwargs = {"icon": icon} if icon else {}
    if device_class:
        kwargs["device_class"] = device_class
    return binary_sensor.binary_sensor_schema(
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC, **kwargs
    )


# key: (BinarySensorType, schema). The group each needs is in binary_sensor_mapping.cpp; the C++ asks the hub
# for it. The default name and whether one starts enabled in Home Assistant are in DEFAULTS below.
BINARY_SENSORS = {
    # The state, polled anyway
    "error": (
        BinarySensorType.BINARY_SENSOR_TYPE_ERROR,
        _diagnostic(device_class=DEVICE_CLASS_PROBLEM),
    ),
    "filter_alert": (
        BinarySensorType.BINARY_SENSOR_TYPE_FILTER_ALERT,
        binary_sensor.binary_sensor_schema(
            icon="mdi:air-filter", device_class=DEVICE_CLASS_PROBLEM
        ),
    ),
    "fresh_filter_alert": (
        BinarySensorType.BINARY_SENSOR_TYPE_FRESH_FILTER_ALERT,
        binary_sensor.binary_sensor_schema(
            icon="mdi:air-filter", device_class=DEVICE_CLASS_PROBLEM
        ),
    ),
    "display": (
        BinarySensorType.BINARY_SENSOR_TYPE_DISPLAY,
        _diagnostic(icon="mdi:led-on"),
    ),
    "follow_me": (
        BinarySensorType.BINARY_SENSOR_TYPE_FOLLOW_ME,
        _diagnostic(icon="mdi:home-thermometer"),
    ),
    "fahrenheit": (
        BinarySensorType.BINARY_SENSOR_TYPE_FAHRENHEIT,
        _diagnostic(icon="mdi:temperature-fahrenheit"),
    ),
    "aux_heat": (
        BinarySensorType.BINARY_SENSOR_TYPE_AUX_HEAT,
        _diagnostic(icon="mdi:radiator"),
    ),
    "aux_heat_only": (
        BinarySensorType.BINARY_SENSOR_TYPE_AUX_HEAT_ONLY,
        _diagnostic(icon="mdi:radiator"),
    ),
    "purifier": (
        BinarySensorType.BINARY_SENSOR_TYPE_PURIFIER,
        _diagnostic(icon="mdi:air-purifier"),
    ),
    "power_saving": (
        BinarySensorType.BINARY_SENSOR_TYPE_POWER_SAVING,
        _diagnostic(icon="mdi:leaf"),
    ),
    "natural_wind": (
        BinarySensorType.BINARY_SENSOR_TYPE_NATURAL_WIND,
        _diagnostic(icon="mdi:weather-windy"),
    ),
    # midea-lan's dry, bit 2 of byte 9; what the unit does with it is not checked on a unit
    "dry_clean": (
        BinarySensorType.BINARY_SENSOR_TYPE_DRY_CLEAN,
        _diagnostic(icon="mdi:water-off"),
    ),
    "comfort_mode": (
        BinarySensorType.BINARY_SENSOR_TYPE_COMFORT_MODE,
        _diagnostic(icon="mdi:sofa"),
    ),
    # Group 1
    "compressor_running": (
        BinarySensorType.BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING,
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_RUNNING),
    ),
    # Group 2
    "water_pump": (
        BinarySensorType.BINARY_SENSOR_TYPE_WATER_PUMP,
        _diagnostic(icon="mdi:pump", device_class=DEVICE_CLASS_RUNNING),
    ),
    # Group 5
    "defrost": (
        BinarySensorType.BINARY_SENSOR_TYPE_DEFROST,
        binary_sensor.binary_sensor_schema(icon="mdi:snowflake-melt"),
    ),
    # Properties
    "self_clean": (
        BinarySensorType.BINARY_SENSOR_TYPE_SELF_CLEAN,
        binary_sensor.binary_sensor_schema(
            icon="mdi:broom", device_class=DEVICE_CLASS_RUNNING
        ),
    ),
    # Shown only on units whose capabilities list them (0x0032, 0x0033)
    "wind_on_me": (
        BinarySensorType.BINARY_SENSOR_TYPE_WIND_ON_ME,
        binary_sensor.binary_sensor_schema(icon="mdi:account-arrow-left"),
    ),
    "wind_off_me": (
        BinarySensorType.BINARY_SENSOR_TYPE_WIND_OFF_ME,
        binary_sensor.binary_sensor_schema(icon="mdi:account-arrow-right"),
    ),
}

# key: (default name, enabled in Home Assistant by default). They are polled either way, so an enabled one has a
# value within 30 s.
DEFAULTS = {
    "error": ("Error", True),
    "filter_alert": ("Filter alert", True),
    "fresh_filter_alert": ("Fresh air filter alert", False),
    "display": ("Display", True),
    "follow_me": ("Follow me", True),
    "fahrenheit": ("Fahrenheit", False),
    "aux_heat": ("Auxiliary heat", False),
    "aux_heat_only": ("Auxiliary heat only", False),
    "purifier": ("Purifier", False),
    "power_saving": ("Power saving", False),
    "natural_wind": ("Natural wind", False),
    "dry_clean": ("Dry clean", False),
    "comfort_mode": ("Comfort mode", False),
    "compressor_running": ("Compressor running", True),
    "water_pump": ("Water pump", False),
    "defrost": ("Defrosting", True),
    "self_clean": ("Self clean", True),
    "wind_on_me": ("Wind on me", True),
    "wind_off_me": ("Wind off me", True),
}


def _default(key):
    name, enabled = DEFAULTS[key]
    return {CONF_NAME: name, CONF_DISABLED_BY_DEFAULT: not enabled}


# The binary sensors, all with their defaults. The hub validates this with an empty dict: users configure none.
def _no_user_config(value):
    if value:
        raise cv.Invalid(
            "mideai creates its binary sensors itself; rename or disable them in Home Assistant"
        )
    return value


BINARY_SENSORS_SCHEMA = cv.All(
    _no_user_config,
    cv.Schema(
        {
            cv.Optional(key, default=_default(key)): schema
            for key, (_, schema) in BINARY_SENSORS.items()
        }
    ),
)

# For the hub's schema
HUB_SCHEMA = {
    cv.GenerateID(CONF_MIDEAI_BINARY_SENSORS): cv.declare_id(MideaiBinarySensors),
    cv.Optional(CONF_BINARY_SENSORS, default={}): BINARY_SENSORS_SCHEMA,
}


async def to_code_for_hub(hub, config):
    """Creates every binary sensor for the hub `hub` from the hub's validated `config`."""
    var = cg.new_Pvariable(config[CONF_MIDEAI_BINARY_SENSORS])
    await cg.register_component(var, {})
    cg.add(var.set_parent(hub))
    for key, (binary_sensor_type, _) in BINARY_SENSORS.items():
        sens = await binary_sensor.new_binary_sensor(config[CONF_BINARY_SENSORS][key])
        cg.add(var.set_binary_sensor(binary_sensor_type, sens))
