# The switches (layer 3): flags of the unit's state that can be set, created by the mideai hub with no YAML of their
# own, as the buttons (D-021). Shown only on units whose capabilities offer them, or always when the hub's
# supported_switches lists them (D-023). Loaded by mideai.
import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import CONF_DISABLED_BY_DEFAULT, CONF_ID, CONF_NAME

CODEOWNERS = ["@maiksprenger"]
DOMAIN = "mideai_switches"
DEPENDENCIES = ["mideai"]
AUTO_LOAD = ["switch"]

CONF_SWITCHES = "switches"
CONF_SUPPORTED_SWITCHES = "supported_switches"

mideai_switches_ns = cg.esphome_ns.namespace("mideai_switches")
MideaiSwitch = mideai_switches_ns.class_("MideaiSwitch", switch.Switch)
SwitchType = mideai_switches_ns.enum("SwitchType", is_class=True)


def _switch_schema(icon):
    # The unit says what is on: nothing is restored at boot, and the switch is never inverted
    return switch.switch_schema(
        MideaiSwitch, icon=icon, default_restore_mode="DISABLED", block_inverted=True
    )


# key: (SwitchType, schema, the binary sensor of the same flag, hidden while the switch is shown)
SWITCHES = {
    "display": (
        SwitchType.SWITCH_TYPE_DISPLAY,
        _switch_schema("mdi:led-on"),
        "display",
    ),
    "purifier": (
        SwitchType.SWITCH_TYPE_PURIFIER,
        _switch_schema("mdi:air-purifier"),
        "purifier",
    ),
}

# key: (default name, enabled in Home Assistant by default)
DEFAULTS = {
    "display": ("Display", True),
    "purifier": ("Purifier", True),
}


def _default(key):
    name, enabled = DEFAULTS[key]
    return {CONF_NAME: name, CONF_DISABLED_BY_DEFAULT: not enabled}


# The switches, all with their defaults. The hub validates this with an empty dict: users configure none.
def _no_user_config(value):
    if value:
        raise cv.Invalid(
            "mideai creates its switches itself; rename or disable them in Home Assistant, and list those your "
            "unit has but does not report in supported_switches"
        )
    return value


SWITCHES_SCHEMA = cv.All(
    _no_user_config,
    cv.Schema(
        {
            cv.Optional(key, default=_default(key)): schema
            for key, (_, schema, _) in SWITCHES.items()
        }
    ),
)

# For the hub's schema
HUB_SCHEMA = {
    cv.Optional(CONF_SWITCHES, default={}): SWITCHES_SCHEMA,
    # Switches shown whatever the unit's capabilities say: for units that have them but do not list them
    cv.Optional(CONF_SUPPORTED_SWITCHES, default=[]): cv.ensure_list(
        cv.one_of(*SWITCHES, lower=True)
    ),
}


async def to_code_for_hub(hub, config, binary_sensors):
    """Creates every switch for the hub `hub` from the hub's validated `config`. `binary_sensors` is the hub's
    binary sensor config, by key: the binary sensor a switch replaces is hidden while the switch is shown."""
    always = set(config[CONF_SUPPORTED_SWITCHES])
    for key, (switch_type, _, replaced) in SWITCHES.items():
        var = await switch.new_switch(config[CONF_SWITCHES][key])
        cg.add(var.set_parent(hub))
        cg.add(var.set_type(switch_type))
        replaced_var = await cg.get_variable(binary_sensors[replaced][CONF_ID])
        cg.add(var.attach(key in always, replaced_var))
