# SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Render the monochrome line drawings of the manual in Blender.

    python3 render.py [view ...] [--samples N] [--px-per-mm N] [--debug]

Reads ../enclosure/rev3/assembled.blend: the case, the populated board, the
screws and the nuts of the Greaseweazle-EZ. Works in build/render-work/.

Set BLENDER to override the program. By default render.py uses the newest
Windows installation, else `blender` on the PATH. The assembly needs Blender
4.5 or newer.

Writes, next to the manual sources:
    img/renders/<view>.png          greyscale line drawing on white
    img/renders/<view>-anchors.tex  TikZ coordinates of the callout anchors,
                                    in units of the image width and height
"""
import argparse
import json
import os
import shutil
import subprocess
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
MANUAL = HERE.parent
REPO = MANUAL.parent
WORK = MANUAL / "build" / "render-work"
OUTPUT = MANUAL / "img" / "renders"
ASSEMBLY = REPO / "enclosure" / "rev3" / "assembled.blend"

# --------------------------------------------------------------------------
# Positions in the frame of the assembly (mm), see scene.py: +X to the right,
# +Y to the back (flat cable), Z 14 the top of the case. Taken from
# ../enclosure/rev3/enclosure.scad, which uses the same frame.
# --------------------------------------------------------------------------
LID = 14.0
TOP = (0.0, 0.0, 1.0)
BACK = (0.0, 1.0, 0.0)
FRONT = (-0.42, -1.0, 1.05)
REAR = (0.42, 1.0, 0.95)
CLOSED = ["bottom", "top", "pcb"]
SPOTS = {
    "usb": {"world": (35.4, -25.5, 6.2)},
    "act": {"world": (-1.4, -16.0, LID)},
    "pwr": {"world": (-1.4, -18.6, LID)},
    "pins": {"world": (5.7, -4.1, LID)},
    "jp1": {"world": (28.8, 6.8, LID)},
    "pin1": {"world": (-33.4, 18.5, LID)},
    "vents": {"world": (-16.1, -11.7, LID)},
    "flat": {"world": (-22.0, 28.3, 9.0)},
    "power": {"world": (28.9, 28.0, 8.0)},
    "idc": {"world": (-18.0, 21.0, LID)},
}

VIEWS = [
    {"name": "omslag", "groups": CLOSED, "direction": FRONT,
     "print_mm": 160, "outline_mm": 0.35, "detail_mm": 0.16},
    {"name": "voorkant", "groups": CLOSED, "direction": FRONT, "print_mm": 74,
     "anchors": {k: SPOTS[k] for k in ("usb", "act", "pwr", "pins", "jp1", "idc", "pin1", "vents")}},
    {"name": "achterkant", "groups": CLOSED, "direction": REAR, "print_mm": 74,
     "anchors": {k: SPOTS[k] for k in ("flat", "power", "pin1", "jp1")}},
    {"name": "pcb-boven", "groups": ["pcb"], "direction": TOP, "up": BACK, "print_mm": 92,
     "anchors": {**{r: {"ref": r} for r in ("U1", "U2", "U3", "U4", "J3", "J4", "JP1", "D1", "D2",
                                            "USB1", "F1", "U5", "Y1")},
                 "J5": {"world": (29.1, 20.0, 9.0)}}},
    {"name": "opengewerkt", "groups": CLOSED + ["screws", "nuts"], "direction": FRONT, "print_mm": 74,
     "place": {"top": {"at": [0, 0, 78]}, "pcb": {"at": [0, 0, 36]}, "screws": {"at": [0, 0, -26]},
               "nuts": {"at": [0, 0, 62]}},
     "anchors": {"lid": {"world": (46.0, -10.0, LID + 78)}, "board": {"world": (44.0, 0.0, 40.6)},
                 "base": {"world": (57.0, -25.5, 4.0)}, "screw": {"world": (-50.8, -20.9, -20.0)},
                 "nut": {"world": (-50.8, -20.9, 71.6)}}},
]

# The halves touch at the seam: a hair of space makes Freestyle draw it whole.
for view in VIEWS:
    view.setdefault("place", {}).setdefault("top", {"at": [0, 0, 0.12]})

PICTO = {"outline_mm": 0.2, "detail_mm": 0.09, "margin": 0.04}
VIEWS += [
    {"name": "picto-pc", "groups": ["laptop"], "direction": (0.22, -1.0, 0.7), "print_mm": 34, **PICTO},
    {"name": "picto-greaseweazle", "groups": CLOSED, "direction": FRONT, "print_mm": 34, **PICTO},
    {"name": "picto-drive", "groups": ["drive"], "direction": (-0.6, -1.0, 0.8), "print_mm": 34, **PICTO},
]


def windows_program(pattern):
    found = sorted(Path("/mnt/c/Program Files").glob(pattern))
    return str(found[-1]) if found else None


def blender_program():
    return (os.environ.get("BLENDER") or windows_program("Blender Foundation/Blender*/blender.exe")
            or shutil.which("blender") or "blender")


def native(program, path):
    """A path as the program sees it: Windows programs get a Windows path."""
    if str(program).lower().endswith(".exe"):
        return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()
    return str(path)


def config(blender, args):
    return {
        "assembly": native(blender, ASSEMBLY),
        "dark": 0.50,
        "silk": 0.30,
        "jumper": 0.25,
        "views": VIEWS,
        "only": args.views,
        "samples": args.samples,
        "px_per_mm": args.px_per_mm,
        "outline_mm": 0.25,
        "detail_mm": 0.12,
        "out_dir": native(blender, WORK / "frames"),
        "debug": args.debug,
    }


def anchors_tex(meta):
    lines = [f"% Generated by render/render.py from {meta['name']}.png: do not edit.",
             "% Coordinates in units of the image width (x) and height (y), origin bottom left."]
    for name, (x, y) in sorted(meta["anchors"].items()):
        lines.append(f"\\coordinate ({name}) at ({x:.4f},{y:.4f});")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("views", nargs="*", help="views to render (default: all)")
    parser.add_argument("--samples", type=int, default=32)
    parser.add_argument("--px-per-mm", type=float, default=20.0)
    parser.add_argument("--debug", action="store_true",
                        help="print the bounding box of every part of the board")
    args = parser.parse_args()
    unknown = set(args.views) - {v["name"] for v in VIEWS}
    if unknown:
        raise SystemExit(f"Unknown views: {', '.join(sorted(unknown))}")

    blender = blender_program()
    (WORK / "frames").mkdir(parents=True, exist_ok=True)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    cfg = WORK / "config.json"
    cfg.write_text(json.dumps(config(blender, args), indent=1), encoding="utf-8")
    subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                    "--python", native(blender, HERE / "scene.py"), "--", native(blender, cfg)],
                   check=True)

    for view in VIEWS:
        if args.views and view["name"] not in args.views:
            continue
        frame = WORK / "frames" / f"{view['name']}.png"
        with Image.open(frame) as rgba:
            white = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
            white.alpha_composite(rgba.convert("RGBA"))
            white.convert("L").save(OUTPUT / f"{view['name']}.png", optimize=True,
                                    dpi=(args.px_per_mm * 25.4,) * 2)
        meta = json.loads((WORK / "frames" / f"{view['name']}.json").read_text())
        anchors = OUTPUT / f"{view['name']}-anchors.tex"
        if meta["anchors"]:
            anchors.write_text(anchors_tex(meta), encoding="utf-8")
        elif anchors.exists():
            anchors.unlink()
        print(f"wrote img/renders/{view['name']}.png", flush=True)


if __name__ == "__main__":
    main()
