"""Tests of script/check_layers.py: each rule fails on a file that breaks it, and passes on one that keeps it."""

from pathlib import Path
import sys

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "script"))

import check_layers  # noqa: E402

PROTOCOL = "mideai_protocol/frame.cpp"
LINK = "mideai_link/link.cpp"
SHELL = "mideai/mideai.cpp"
CLIMATE = "mideai/climate/mideai_climate.cpp"
CLIMATE_MAPPING = "mideai/climate/climate_mapping.cpp"
SENSORS = "mideai_sensors/mideai_sensors.cpp"
SENSOR_MAPPING = "mideai_sensors/sensor_mapping.cpp"


def problems(tmp_path: Path, file: str, text: str) -> list[str]:
    path = tmp_path / "esphome" / "components" / file
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    return check_layers.check(tmp_path)


def test_this_repository_keeps_the_rules() -> None:
    assert check_layers.check(ROOT) == []


@pytest.mark.parametrize(
    ("file", "text"),
    [
        # The protocol: its own headers and plain C++
        (
            PROTOCOL,
            '#include "frame.h"\n#include "esphome/components/mideai_protocol/state.h"\n#include <cstdint>\n',
        ),
        (
            PROTOCOL,
            "static constexpr uint8_t A = 1;\nstatic const uint8_t TABLE[] = {1};\n",
        ),
        (PROTOCOL, "static bool is_one_of(uint8_t value) {\n  return value;\n}\n"),
        (
            PROTOCOL,
            '// a new frame, std::vector and ESP_LOGD in a comment\nconst char *s = "new std::string";\n',
        ),
        (PROTOCOL, "/* virtual\n   millis() */\n"),
        # The core: the protocol, the frame reader and a listener interface
        (
            LINK,
            '#include "esphome/components/mideai_protocol/frame.h"\n#include "esphome/core/frame_reader.h"\n',
        ),
        (LINK, "class LinkListener {\n  virtual void write() = 0;\n};\n"),
        # The shell: everything below, and ESPHome
        (
            SHELL,
            '#include "esphome/components/mideai_link/link.h"\n#include "esphome/components/uart/uart.h"\n',
        ),
        (SHELL, '#include "mideai.h"\n#include <functional>\n'),
        # An entity: every layer below, its own mapping, ESPHome
        (
            CLIMATE,
            '#include "esphome/components/mideai/mideai.h"\n#include "climate_mapping.h"\n',
        ),
        (
            SENSORS,
            '#include "esphome/components/mideai_link/link.h"\n#include "sensor_mapping.h"\n',
        ),
        (
            SENSORS,
            '#include "esphome/components/mideai_protocol/state.h"\n#include "esphome/core/log.h"\n',
        ),
        # A mapping: the protocol, and the climate values for climate's
        (
            SENSOR_MAPPING,
            '#include "esphome/components/mideai_protocol/response.h"\n#include <cmath>\n',
        ),
        (
            CLIMATE_MAPPING,
            '#include "esphome/components/climate/climate_mode.h"\n#include "esphome/core/optional.h"\n',
        ),
    ],
)
def test_allowed(tmp_path: Path, file: str, text: str) -> None:
    assert problems(tmp_path, file, text) == []


