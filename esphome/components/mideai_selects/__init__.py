# The selects (layer 3): the louver positions, created by the mideai hub with no YAML of their own, as the switches
# (D-021). Shown only on units whose capabilities offer them, or always when the hub's supported_selects lists them
# (D-023). Loaded by mideai.
import esphome.codegen as cg
from esphome.components import select
import esphome.config_validation as cv
from esphome.const import CONF_DISABLED_BY_DEFAULT, CONF_NAME

CODEOWNERS = ["@maiksprenger"]
DOMAIN = "mideai_selects"
DEPENDENCIES = ["mideai"]
AUTO_LOAD = ["select"]

CONF_SELECTS = "selects"
CONF_SUPPORTED_SELECTS = "supported_selects"

mideai_selects_ns = cg.esphome_ns.namespace("mideai_selects")
MideaiLouverSelect = mideai_selects_ns.class_("MideaiLouverSelect", select.Select)
LouverAxis = mideai_selects_ns.enum("LouverAxis", is_class=True)

# key: (LouverAxis, schema, options). The options are the five positions of LOUVER_ANGLES in mideai_select.h, in
# order, named as midea-lan names them (1 is up, or left; 100 down, or right).
SELECTS = {
    "vertical_louver": (
        LouverAxis.LOUVER_AXIS_VERTICAL,
        select.select_schema(MideaiLouverSelect, icon="mdi:arrow-up-down"),
        ["Up", "Up middle", "Middle", "Down middle", "Down"],
    ),
    "horizontal_louver": (
        LouverAxis.LOUVER_AXIS_HORIZONTAL,
        select.select_schema(MideaiLouverSelect, icon="mdi:arrow-left-right"),
        ["Left", "Left middle", "Middle", "Right middle", "Right"],
    ),
}

# key: (default name, enabled in Home Assistant by default)
DEFAULTS = {
    "vertical_louver": ("Vertical louver", True),
    "horizontal_louver": ("Horizontal louver", True),
}


def _default(key):
    name, enabled = DEFAULTS[key]
    return {CONF_NAME: name, CONF_DISABLED_BY_DEFAULT: not enabled}


# The selects, all with their defaults. The hub validates this with an empty dict: users configure none.
def _no_user_config(value):
    if value:
        raise cv.Invalid(
            "mideai creates its selects itself; rename or disable them in Home Assistant, and list those your "
            "unit has but does not report in supported_selects"
        )
    return value


SELECTS_SCHEMA = cv.All(
    _no_user_config,
    cv.Schema(
        {
            cv.Optional(key, default=_default(key)): schema
            for key, (_, schema, _) in SELECTS.items()
        }
    ),
)

# For the hub's schema
HUB_SCHEMA = {
    cv.Optional(CONF_SELECTS, default={}): SELECTS_SCHEMA,
    # Selects shown whatever the unit's capabilities say: for units that have them but do not list them
    cv.Optional(CONF_SUPPORTED_SELECTS, default=[]): cv.ensure_list(
        cv.one_of(*SELECTS, lower=True)
    ),
}


async def to_code_for_hub(hub, config):
    """Creates every select for the hub `hub` from the hub's validated `config`."""
    always = set(config[CONF_SUPPORTED_SELECTS])
    for key, (axis, _, options) in SELECTS.items():
        var = await select.new_select(
            config[CONF_SELECTS][key], options=options, fixed_options=True
        )
        cg.add(var.set_parent(hub))
        cg.add(var.set_axis(axis))
        cg.add(var.attach(key in always))
