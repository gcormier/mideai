#!/usr/bin/env python3
"""Check that each layer of the C++ code includes and uses only what it may (docs/ARCHITECTURE.md).

A layer may use any layer below it, never one above it or beside it. On top of that:

- The protocol (mideai_protocol, D-005, D-015) and the device core (mideai_link, D-020) are plain C++: no
  ESPHome header (the core may use the frame reader, D-014), only an allowed list of C++ standard headers, no
  heap, no logging, no clock. The protocol has no virtual functions and keeps no state between calls.
- The device shell (files directly in mideai/) includes no entity.
- An entity component includes no other entity component.
- The mapping files of the entities (*_mapping.h/.cpp) are plain functions over the protocol: no shell, no
  core, no logging, and no ESPHome header but the climate values climate_mapping translates to.
- Every include of one of our files names it by its full path, or by its bare name in the same folder.
- Every C++ file under esphome/components/mideai* belongs to a layer, so a new folder is not left unchecked.

Usage: script/check_layers.py [root]   (root defaults to this repository)
"""

from collections.abc import Iterable
from dataclasses import dataclass, field
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent.parent

# The C++ standard headers plain C++ layers may include: no I/O, threads, clocks or allocating containers
PLAIN_STD = frozenset(
    {
        "algorithm",
        "array",
        "cmath",
        "cstddef",
        "cstdint",
        "cstring",
        "initializer_list",
        "iterator",
        "limits",
        "optional",
        "type_traits",
        "utility",
    }
)

# Tokens no plain C++ layer may contain, outside comments and strings: what they mean, by pattern
HEAP = {
    r"\bnew\s+[A-Za-z_(]": "heap allocation (new)",
    r"\b(malloc|calloc|realloc|free)\s*\(": "heap allocation",
    r"\bstd::(vector|string|function|map|unordered_map|set|unordered_set|list|deque)\b": "an allocating container",
    r"\bstd::(unique_ptr|shared_ptr|make_unique|make_shared)\b": "heap allocation",
}
NO_LOG_NO_CLOCK = {
    r"\bESP_LOG[A-Z]*\b": "logging",
    r"\b(printf|puts|std::cout|std::cerr)\b": "logging",
    r"\b(millis|micros|delay|delayMicroseconds)\s*\(": "the clock",
}
# A function-scope or file-scope variable that outlives the call: static, not const or constexpr
STATE_BETWEEN_CALLS = {
    r"^\s*static\s+(?!constexpr\b|const\b|inline\b)[\w:<>, ]+?[\s*&]\w+\s*(=|;|\{|\[)": "state between calls (a "
    "static variable)",
}
NO_VIRTUAL = {r"\bvirtual\b": "a virtual function"}

ENTITIES = (
    "mideai/climate",
    "mideai_sensors",
    "mideai_binary_sensors",
    "mideai_buttons",
)
OURS = re.compile(r"^esphome/components/(mideai[a-z_]*(?:/[a-z_]+)?)/[^/]+$")


@dataclass(frozen=True)
class Layer:
    name: str
    # Folders under esphome/components (files directly in them), or single files
    paths: tuple[str, ...]
    # Our folders this layer may include from: the rest of ours is above or beside it
    may_include: tuple[str, ...]
    # ESPHome headers (outside our folders) it may include; None: any
    esphome: tuple[str, ...] | None = None
    # C++ standard headers it may include in angle brackets; None: any
    std: frozenset[str] | None = None
    forbidden: dict[str, str] = field(default_factory=dict)


PROTOCOL = "mideai_protocol"
LINK = "mideai_link"
SHELL = "mideai"
MAPPINGS = (
    "mideai/climate/climate_mapping",
    "mideai_sensors/sensor_mapping",
    "mideai_binary_sensors/binary_sensor_mapping",
)

