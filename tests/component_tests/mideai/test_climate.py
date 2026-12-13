"""Tests for the climate platform's YAML: midea's options (D-006), pointing at the hub with mideai_id."""

from collections.abc import Callable
from pathlib import Path

import pytest

from esphome import config_validation as cv
from esphome.components.mideai import climate as mideai_climate


def test_climate_defaults(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The entity finds the only hub; autoconf on and beeper off, as midea."""
    main_cpp = generate_main(component_config_path("climate_defaults.yaml"))

    assert "new(ac_climate) mideai::MideaiClimate();" in main_cpp
    assert "ac_climate->set_parent(ac);" in main_cpp
    assert "ac_climate->set_autoconf(true);" in main_cpp
    assert "ac_climate->set_beeper(false);" in main_cpp
    assert "set_supported_modes" not in main_cpp
    assert "set_supported_custom_presets_static" not in main_cpp


def test_climate_settings(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """Every option reaches the entity."""
    main_cpp = generate_main(component_config_path("climate.yaml"))

    assert "ac_climate->set_beeper(true);" in main_cpp
    assert "ac_climate->set_autoconf(false);" in main_cpp
    assert "ac_climate->set_supported_modes(" in main_cpp
    assert "ac_climate->set_supported_swing_modes(" in main_cpp
    assert "ac_climate->set_supported_presets(" in main_cpp
    assert "ac_climate->set_supported_custom_presets_static(" in main_cpp
    assert "ac_climate->set_supported_custom_fan_modes_static(" in main_cpp
    # Upper case in the YAML, as every ESPHome option; Home Assistant gets them as it writes its own modes
    assert '"Freeze protection"' in main_cpp
    assert '"Silent"' in main_cpp
    assert '"Turbo"' in main_cpp
    assert '"SILENT"' not in main_cpp
    # By speed, as Home Assistant shows them, whatever the YAML's order
    assert main_cpp.index('"Silent"') < main_cpp.index('"Turbo"')


@pytest.mark.parametrize(
    ("key", "value"),
    [
        ("supported_modes", ["AUTO"]),
        ("supported_presets", ["AWAY"]),
        ("supported_swing_modes", ["OFF"]),
        ("custom_presets", ["HOLIDAY"]),
        ("custom_fan_modes", ["QUIET"]),
    ],
)
def test_climate_options_as_midea(key: str, value: list[str]) -> None:
    """Only what midea offers: a mode, preset or fan mode the protocol has no way to send is refused."""
    with pytest.raises(cv.Invalid):
        mideai_climate.CONFIG_SCHEMA({"name": "x", key: value})


def test_climate_external_sensor(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The external sensor reaches the entity, which uses it for follow me."""
    main_cpp = generate_main(component_config_path("climate_external_sensor.yaml"))

    assert "ac_climate->set_external_sensor(room_temperature);" in main_cpp


def test_climate_without_external_sensor(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """No external sensor, no follow me."""
    main_cpp = generate_main(component_config_path("climate_defaults.yaml"))

    assert "set_external_sensor" not in main_cpp
