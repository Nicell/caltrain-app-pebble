#!/usr/bin/env python3
"""Deterministic install, launch, control, and capture for Pebble QEMU."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import time
from pathlib import Path
from uuid import UUID

from libpebble2.communication import PebbleConnection
from libpebble2.protocol.apps import AppRunState, AppRunStateStart
from pebble_tool.sdk import get_sdk_persist_dir
from pebble_tool.sdk.emulator import ManagedEmulatorTransport


APP_UUID = UUID("4a519e7d-452d-46a8-9407-ef5875a72555")
PROJECT_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_PLATFORM = "gabbro"


def pebble(*arguments: str) -> None:
    subprocess.run(["pebble", *arguments], cwd=PROJECT_ROOT, check=True)


def launch(platform: str) -> None:
    transport = ManagedEmulatorTransport(platform)
    connection = PebbleConnection(transport)
    connection.connect()
    connection.run_async()
    try:
        connection.send_packet(
            AppRunState(data=AppRunStateStart(uuid=APP_UUID))
        )
    finally:
        if transport.ws is not None:
            transport.ws.close()


def screenshot(platform: str, output: Path) -> Path:
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    pebble("screenshot", "--emulator", platform, "--no-open", str(output))
    return output


def start(platform: str, output: Path) -> None:
    pebble("build")
    pebble("kill", "--force")

    # A stale app record can keep an old binary/name under this project's UUID.
    # Reset only the requested platform rather than wiping every SDK/platform.
    shutil.rmtree(get_sdk_persist_dir(platform), ignore_errors=True)

    pebble("install", "--emulator", platform)
    launch(platform)
    time.sleep(0.5)
    screenshot(platform, output)


def button(platform: str, name: str) -> None:
    pebble("emu-button", "click", name, "--emulator", platform)


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Manage Caltrain in Pebble QEMU from a deterministic app state."
    )
    result.add_argument("--platform", default=DEFAULT_PLATFORM, choices=("gabbro", "emery"))
    subcommands = result.add_subparsers(dest="command", required=True)

    start_parser = subcommands.add_parser("start", help="Build, reset, install, launch, and capture")
    start_parser.add_argument(
        "output",
        nargs="?",
        type=Path,
    )

    subcommands.add_parser("launch", help="Launch the already-installed Caltrain app")

    shot_parser = subcommands.add_parser("shot", help="Capture the emulated watch screen as PNG")
    shot_parser.add_argument("output", type=Path)

    button_parser = subcommands.add_parser("button", help="Click a hardware button")
    button_parser.add_argument("name", choices=("back", "up", "select", "down"))
    return result


def main() -> None:
    arguments = parser().parse_args()
    if arguments.command == "start":
        output = arguments.output or PROJECT_ROOT / "screenshots" / f"emulator-{arguments.platform}.png"
        start(arguments.platform, output)
    elif arguments.command == "launch":
        launch(arguments.platform)
    elif arguments.command == "shot":
        screenshot(arguments.platform, arguments.output)
    elif arguments.command == "button":
        button(arguments.platform, arguments.name)


if __name__ == "__main__":
    main()
