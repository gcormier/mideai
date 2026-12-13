"""Tests for the switches the hub creates (mideai_switches): all of them, with no YAML of their own but
supported_switches. Ported from maiksprenger/mideai#2 by Greg Cormier."""

from collections.abc import Callable
from pathlib import Path
import re

import pytest

from esphome import config_validation as cv
from esphome.components import mideai, mideai_switches
from esphome.const import CONF_UART_ID
from esphome.core import ID


def test_hub_creates_every_switch(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The hub alone creates every switch with its default name, its parent and its type, shown by the
    capabilities, replacing its binary sensor, and restoring nothing."""
    main_cpp = generate_main(component_config_path("defaults.yaml"))

    assert main_cpp.count("mideai_switches::MideaiSwitch();") == len(
        mideai_switches.SWITCHES
    )
    for switch_type, _, _ in mideai_switches.SWITCHES.values():
        assert f"->set_type({switch_type});" in main_cpp
    for name, _ in mideai_switches.DEFAULTS.values():
        assert f'ESPHOME_PSTR("{name}")' in main_cpp
    assert len(re.findall(r"->attach\(false, \w+\);", main_cpp)) == len(
        mideai_switches.SWITCHES
    )
    created = main_cpp.index("MideaiSwitch();")
    assert main_cpp.index("->set_parent(ac);", created) < main_cpp.index(
        "->attach(", created
    )
    # The unit says what is on: nothing restored
    assert "SWITCH_RESTORE_DISABLED" in main_cpp


def test_supported_switches_are_always_shown(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """A switch listed in supported_switches is shown whatever the capabilities say; the others are not."""
    main_cpp = generate_main(component_config_path("supported_switches.yaml"))

    assert len(re.findall(r"->attach\(true, \w+\);", main_cpp)) == 1
    assert len(re.findall(r"->attach\(false, \w+\);", main_cpp)) == 1


def test_supported_switches_are_checked() -> None:
    """Only switches mideai has can be listed."""
    with pytest.raises(cv.Invalid, match="Unknown value 'beeper'"):
        mideai.CONFIG_SCHEMA(
            {CONF_UART_ID: ID("bus"), "supported_switches": ["beeper"]}
        )


def test_switches_are_not_configured() -> None:
    """Users configure no switches: they rename or disable them in Home Assistant."""
    with pytest.raises(cv.Invalid, match="creates its switches itself"):
        mideai.CONFIG_SCHEMA(
            {CONF_UART_ID: ID("bus"), "switches": {"display": {"name": "Light"}}}
        )


def test_defaults_cover_every_switch() -> None:
    """Every switch has a default name and starts enabled as given; none is listed in supported_switches."""
    config = mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus")})
    assert set(mideai_switches.DEFAULTS) == set(mideai_switches.SWITCHES)
    for key, (name, enabled) in mideai_switches.DEFAULTS.items():
        assert config["switches"][key]["name"] == name, key
        assert config["switches"][key]["disabled_by_default"] is not enabled, key
    assert config["supported_switches"] == []


def test_switch_keys_match_the_cpp() -> None:
    """One switch per SwitchType in mideai_switch.h, each replacing a binary sensor that exists."""
    header = (Path(mideai_switches.__file__).parent / "mideai_switch.h").read_text()
    types = [
        line.strip().split(" ")[0].rstrip(",")
        for line in header.splitlines()
        if line.strip().startswith("SWITCH_TYPE_") and "COUNT" not in line
    ]
    assert sorted(
        str(t).split("::")[-1] for t, _, _ in mideai_switches.SWITCHES.values()
    ) == sorted(types)
    config = mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus")})
    for _, _, replaced in mideai_switches.SWITCHES.values():
        assert replaced in config["binary_sensors"]
