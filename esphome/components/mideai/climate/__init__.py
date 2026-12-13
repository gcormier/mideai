# The climate entity (layer 3): midea's options (D-006), pointing at the mideai hub.
import esphome.codegen as cg
from esphome.components import climate, sensor
from esphome.components.climate import (
    CLIMATE_MODES,
    CLIMATE_PRESETS,
    CLIMATE_SWING_MODES,
)
import esphome.config_validation as cv
from esphome.const import (
    CONF_AUTOCONF,
    CONF_BEEPER,
    CONF_CUSTOM_FAN_MODES,
    CONF_CUSTOM_PRESETS,
    CONF_SUPPORTED_MODES,
    CONF_SUPPORTED_PRESETS,
    CONF_SUPPORTED_SWING_MODES,
)

from .. import CONF_MIDEAI_ID, Mideai, mideai_ns

DEPENDENCIES = ["mideai"]
AUTO_LOAD = ["sensor"]

CONF_EXTERNAL_SENSOR = "external_sensor"

MideaiClimate = mideai_ns.class_(
    "MideaiClimate", climate.Climate, cg.Component, cg.Parented.template(Mideai)
)

# What the protocol can send, as midea offers it
ALLOWED_CLIMATE_MODES = {
    k: CLIMATE_MODES[k] for k in ("HEAT_COOL", "COOL", "HEAT", "DRY", "FAN_ONLY")
}
ALLOWED_CLIMATE_PRESETS = {k: CLIMATE_PRESETS[k] for k in ("ECO", "BOOST", "SLEEP")}
ALLOWED_CLIMATE_SWING_MODES = {
    k: CLIMATE_SWING_MODES[k] for k in ("BOTH", "VERTICAL", "HORIZONTAL")
}
# The YAML's names, upper case as every ESPHome option, and the names Home Assistant gets, written as it writes its
# own modes ("Low"), in the order its pickers show them; as in climate_mapping.cpp
CUSTOM_FAN_MODES = {"SILENT": "Silent", "TURBO": "Turbo"}
CUSTOM_PRESETS = {"FREEZE_PROTECTION": "Freeze protection"}

CONFIG_SCHEMA = (
    climate.climate_schema(MideaiClimate)
    .extend(
        {
            cv.GenerateID(CONF_MIDEAI_ID): cv.use_id(Mideai),
            # Beep on every command sent
            cv.Optional(CONF_BEEPER, default=False): cv.boolean,
            # Add the modes, presets and swing modes the unit reports to the ones listed here
            cv.Optional(CONF_AUTOCONF, default=True): cv.boolean,
            cv.Optional(CONF_SUPPORTED_MODES): cv.ensure_list(
                cv.enum(ALLOWED_CLIMATE_MODES, upper=True)
            ),
            cv.Optional(CONF_SUPPORTED_SWING_MODES): cv.ensure_list(
                cv.enum(ALLOWED_CLIMATE_SWING_MODES, upper=True)
            ),
            cv.Optional(CONF_SUPPORTED_PRESETS): cv.ensure_list(
                cv.enum(ALLOWED_CLIMATE_PRESETS, upper=True)
            ),
            cv.Optional(CONF_CUSTOM_PRESETS): cv.ensure_list(
                cv.one_of(*CUSTOM_PRESETS, upper=True)
            ),
            # The room temperature for the unit to use instead of its own sensor (follow me)
            cv.Optional(CONF_EXTERNAL_SENSOR): cv.use_id(sensor.Sensor),
            cv.Optional(CONF_CUSTOM_FAN_MODES): cv.ensure_list(
                cv.one_of(*CUSTOM_FAN_MODES, upper=True)
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await climate.new_climate(config)
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_MIDEAI_ID])
    cg.add(var.set_beeper(config[CONF_BEEPER]))
    cg.add(var.set_autoconf(config[CONF_AUTOCONF]))
    cg.add_optional(var.set_supported_modes, config.get(CONF_SUPPORTED_MODES))
    cg.add_optional(
        var.set_supported_swing_modes, config.get(CONF_SUPPORTED_SWING_MODES)
    )
    cg.add_optional(var.set_supported_presets, config.get(CONF_SUPPORTED_PRESETS))
    if CONF_EXTERNAL_SENSOR in config:
        external_sensor = await cg.get_variable(config[CONF_EXTERNAL_SENSOR])
        cg.add(var.set_external_sensor(external_sensor))
    presets = config.get(CONF_CUSTOM_PRESETS, [])
    climate.set_custom_presets(
        var, [name for key, name in CUSTOM_PRESETS.items() if key in presets]
    )
    fan_modes = config.get(CONF_CUSTOM_FAN_MODES, [])
    climate.set_custom_fan_modes(
        var, [name for key, name in CUSTOM_FAN_MODES.items() if key in fan_modes]
    )
