"""Tests for the buttons the hub creates (mideai_buttons): all of them, with no YAML of their own."""

from collections.abc import Callable
from pathlib import Path

import pytest

from esphome import config_validation as cv
from esphome.components import mideai, mideai_buttons
from esphome.const import CONF_UART_ID
from esphome.core import ID


def test_hub_creates_every_button(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The hub alone creates every button with its default name, its parent and its type."""
    main_cpp = generate_main(component_config_path("defaults.yaml"))

    assert main_cpp.count("mideai_buttons::MideaiButton();") == len(
        mideai_buttons.BUTTONS
    )
    for button_type, _ in mideai_buttons.BUTTONS.values():
        assert f"->set_type({button_type});" in main_cpp
    for name, _ in mideai_buttons.DEFAULTS.values():
        assert f'ESPHOME_PSTR("{name}")' in main_cpp
    created = main_cpp.index("MideaiButton();")
    assert main_cpp.index("->set_parent(ac);", created) < main_cpp.index("->set_type(")


def test_buttons_are_not_configured() -> None:
    """Users configure no buttons: they rename or disable them in Home Assistant."""
    with pytest.raises(cv.Invalid, match="creates its buttons itself"):
        mideai.CONFIG_SCHEMA(
            {CONF_UART_ID: ID("bus"), "buttons": {"self_clean": {"name": "Clean"}}}
        )


def test_defaults_cover_every_button() -> None:
    """Every button has a default name and starts enabled as given."""
    config = mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus")})
    assert set(mideai_buttons.DEFAULTS) == set(mideai_buttons.BUTTONS)
    for key, (name, enabled) in mideai_buttons.DEFAULTS.items():
        assert config["buttons"][key]["name"] == name, key
        assert config["buttons"][key]["disabled_by_default"] is not enabled, key


def test_button_keys_match_the_cpp() -> None:
    """One button per ButtonType in mideai_button.h."""
    header = (Path(mideai_buttons.__file__).parent / "mideai_button.h").read_text()
    types = [
        line.strip().split(" ")[0].rstrip(",")
        for line in header.splitlines()
        if line.strip().startswith("BUTTON_TYPE_") and "COUNT" not in line
    ]
    assert sorted(
        str(t).split("::")[-1] for t, _ in mideai_buttons.BUTTONS.values()
    ) == sorted(types)
