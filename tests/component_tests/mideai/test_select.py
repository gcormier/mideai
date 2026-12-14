"""Tests for the selects the hub creates (mideai_selects): the louver positions, with no YAML of their own but
supported_selects. After maiksprenger/mideai#5 by Greg Cormier."""

from collections.abc import Callable
from pathlib import Path
import re

import pytest

from esphome import config_validation as cv
from esphome.components import mideai, mideai_selects
from esphome.const import CONF_UART_ID
from esphome.core import ID


def test_hub_creates_every_select(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The hub alone creates every select with its default name, its options, its parent and its axis, shown by
    the capabilities."""
    main_cpp = generate_main(component_config_path("defaults.yaml"))

    assert main_cpp.count("mideai_selects::MideaiLouverSelect();") == len(
        mideai_selects.SELECTS
    )
    for axis, _, options in mideai_selects.SELECTS.values():
        assert f"->set_axis({axis});" in main_cpp
        for option in options:
            assert f'"{option}"' in main_cpp
    for name, _ in mideai_selects.DEFAULTS.values():
        assert f'ESPHOME_PSTR("{name}")' in main_cpp
    assert len(re.findall(r"->attach\(false\);", main_cpp)) == len(
        mideai_selects.SELECTS
    )
    created = main_cpp.index("MideaiLouverSelect();")
    assert main_cpp.index("->set_parent(ac);", created) < main_cpp.index(
        "->attach(", created
    )


def test_supported_selects_are_always_shown(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """A select listed in supported_selects is shown whatever the capabilities say; the other is not."""
    main_cpp = generate_main(component_config_path("supported_selects.yaml"))

    assert len(re.findall(r"->attach\(true\);", main_cpp)) == 1
    assert len(re.findall(r"->attach\(false\);", main_cpp)) == 1


def test_supported_selects_are_checked() -> None:
    """Only selects mideai has can be listed."""
    with pytest.raises(cv.Invalid, match="Unknown value 'vane'"):
        mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus"), "supported_selects": ["vane"]})


def test_selects_are_not_configured() -> None:
    """Users configure no selects: they rename or disable them in Home Assistant."""
    with pytest.raises(cv.Invalid, match="creates its selects itself"):
        mideai.CONFIG_SCHEMA(
            {
                CONF_UART_ID: ID("bus"),
                "selects": {"vertical_louver": {"name": "Flap"}},
            }
        )


def test_defaults_cover_every_select() -> None:
    """Every select has a default name and starts enabled as given; none is listed in supported_selects."""
    config = mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus")})
    assert set(mideai_selects.DEFAULTS) == set(mideai_selects.SELECTS)
    for key, (name, enabled) in mideai_selects.DEFAULTS.items():
        assert config["selects"][key]["name"] == name, key
        assert config["selects"][key]["disabled_by_default"] is not enabled, key
    assert config["supported_selects"] == []


def test_select_options_match_the_cpp() -> None:
    """One select per LouverAxis in mideai_select.h, each with an option per value of LOUVER_ANGLES."""
    header = (Path(mideai_selects.__file__).parent / "mideai_select.h").read_text()
    axes = [
        line.strip().split(" ")[0].rstrip(",")
        for line in header.splitlines()
        if line.strip().startswith("LOUVER_AXIS_")
    ]
    assert sorted(
        str(axis).split("::")[-1] for axis, _, _ in mideai_selects.SELECTS.values()
    ) == sorted(axes)
    angles = re.search(r"LOUVER_ANGLES\{([^}]*)\}", header).group(1).split(",")
    for _, _, options in mideai_selects.SELECTS.values():
        assert len(options) == len(angles)
