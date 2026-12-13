"""Tests for the mideai hub's YAML (D-018, D-020): the settings reach the shell, the UART is checked, and
the raw actions call the shell."""

from collections.abc import Callable
from pathlib import Path

import pytest

from esphome import config_validation as cv
from esphome.components import mideai
from esphome.config import Config
from esphome.const import CONF_BAUD_RATE, CONF_ID, CONF_UART_ID, PlatformFramework
from esphome.core import ID
from tests.component_tests.types import SetCoreConfigCallable


def test_defaults(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """Without settings the hub keeps its defaults: 1000 ms timeout, 300 ms gap, 3 attempts, 1 s polling."""
    main_cpp = generate_main(component_config_path("defaults.yaml"))

    assert "new(ac) mideai::Mideai();" in main_cpp
    assert "App.register_component_(ac" in main_cpp
    assert "ac->set_uart_parent(ac_uart);" in main_cpp
    assert "ac->set_timeout(1000);" in main_cpp
    assert "ac->set_frame_gap(300);" in main_cpp
    assert "ac->set_num_attempts(3);" in main_cpp
    assert main_cpp.count("ac->set_update_interval(1000);") == 1
    assert "set_log_frames" not in main_cpp
    assert "set_start_on_boot" not in main_cpp


def test_settings(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """Every setting reaches the shell's setter."""
    main_cpp = generate_main(component_config_path("settings.yaml"))

    assert "ac->set_timeout(150);" in main_cpp
    assert "ac->set_frame_gap(80);" in main_cpp
    assert "ac->set_num_attempts(5);" in main_cpp
    assert "ac->set_update_interval(2000);" in main_cpp
    assert "ac->set_log_frames(true);" in main_cpp
    assert "ac->set_start_on_boot(false);" in main_cpp


def test_raw_actions(
    generate_main: Callable[[str | Path], str],
    component_config_path: Callable[[str], Path],
) -> None:
    """raw_frame sends bytes as given; raw_query gets a body, as a list or from a lambda."""
    main_cpp = generate_main(component_config_path("raw_actions.yaml"))

    assert "->send_raw_frame(" in main_cpp
    assert main_cpp.count("->send_raw_query(") == 2
    assert (
        "{0xAA, 0x0B, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00}"
        in main_cpp
    )
    assert "{0x41, 0x21, 0x01, 0x45}" in main_cpp
    assert "ac->start();" in main_cpp


@pytest.mark.parametrize(
    ("key", "value"),
    [
        ("num_attempts", 0),
        ("num_attempts", 11),
        ("timeout", "0ms"),
        ("update_interval", "0ms"),
        ("frame_gap", "-1ms"),
    ],
)
def test_settings_out_of_range(key: str, value: object) -> None:
    """A request must be sent at least once and waited for; polling needs an interval."""
    with pytest.raises(cv.Invalid):
        mideai.CONFIG_SCHEMA({CONF_UART_ID: ID("bus"), key: value})


def _full_config(baud_rate: int) -> Config:
    full = Config()
    full["uart"] = [{CONF_ID: ID("bus"), CONF_BAUD_RATE: baud_rate}]
    full.declare_ids.append((full["uart"][0][CONF_ID], ["uart", 0, CONF_ID]))
    return full


def test_needs_9600_baud(set_core_config: SetCoreConfigCallable) -> None:
    """Every Midea unit talks at 9600 baud, 8N1."""
    set_core_config(PlatformFramework.ESP32_IDF, full_config=_full_config(115200))
    with pytest.raises(cv.Invalid, match="baud rate 9600"):
        mideai.FINAL_VALIDATE_SCHEMA({CONF_UART_ID: ID("bus")})
