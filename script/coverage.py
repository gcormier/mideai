"""Measure line and branch coverage of our components' C++ unit tests (docs/DECISIONS.md, D-019).

Run through script/coverage, inside ESPHome's checkout and venv. Each component is built on its own with
ESPHome's test runner, as script/test does, so a layer counts only the coverage its own tests give it. Only
the component's own source files are measured, not its tests. Fails below --fail-under (default 100).
"""

import argparse
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path.cwd() / "script"))

from build_helpers import (  # noqa: E402
    PLATFORMIO_GOOGLE_TEST_LIB,
    build_and_run,
    get_platform_components,
    hash_components,
    load_test_manifest_overrides,
)

from esphome.core import EsphomeError  # noqa: E402
from esphome.host.toolchain import find_compilers  # noqa: E402

TESTS_DIR = Path.cwd() / "tests" / "components"
BUILD_ROOT = TESTS_DIR / ".esphome" / "build"
CONFIG_PREFIX = "cppcoverage"
# No optimisation, so every line and branch in the source is one in the binary
BUILD_FLAGS = ["-O0", "-g", "-DESPHOME_DEBUG", "--coverage"]


def compiler() -> str:
    try:
        return find_compilers().cxx[0]
    except EsphomeError as err:
        sys.exit(str(err))


def gcov_executable() -> str:
    """The gcov that reads the compiler's coverage files: llvm-cov's for clang, gcov-N for g++-N."""
    cxx = compiler()
    version = subprocess.run(
        [cxx, "--version"], capture_output=True, text=True, check=False
    ).stdout
    if "clang" in version:
        return "xcrun llvm-cov gcov" if sys.platform == "darwin" else "llvm-cov gcov"
    name = Path(cxx).name
    suffix = name[name.index("-") :] if "-" in name else ""
    return f"gcov{suffix}"


def config_prefix() -> str:
    """One build per compiler, so objects of one are never reused by another. Kept short: ESPHome limits
    the length of the name it is part of."""
    cxx = os.environ.get("CXX", "").strip()
    if not cxx:
        return CONFIG_PREFIX
    tag = "".join(c for c in Path(cxx).name if c.isalnum())
    return f"cov{tag}"[:8]


# The source folders each run measures: its own, and those whose tests run with it (the climate platform and
# the sensors, binary sensors, buttons, switches and selects, which the hub loads, are tested with the hub)
MEASURED = {
    "mideai": [
        "mideai",
        "mideai/climate",
        "mideai_sensors",
        "mideai_binary_sensors",
        "mideai_buttons",
        "mideai_switches",
        "mideai_selects",
    ],
}


def build_dir(component: str) -> Path:
    # Named as build_and_run names it: the component and the platforms its test folder has (climate.mideai)
    components = sorted([component, *get_platform_components([component], TESTS_DIR)])
    return BUILD_ROOT / f"{config_prefix()}-{hash_components(components)}"


def run_tests(component: str) -> int:
    # Counts add up across runs; start from zero
    for stale in build_dir(component).rglob("*.gcda"):
        stale.unlink()
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0:allocator_may_return_null=1"
    return build_and_run(
        selected_components=[component],
        tests_dir=TESTS_DIR,
        manifest_override_loader=partial(
            load_test_manifest_overrides, tests_dir=TESTS_DIR
        ),
        config_prefix=config_prefix(),
        friendly_name="CPP Coverage",
        libraries=PLATFORMIO_GOOGLE_TEST_LIB,
        build_flags=BUILD_FLAGS,
        main_entry="main.cpp",
        label="coverage",
    )


def report(component: str, fail_under: float, html: Path | None) -> int:
    root = build_dir(component)
    tracefile = root / "coverage.json"
    common = [
        shutil.which("gcovr") or "gcovr",
        "--root",
        str(root),
        "--gcov-executable",
        gcov_executable(),
        "--filter",
        rf".*src/esphome/components/({'|'.join(MEASURED.get(component, [component]))})/[^/]+\.(cpp|h)$",
        # Branches only the compiler adds: exception unwinding, and code it can prove dead
        "--exclude-throw-branches",
        "--exclude-unreachable-branches",
    ]
    collected = subprocess.run(
        [*common, "--json", str(tracefile), str(root)], check=False
    )
    if collected.returncode != 0:
        return collected.returncode
    if not json.loads(tracefile.read_text()).get("files"):
        print(f"{component}: no C++ source files to measure yet", flush=True)
        return 0
    # --merge-lines: one line, counted once, whatever function copy ran it (template instances, and the two
    # constructors gcc emits on macOS)
    added = [
        "gcovr",
        "--add-tracefile",
        str(tracefile),
        "--root",
        str(root),
        "--merge-lines",
    ]
    print(f"\n{component}: lines", flush=True)
    subprocess.run([*added, "--txt-metric", "line"], check=False)
    print(f"\n{component}: branches", flush=True)
    gate = [
        *added,
        "--txt-metric",
        "branch",
        "--fail-under-line",
        str(fail_under),
        "--fail-under-branch",
        str(fail_under),
    ]
    if html is not None:
        html.mkdir(parents=True, exist_ok=True)
        gate += ["--html-details", str(html / f"{component}.html")]
    return subprocess.run(gate, check=False).returncode


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("components", nargs="+")
    parser.add_argument("--fail-under", type=float, default=100.0)
    parser.add_argument(
        "--html", type=Path, help="Also write a line by line HTML report here."
    )
    args = parser.parse_args()
    status = 0
    for component in args.components:
        result = run_tests(component)
        if result != 0:
            # Still measured: tests are written first and fail for a while (D-020)
            print(f"{component}: tests failed", file=sys.stderr)
            status = 1
        if report(component, args.fail_under, args.html) != 0:
            print(
                f"{component}: coverage below {args.fail_under}% (D-019)",
                file=sys.stderr,
            )
            status = 1
    sys.exit(status)


if __name__ == "__main__":
    main()
