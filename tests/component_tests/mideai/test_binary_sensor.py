"""Tests for the binary sensors the hub creates (mideai_binary_sensors): all of them, with no YAML of their own."""

from collections.abc import Callable
from pathlib import Path

import pytest

from esphome import config_validation as cv
from esphome.components import mideai, mideai_binary_sensors
from esphome.const import CONF_UART_ID
from esphome.core import ID


def test_hub_creates_every_binary_sensor(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """The hub alone creates every binary sensor with its default name."""
    main_cpp = generate_main(component_config_path("defaults.yaml"))

    assert "mideai_binary_sensors::MideaiBinarySensors();" in main_cpp
    assert main_cpp.count("->set_binary_sensor(") == len(
        mideai_binary_sensors.BINARY_SENSORS
    )
    for binary_sensor_type, _ in mideai_binary_sensors.BINARY_SENSORS.values():
        assert f"->set_binary_sensor({binary_sensor_type}," in main_cpp
    for name, _ in mideai_binary_sensors.DEFAULTS.values():
        assert f'ESPHOME_PSTR("{name}")' in main_cpp
    # The parent is set before the binary sensors, which ask it for their groups
    created = main_cpp.index("MideaiBinarySensors();")
    assert main_cpp.index("->set_parent(ac);", created) < main_cpp.index(
        "->set_binary_sensor("
    )


def test_binary_sensors_are_not_configured() -> None:
    """Users configure no binary sensors: they rename or disable them in Home Assistant."""
    with pytest.raises(cv.Invalid, match="creates its binary sensors itself"):
        mideai.CONFIG_SCHEMA(
            {
                CONF_UART_ID: ID("bus"),
                "binary_sensors": {"defrost": {"name": "Defrost"}},
            }
        )


def test_defaults_cover_every_binary_sensor() -> None:
    """Every binary sensor has a default name, and the everyday ones start enabled."""
    config = mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus")})
    binary_sensors = config["binary_sensors"]
    assert set(mideai_binary_sensors.DEFAULTS) == set(
        mideai_binary_sensors.BINARY_SENSORS
    )
    assert set(binary_sensors) == set(mideai_binary_sensors.BINARY_SENSORS)
    for key, (name, enabled) in mideai_binary_sensors.DEFAULTS.items():
        assert binary_sensors[key]["name"] == name, key
        assert binary_sensors[key]["disabled_by_default"] is not enabled, key
    for key in ("error", "filter_alert", "defrost", "compressor_running"):
        assert mideai_binary_sensors.DEFAULTS[key][1], key
    for key in ("fahrenheit", "water_pump", "dry_clean"):
        assert not mideai_binary_sensors.DEFAULTS[key][1], key


def test_binary_sensor_keys_match_the_cpp() -> None:
    """One binary sensor per BinarySensorType in binary_sensor_mapping.h."""
    header = (
        Path(mideai_binary_sensors.__file__).parent / "binary_sensor_mapping.h"
    ).read_text()
    types = [
        line.strip().split(" ")[0].rstrip(",")
        for line in header.splitlines()
        if line.strip().startswith("BINARY_SENSOR_TYPE_") and "COUNT" not in line
    ]
    assert sorted(
        str(t).split("::")[-1] for t, _ in mideai_binary_sensors.BINARY_SENSORS.values()
    ) == sorted(types)
