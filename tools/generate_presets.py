#!/usr/bin/env python3
"""Generate the 27 Quant8 factory presets (design SS13).

Asserts the generator name list matches the factory scale order in
src/ScaleData.hpp, then writes one .vcvpreset per factory scale with
Root C, Global, Repeating, Nearest, Reference 440 Hz / degree 30.
Build-time only; the generated presets ship with the package.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

EXPECTED = [
    "Chromatic", "Major", "Natural Minor", "Harmonic Minor",
    "Melodic Minor", "Dorian", "Mixolydian", "Major Pentatonic",
    "Minor Pentatonic", "Whole Tone", "Blues", "Just Major",
    "Pythagorean", "Quarter-Comma Meantone", "Hijaz", "Rast",
    "Bayati", "Persian", "Hirajoshi", "Insen", "Pelog", "Slendro",
    "19-EDO", "24-EDO", "31-EDO", "Bohlen-Pierce", "Colundi",
]

# Param IDs (design SS5): 0 scale, 1 mode, 2 voice, 3 split, 4 behaviour,
# 5 direction, 6 root, 7 fine cents, 8 ref degree, 9 ref freq, 10 root atten.
REF_FREQ_DEFAULT = 0.6712  # normalised value for 440 Hz (module default)


def header_names():
    text = (ROOT / "src" / "ScaleData.hpp").read_text()
    names = re.findall(r'out\.name\s*=\s*"([^"]+)"', text)
    # 27 factory cases in order, then the default-case Chromatic fallback.
    return names[:27]


def main():
    names = header_names()
    if names != EXPECTED:
        print("NAME MISMATCH", file=sys.stderr)
        print("header:  ", names, file=sys.stderr)
        print("expected:", EXPECTED, file=sys.stderr)
        sys.exit(1)
    outdir = ROOT / "presets" / "Quant8"
    outdir.mkdir(parents=True, exist_ok=True)
    for idx, name in enumerate(EXPECTED):
        values = [float(idx), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 29.0, REF_FREQ_DEFAULT, 1.0]
        obj = {
            "plugin": "Quant8",
            "model": "Quant8",
            "version": "2.0.0",
            "params": [{"id": j, "value": float(v)} for j, v in enumerate(values)],
            "data": {},
        }
        (outdir / (name + ".vcvpreset")).write_text(json.dumps(obj, indent=2))
    print(f"wrote {len(EXPECTED)} presets to {outdir}")


if __name__ == "__main__":
    main()