LAYERS: tuple[Layer, ...] = (
    Layer(
        "the protocol (D-005)",
        (PROTOCOL,),
        (PROTOCOL,),
        esphome=(),
        std=PLAIN_STD,
        forbidden={**HEAP, **NO_LOG_NO_CLOCK, **STATE_BETWEEN_CALLS, **NO_VIRTUAL},
    ),
    Layer(
        "the device core (D-020)",
        (LINK,),
        (PROTOCOL, LINK),
        esphome=("esphome/core/frame_reader.h",),
        std=PLAIN_STD,
        forbidden={**HEAP, **NO_LOG_NO_CLOCK},
    ),
    Layer("the device shell", (SHELL,), (PROTOCOL, LINK, SHELL)),
    Layer(
        "an entity mapping",
        MAPPINGS,
        (PROTOCOL,),
        esphome=(
            "esphome/components/climate/climate_mode.h",
            "esphome/components/climate/climate_traits.h",
            "esphome/core/optional.h",
        ),
        forbidden=NO_LOG_NO_CLOCK,
    ),
    # Each entity component may use the layers below it and its own folder, never another entity
    *(
        Layer(f"the entity {entity}", (entity,), (PROTOCOL, LINK, SHELL, entity))
        for entity in ENTITIES
    ),
)

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')


def layer_of(relative: str) -> Layer | None:
    """The layer of a file, by its path under esphome/components. A mapping file is matched before its folder."""
    stem = relative.rsplit(".", 1)[0]
    for layer in LAYERS:
        if stem in layer.paths:
            return layer
    folder = relative.rsplit("/", 1)[0]
    for layer in LAYERS:
        if folder in layer.paths:
            return layer
    return None


def strip_comments_and_strings(text: str) -> list[str]:
    """The lines of a C++ file with comments and string and character literals blanked, line numbers kept."""
    out: list[str] = []
    in_block = False
    for line in text.splitlines():
        result = []
        i = 0
        while i < len(line):
            if in_block:
                end = line.find("*/", i)
                if end < 0:
                    i = len(line)
                    continue
                in_block = False
                i = end + 2
                continue
            if line.startswith("//", i):
                break
            if line.startswith("/*", i):
                in_block = True
                i += 2
                continue
            if line[i] in "\"'":
                quote = line[i]
                j = i + 1
                while j < len(line) and line[j] != quote:
                    j += 2 if line[j] == "\\" else 1
                result.append(quote + quote)
                i = j + 1
                continue
            result.append(line[i])
            i += 1
        out.append("".join(result))
    return out


def check_include(layer: Layer, relative: str, bracket: str, name: str) -> str | None:
    """Why this include breaks the rules, or None."""
    folder = relative.rsplit("/", 1)[0]
    if bracket == "<":
        if name.startswith("esphome/"):
            return f"includes {name} in angle brackets"
        if layer.std is not None and name not in layer.std:
            return f"includes <{name}>, which is not one of the C++ standard headers {layer.name} may use"
        return None
    if "/" not in name:
        # A file in the same folder: checked as if named by its full path
        name = f"esphome/components/{folder}/{name}"
    elif not name.startswith("esphome/"):
        return f'includes "{name}": name our files by their full path, other headers in angle brackets'
    if match := OURS.match(name):
        target = match.group(1)
        target_layer = layer_of(name.removeprefix("esphome/components/"))
        if target_layer is layer:
            return None
        # An entity may use its own mapping
        if (
            target_layer is not None
            and target_layer.name == "an entity mapping"
            and target in layer.paths
        ):
            return None
        if target in layer.may_include:
            return None
        return f"includes {name}, which is above or beside {layer.name}"
    if layer.esphome is not None and name not in layer.esphome:
        return f"includes {name}: {layer.name} may not use ESPHome headers" + (
            f" other than {', '.join(layer.esphome)}" if layer.esphome else ""
        )
    return None


def check_file(path: Path, relative: str) -> Iterable[str]:
    layer = layer_of(relative)
    if layer is None:
        yield f"{relative}: belongs to no layer; add its folder to LAYERS in script/check_layers.py"
        return
    text = path.read_text(encoding="utf-8")
    for number, line in enumerate(text.splitlines(), 1):
        match = INCLUDE.match(line)
        if match and (problem := check_include(layer, relative, *match.groups())):
            yield f"{relative}:{number}: {problem}"
    for number, line in enumerate(strip_comments_and_strings(text), 1):
        for pattern, meaning in layer.forbidden.items():
            if re.search(pattern, line):
                yield f"{relative}:{number}: {layer.name} must not use {meaning}"


def check(root: Path) -> list[str]:
    components = root / "esphome" / "components"
    problems: list[str] = []
    for path in sorted(components.glob("mideai*/**/*")):
        if path.suffix in (".h", ".cpp"):
            problems.extend(check_file(path, path.relative_to(components).as_posix()))
    return problems


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT
    problems = check(root)
    for problem in problems:
        print(problem, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