@pytest.mark.parametrize(
    ("file", "text", "expected"),
    [
        # The protocol uses nothing above it, no ESPHome, and only plain C++
        (
            PROTOCOL,
            '#include "esphome/core/helpers.h"\n',
            "may not use ESPHome headers",
        ),
        (
            PROTOCOL,
            '#include "esphome/components/mideai_link/link.h"\n',
            "above or beside the protocol",
        ),
        (PROTOCOL, '#include "../mideai_link/link.h"\n', "full path"),
        (PROTOCOL, "#include <esphome/core/log.h>\n", "angle brackets"),
        (PROTOCOL, "#include <cstdio>\n", "<cstdio>"),
        (PROTOCOL, "#include <vector>\n", "<vector>"),
        (PROTOCOL, "#include <Arduino.h>\n", "<Arduino.h>"),
        (PROTOCOL, "auto *frame = new Frame();\n", "heap allocation (new)"),
        (PROTOCOL, "void *p = malloc(4);\n", "heap allocation"),
        (PROTOCOL, "std::vector<uint8_t> bytes;\n", "an allocating container"),
        (PROTOCOL, "auto p = std::make_unique<Frame>();\n", "heap allocation"),
        (PROTOCOL, 'ESP_LOGD(TAG, "x");\n', "logging"),
        (PROTOCOL, 'printf("x");\n', "logging"),
        (PROTOCOL, "uint32_t now = millis();\n", "the clock"),
        (PROTOCOL, "  virtual void parse();\n", "a virtual function"),
        (PROTOCOL, "  static uint8_t counter = 0;\n", "state between calls"),
        (PROTOCOL, "static Frame last_frame;\n", "state between calls"),
        # The core uses the protocol and the frame reader, nothing of ESPHome or above
        (
            LINK,
            '#include "esphome/core/log.h"\n',
            "other than esphome/core/frame_reader.h",
        ),
        (
            LINK,
            '#include "esphome/components/mideai/mideai.h"\n',
            "above or beside the device core",
        ),
        (
            LINK,
            '#include "esphome/components/mideai_sensors/sensor_mapping.h"\n',
            "above or beside",
        ),
        (LINK, "#include <functional>\n", "<functional>"),
        (LINK, "std::function<void()> callback;\n", "an allocating container"),
        (LINK, "uint32_t now = millis();\n", "the clock"),
        # The shell includes no entity
        (
            SHELL,
            '#include "esphome/components/mideai/climate/mideai_climate.h"\n',
            "above or beside the device shell",
        ),
        (
            SHELL,
            '#include "esphome/components/mideai_sensors/mideai_sensors.h"\n',
            "above or beside",
        ),
        (SHELL, '#include "climate/climate_mapping.h"\n', "full path"),
        # An entity includes no other entity, nor its mapping's sibling entity
        (
            SENSORS,
            '#include "esphome/components/mideai/climate/mideai_climate.h"\n',
            "beside the entity",
        ),
        (
            CLIMATE,
            '#include "esphome/components/mideai_sensors/sensor_mapping.h"\n',
            "beside the entity",
        ),
        (
            CLIMATE,
            '#include "esphome/components/mideai_buttons/mideai_button.h"\n',
            "beside the entity",
        ),
        # A mapping is plain functions over the protocol
        (
            SENSOR_MAPPING,
            '#include "esphome/components/mideai/mideai.h"\n',
            "above or beside an entity mapping",
        ),
        (
            SENSOR_MAPPING,
            '#include "esphome/components/mideai_link/link.h"\n',
            "above or beside an entity mapping",
        ),
        (
            SENSOR_MAPPING,
            '#include "mideai_sensors.h"\n',
            "above or beside an entity mapping",
        ),
        (
            SENSOR_MAPPING,
            '#include "esphome/core/log.h"\n',
            "may not use ESPHome headers",
        ),
        (
            CLIMATE_MAPPING,
            '#include "esphome/components/climate/climate.h"\n',
            "may not use ESPHome headers",
        ),
        (SENSOR_MAPPING, 'ESP_LOGW(TAG, "x");\n', "logging"),
        # A file outside every layer
        ("mideai_switches/switch.cpp", "\n", "belongs to no layer"),
        ("mideai/fan/fan.h", "\n", "belongs to no layer"),
    ],
)
def test_forbidden(tmp_path: Path, file: str, text: str, expected: str) -> None:
    found = problems(tmp_path, file, text)
    assert len(found) == 1, found
    assert found[0].startswith(f"{file}:")
    assert expected in found[0]


def test_main_fails_and_names_the_line(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    problems(tmp_path, PROTOCOL, '#include <cstdint>\n#include "esphome/core/log.h"\n')
    sys.argv = ["check_layers.py", str(tmp_path)]
    assert check_layers.main() == 1
    assert f"{PROTOCOL}:2:" in capsys.readouterr().err


def test_main_passes_on_a_clean_tree(tmp_path: Path) -> None:
    problems(tmp_path, PROTOCOL, "#include <cstdint>\n")
    sys.argv = ["check_layers.py", str(tmp_path)]
    assert check_layers.main() == 0
