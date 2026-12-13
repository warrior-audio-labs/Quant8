# Quant8

This is Quant8 An eight channel quantizer for VCV rack.It is fully accessible to blind users and fully compatible with rack access. I made it because I wanted to be able to select from a predefined bank of scales, as well as the traditional scales found in many quantizers. I also included the ability to be able to microtonally quantize your music, and I included the colundi Scale, a special scale developed and pioneered by the electronic musician Alexei Paralla. People who use the scale say that it helps them to connect to the universe in a more spiritual way, though I have no particular opinion on this myself.. Feel free to use the quantizer, report any bugs or errors you find, and if you are a developer and you feel it can be meaningfully improved in any way, please submit your contributions for review. Thank you very much for downloading and enjoy. This quantizer was completely vibe coded with AI, specifically open code. I am not a software developer and I do not claim to be.

A polyphonic eight-channel pitch quantizer for VCV Rack with RackAccess-first
design: eight independent pitch input/output pairs, twenty-eight built-in
scales (western, modal, non-western, just intonation, microtonal EDOs,
Bohlen–Pierce, and the Colundi absolute-pitch scale), Scala `.scl` file loading
and exporting, per-voice scale assignment, Voice Split routing from one
polyphonic cable to eight mono outputs, Root and Quantize Direction CV control,
and factory presets for every built-in scale.

## Using Quant8 with VoiceOver and RackAccess

RackAccess tab order follows the panel. Top row, left to right:

- **Voice selector** — chooses the voice being edited when Scales mode is set
  to Per Voice. Custom voice names are spoken (see renaming below).
- **Scales mode** — Global (one scale for all voices) or Per Voice (each voice
  has its own scale, chosen with the Voice selector).
- **Scale selector** — speaks scale names, including “Custom” for a loaded
  Scala file.
- **Voice split** — Off/On. When On, one polyphonic pitch cable is distributed:
  channel 1 to voice 1, channel 2 to voice 2, and so on, with eight mono
  outputs.
- **Scale behaviour** — Repeating (the scale repeats every octave, the usual
  behaviour) or Absolute (pitches are taken from an absolute collection such as
  Colundi, using Reference degree and Reference frequency).
- **Quantize direction** — Nearest, Up, or Down; speaks the direction word.
  Direction CV (below) can modulate it.

Second row, left to right:

- **Root selector** — speaks pitch-class names (C, C#, and so on), including
  the effective root while Root CV is patched.
- **Fine tune** — ±100 cents, spoken in cents.
- **Reference degree** — for Absolute behaviour; speaks an index into the scale.
- **Reference frequency** — for Absolute behaviour; speaks hertz.
- **Root CV attenuverter** — scales the Root CV input, spoken as percent
  (−100% to +100%, default +100%).
- **Root CV input** and **Direction CV input** ports.

Then the read-only **Scale status** field, followed by **Pitch input 1** to
**Pitch input 8** and **Pitch output 1** to **Pitch output 8**. Pitch ports can
be renamed with their voices.

**Renaming a voice:** set the Voice selector to the voice, open the module’s
context menu, and use the inline “Rename selected voice” text field (type the
name, then press Enter; Escape cancels). A custom name renames the Voice
selector speech, the status field, and that voice’s pitch ports, and is saved
in the patch. Clear the field to restore the default name.

**Scala files:** the context menu offers **Load Scala file…** and **Save Scala
file…** for `.scl` scale files. A loaded file becomes the Custom scale.

Factory presets are included for every built-in scale.

## Controls reference

| Control | Range | Default | Spoken value |
|---|---|---|---|
| Scale selector | 28 positions | Chromatic | scale name (including Custom) |
| Scales mode | Global / Per Voice | Global | mode label |
| Voice selector | 1–8 | 1 | voice name or number |
| Voice split | Off / On | Off | On/Off |
| Scale behaviour | Repeating / Absolute | Repeating | mode label |
| Quantize direction | Nearest / Up / Down | Nearest | direction word, effective with CV |
| Root selector | C–B | C | pitch-class name, effective with Root CV |
| Fine tune | −100 to +100 cents | 0 cents | cents |
| Reference degree | 1–128 | 30 | index number |
| Reference frequency | 20–2000 Hz | 440 Hz | hertz |
| Root CV attenuverter | −100% to +100% | +100% | percent |

## Ports

| Port | Type | Notes |
|---|---|---|
| Root CV Input | CV in | shifts the effective root (through the attenuverter) |
| Direction CV Input | CV in | modulates Quantize direction |
| Pitch Input 1–8 | audio/CV in | one per voice, polyphonic-capable |
| Pitch Output 1–8 | audio/CV out | one per voice |

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies (`make dep` is not needed).

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/Quant8-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `v2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json`).

Design documentation lives in `docs/Quant8-Design.md`.

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence and origins

Quant8 is free software under the **GNU General Public License v3.0 or later**
(see the `LICENSE` file and `NOTICE`). The built-in Colundi factory scale
embeds the 37-pitch Colundi list created by Tubbutec, based on the data at
colundi.net. Scala support follows the public `.scl` file format
specification.
