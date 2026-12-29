#!/usr/bin/env python3
"""Boot the real game headlessly and render the title flow and every play area.

Usage: StartupSmokeTests.py <path to BillyFrontier binary> [--frames N]

Each run uses SDL's offscreen video driver and dummy audio, so it needs an EGL driver
(Mesa llvmpipe in CI) but no display. A run passes when the game presents its frame
budget without a GL error, a fatal alert or a sanitizer report, exits 0, and leaves no
preferences behind. Works for both the desktop OpenGL build and the gl4es (OpenGL ES 2)
build configured with -DBF_GL4ES_DESKTOP=ON.
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

AREAS = {
    0: "town duel 1", 1: "town shootout", 2: "town duel 2", 3: "town stampede",
    4: "town duel 3", 5: "target practice 1", 6: "swamp duel 1", 7: "swamp shootout",
    8: "swamp duel 2", 9: "swamp stampede", 10: "swamp duel 3", 11: "target practice 2",
}
FAILURE_MARKERS = ("Game Fatal Alert:", "Uncaught exception:", "Smoke test failed.",
                   "ERROR: AddressSanitizer", "ERROR: LeakSanitizer", "runtime error:")


def run(binary: Path, args: list[str]) -> subprocess.CompletedProcess:
    parent = os.environ.get("TMPDIR") or "/var/tmp"
    with tempfile.TemporaryDirectory(prefix="bf-smoke-", dir=parent) as scratch:
        home = Path(scratch)
        (home / ".config").mkdir()
        env = os.environ.copy()
        env.update(
            HOME=scratch,
            XDG_CONFIG_HOME=str(home / ".config"),
            XDG_DATA_HOME=str(home / ".local" / "share"),
            XDG_CACHE_HOME=str(home / ".cache"),
            SDL_VIDEODRIVER="offscreen",
            SDL_AUDIODRIVER="dummy",
            LIBGL_ALWAYS_SOFTWARE="1",
            UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1",
            # Mesa/EGL keeps process-lifetime allocations after SDL unloads the driver.
            # Sanitizer errors stay fatal; leak detection runs in the unit tests.
            ASAN_OPTIONS="halt_on_error=1:detect_leaks=0",
        )
        result = subprocess.run([str(binary), *args], env=env, cwd=binary.parent,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=180)
        written = [p for p in home.rglob("*")
                   if p.is_file() and ".cache" not in p.relative_to(home).parts]
        if written:
            result.returncode = result.returncode or 99
            result.stdout += f"\nSmoke run wrote files outside the cache: {written}\n"
        return result


def expect_pass(binary: Path, args: list[str], frames: int, label: str) -> None:
    result = run(binary, args)
    output = result.stdout
    marker = f"Smoke test: presented {frames} frames"
    bad = [m for m in FAILURE_MARKERS if m in output]
    if result.returncode != 0 or marker not in output or bad:
        raise AssertionError(f"{label}: exit {result.returncode}, markers {bad}:\n{output}")
    print(f"ok   {label}")


def expect_rejected(binary: Path, args: list[str], message: str) -> None:
    result = run(binary, args)
    if result.returncode != 2 or message not in result.stdout:
        raise AssertionError(f"{args}: expected exit 2 with {message!r}, "
                             f"got {result.returncode}:\n{result.stdout}")
    print(f"ok   rejects {' '.join(args)}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--frames", type=int, default=90)
    options = parser.parse_args()
    binary = options.binary.resolve()
    frames = options.frames

    expect_rejected(binary, ["--smoke-test-area", "1"], "require --smoke-test-frames")
    expect_rejected(binary, ["--smoke-test-frames", "0"], "expects an integer from 1")
    expect_rejected(binary, ["--smoke-test-frames", "10", "--smoke-test-area", "12"],
                    "expects an integer from 0 to 11")

    expect_pass(binary, ["--smoke-test-frames", str(frames)], frames, "title screens")
    for area, name in AREAS.items():
        args = ["--smoke-test-frames", str(frames), "--smoke-test-area", str(area)]
        expect_pass(binary, args, frames, f"area {area} ({name})")
        # The touch overlay draws different buttons in each kind of area.
        if area in (0, 1, 3, 5):
            expect_pass(binary, args + ["--smoke-test-touch"], frames,
                        f"area {area} ({name}) with touch overlay")

    print("startup_smoke: all runs passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
