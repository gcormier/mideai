# The buttons (layer 3): actions on the unit, created by the mideai hub with no YAML of their own, as the sensors
# (D-021). Loaded by mideai.
import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import CONF_DISABLED_BY_DEFAULT, CONF_NAME

CODEOWNERS = ["@maiksprenger"]
DOMAIN = "mideai_buttons"
DEPENDENCIES = ["mideai"]
AUTO_LOAD = ["button"]

CONF_BUTTONS = "buttons"

mideai_buttons_ns = cg.esphome_ns.namespace("mideai_buttons")
MideaiButton = mideai_buttons_ns.class_("MideaiButton", button.Button)
ButtonType = mideai_buttons_ns.enum("ButtonType", is_class=True)

# key: (ButtonType, schema). Each is shown only on a unit whose capabilities offer it (button_mapping.cpp): the
# hub waits for them at boot and hides the others.
BUTTONS = {
    "self_clean": (
        ButtonType.BUTTON_TYPE_SELF_CLEAN,
        button.button_schema(MideaiButton, icon="mdi:broom"),
    ),
    "filter_reset": (
        ButtonType.BUTTON_TYPE_FILTER_RESET,
        button.button_schema(MideaiButton, icon="mdi:air-filter"),
    ),
}

# key: (default name, enabled in Home Assistant by default)
DEFAULTS = {
    "self_clean": ("Start self clean", True),
    "filter_reset": ("Reset filter reminder", True),
}


def _default(key):
    name, enabled = DEFAULTS[key]
    return {CONF_NAME: name, CONF_DISABLED_BY_DEFAULT: not enabled}


# The buttons, all with their defaults. The hub validates this with an empty dict: users configure none.
def _no_user_config(value):
    if value:
        raise cv.Invalid(
            "mideai creates its buttons itself; rename or disable them in Home Assistant"
        )
    return value


BUTTONS_SCHEMA = cv.All(
    _no_user_config,
    cv.Schema(
        {
            cv.Optional(key, default=_default(key)): schema
            for key, (_, schema) in BUTTONS.items()
        }
    ),
)

# For the hub's schema
HUB_SCHEMA = {
    cv.Optional(CONF_BUTTONS, default={}): BUTTONS_SCHEMA,
}


async def to_code_for_hub(hub, config):
    """Creates every button for the hub `hub` from the hub's validated `config`."""
    for key, (button_type, _) in BUTTONS.items():
        var = await button.new_button(config[CONF_BUTTONS][key])
        cg.add(var.set_parent(hub))
        cg.add(var.set_type(button_type))
        cg.add(var.show_only_when_supported())
