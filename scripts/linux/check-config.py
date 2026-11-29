#!/usr/bin/python3 -I
"""Report how the installed Keyflow config differs from a reference config."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys


INSTALLED = Path("/etc/keyflow/config.json")
REPO = Path(__file__).resolve().parents[2] / "src/config.json"
MISSING = object()


def flatten(value, prefix=""):
    """Map dotted paths to leaf values. Named list items are keyed by name."""
    if isinstance(value, dict):
        items = value.items()
    elif isinstance(value, list):
        items = ((item.get("name") if isinstance(item, dict) and "name" in item else str(index),
                  item) for index, item in enumerate(value))
    else:
        return {prefix: value}
    flat = {}
    for key, item in items:
        if str(key).startswith("_"):
            continue
        flat.update(flatten(item, f"{prefix}.{key}" if prefix else str(key)))
    return flat


def differences(reference, installed):
    expected, actual = flatten(reference), flatten(installed)
    return [(path, expected.get(path, MISSING), actual.get(path, MISSING))
            for path in sorted(expected.keys() | actual.keys())
            if expected.get(path, MISSING) != actual.get(path, MISSING)]


def active_layouts(run=subprocess.run):
    """Return the XKB layouts keyflow's output will be read with, or None if unknown."""
    # Hyprland's keymap on the virtual keyboard is what actually decodes keyflow's keycodes.
    if shutil.which("hyprctl"):
        result = run(["hyprctl", "devices", "-j"], stdout=subprocess.PIPE,
                     stderr=subprocess.DEVNULL, text=True, timeout=5)
        if result.returncode == 0:
            for keyboard in json.loads(result.stdout).get("keyboards", []):
                if keyboard.get("name") == "keyflow-virtual-keyboard":
                    return keyboard.get("layout", "").split(",")
    if shutil.which("localectl"):
        result = run(["localectl", "status"], stdout=subprocess.PIPE,
                     stderr=subprocess.DEVNULL, text=True, timeout=5)
        for line in result.stdout.splitlines():
            key, _, value = line.partition(":")
            if key.strip() == "X11 Layout":
                return value.strip().split(",")
    return None


def layout_warning(layouts):
    """Keyflow emits US keycodes (Shift+2 for @), so another first layout garbles symbols."""
    if layouts is None or layouts[0] == "us":
        return None
    return (f"Warning: keyboard layout is {','.join(layouts)!r}, but keyflow's symbols assume 'us'. "
            "Set kb_layout = \"us\" in Hyprland and run: sudo localectl set-x11-keymap us")


def show(value):
    return "(missing)" if value is MISSING else json.dumps(value)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, default=REPO)
    parser.add_argument("--installed", type=Path, default=INSTALLED)
    args = parser.parse_args()
    try:
        diff = differences(json.loads(args.reference.read_text()),
                           json.loads(args.installed.read_text()))
    except (OSError, ValueError) as error:
        parser.exit(2, f"Cannot compare configs: {error}\n")
    try:
        warning = layout_warning(active_layouts())
    except (OSError, ValueError, subprocess.SubprocessError):
        warning = None
    if warning:
        print(warning, file=sys.stderr)
    if not diff:
        print(f"In sync: {args.installed} matches {args.reference}")
        return
    print(f"Drift: {args.installed} differs from {args.reference}")
    for path, expected, actual in diff:
        print(f"  {path}: reference={show(expected)} installed={show(actual)}")
    parser.exit(1)


if __name__ == "__main__":
    main()
