# Quant8 Design — Polyphonic Eight-Channel Pitch Quantizer

Build-ready design for an eight-channel polyphonic pitch quantizer with built-in factory scales, Scala `.scl` support, microtonal and non-western scales, the Colundi absolute-pitch scale, per-voice scale assignment, and Voice Split routing. All decisions were locked with the owner on 2026-12-11. Items labelled **clone decision** are deliberate choices where the design space was open; implement as written.

## 1. Identity and packaging

- Module spoken name (working title): **Quant8**. Slug `Quant8`, test build `Quant8-mac-arm64.vcvplugin`, brand Warrior Audio Labs (all owner-confirmed 2026-12-11).
- Package lives in the Quant8 project folder (`/Users/studiomac/Documents/open code projects/Quant8/`). Test-build location (owner-provided 2026-12-11): `/Users/studiomac/Desktop/test builds/mac/vcv rack plugins/Quant8`.
- Description field subtitle: "Polyphonic quantizer — eight pitch channels, factory scales, Scala file support and Colundi absolute tuning, accessible for RackAccess."

## 2. Panel

- Size: **28HP wide (420 px) × standard Rack height (380 px)**.
- Top global area: scale/routing selectors and knobs (§5) in two rows, global CV inputs at the row ends.
- Middle/bottom: Pitch Input 1–8 row (y≈224), Pitch Output 1–8 row (y≈284), status text field along the bottom (y≈330, width ≈300 px centred, clear of corner screws).
- Grid columns for jack rows: x = 28 + i×49 (i=0..7, centres 28…371).
- Screws: standard four corners. SVG (`res/Quant8.svg`, 420×380): title "Quant8", subtitle "Polyphonic Quantizer", labels for every global control and for In 1–8 / Out 1–8. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Eight channels. In normal mode each jack pair is an independent quantizer route: a polyphonic cable on Pitch Input N is quantized channel-by-channel at that voice's scale/root (§8) and emerges on Pitch Output N with the same channel count. In Voice Split mode, Pitch Input 1's polyphonic channels 1–8 route to Outputs 1–8 as mono voices (§9). One Scale selector, Root, and Fine Tune form the editor fields: in Global mode they are the shared settings for all voices; in Per Voice mode they edit the selected voice's stored settings (Voice selector). Scales are either factory presets built into code (§7), one custom Scala slot per voice plus one global custom slot (§10), with Repeating or Absolute behaviour (§8). Root CV and Direction CV are global modulation additions (§8). No gate, clock, sequencer, or arpeggiator functions exist on this module — gates from external sequencers patch directly to destination oscillators.

## 4. Tab order (creation order, exact)

Scale selector, Scales Mode switch, Voice selector, Voice Split switch, Scale Behaviour switch, Quantize Direction selector, Root selector, Fine Tune knob, Reference Degree selector, Reference Frequency knob, Root CV Attenuverter knob, Root CV Input port, Direction CV Input port, Pitch Input 1…8 ports, Pitch Output 1…8 ports, status text field.

Totals: **11 parameters, 10 inputs, 8 outputs**, plus the status field (30 tab stops).

## 5. Parameters (IDs are build contract)

Tab-order IDs: Scale Selector 0, Scales Mode 1, Voice Selector 2, Voice Split 3, Scale Behaviour 4, Quantize Direction 5, Root Selector 6, Fine Tune 7, Reference Degree 8, Reference Frequency 9, Root CV Attenuverter 10. `PARAMS_LEN = 11`.

| Parameter | Widget / range | Default | Randomize |
|---|---|---|---|
| Scale selector | Snap knob, 28 positions (27 factory + Custom, §7) | 0 Chromatic | **Off** |
| Scales mode | Switch Global / Per Voice | Global | **Off** |
| Voice selector | Snap knob 1–8 (editor only) | 1 | **Off** |
| Voice split | Switch Off/On | Off | **Off** |
| Scale behaviour | Switch Repeating / Absolute | Repeating | **Off** |
| Quantize direction | Snap knob Nearest/Up/Down (+CV, §8) | Nearest | **Off** |
| Root selector | Snap knob C…B (0–11) | C (0) | **Off** |
| Fine tune | Knob −100…+100 cents | 0 | On |
| Reference degree | Snap knob 1–128 (clamped to scale length, §8) | 30 | **Off** |
| Reference frequency | Log normalised→20–2000 Hz | 440 Hz | On |
| Root CV attenuverter | −1…+1 | +1 | On |

Names (exact): "Scale selector", "Scales mode", "Voice selector", "Voice split", "Scale behaviour", "Quantize direction", "Root selector", "Fine tune", "Reference degree", "Reference frequency", "Root CV attenuverter". Scale/Direction/Root/Reference-Degree quantities speak names/values per §8 (custom quantity classes below); Fine Tune speaks cents; Reference Frequency speaks hertz.

## 6. Ports (IDs are build contract)

Inputs: Root CV 0, Direction CV 1, Pitch In 1–8 = 2–9. `INPUTS_LEN = 10`.
Outputs: Pitch Out 1–8 = 0–7. `OUTPUTS_LEN = 8`.

Names (exact): "Root CV input", "Direction CV input", "Pitch input 1" … "Pitch input 8", "Pitch output 1" … "Pitch output 8". Pitch ports are polyphonic-capable (§3); Root/Direction CV are monophonic (channel 1 only if a poly cable arrives).

## 7. Factory scales (locked list, exact definitions)

Factory scale indices 0–26 in selector order. Degrees are cents from the root, excluding the implicit unison 0, including the period value as the final entry for repeating scales. Colundi is index 26 and is absolute by default (§8).

| # | Name | Degrees (cents, excluding 0) |
|---|---|---|
| 0 | Chromatic | 100,200,…,1200 (step 100) |
| 1 | Major | 200,400,500,700,900,1100,1200 |
| 2 | Natural Minor | 200,300,500,700,800,1000,1200 |
| 3 | Harmonic Minor | 200,300,500,700,800,1100,1200 |
| 4 | Melodic Minor | 200,300,500,700,900,1100,1200 |
| 5 | Dorian | 200,300,500,700,900,1000,1200 |
| 6 | Mixolydian | 200,400,500,700,900,1000,1200 |
| 7 | Major Pentatonic | 200,400,700,900,1200 |
| 8 | Minor Pentatonic | 300,500,700,1000,1200 |
| 9 | Whole Tone | 200,400,600,800,1000,1200 |
| 10 | Blues | 300,500,600,700,1000,1200 |
| 11 | Just Major | ratios 9/8, 5/4, 4/3, 3/2, 5/3, 15/8, 2/1 → cents |
| 12 | Pythagorean | ratios 9/8, 81/64, 4/3, 3/2, 27/16, 243/128, 2/1 → cents |
| 13 | Quarter-Comma Meantone | 76.049,193.157,310.265,386.314(5/4),503.422,579.471,696.578,772.627(25/16),889.735,1006.843,1082.892,1200 |
| 14 | Hijaz | 100,400,500,700,800,1000,1200 |
| 15 | Rast | 200,350,500,700,900,1050,1200 (neutral-third approximation, clone choice) |
| 16 | Bayati | 150,350,500,700,900,1050,1200 (approximation, clone choice) |
| 17 | Persian | 100,400,500,700,800,1100,1200 (shur-family approximation, clone choice) |
| 18 | Hirajoshi | 200,300,700,800,1200 |
| 19 | Insen | 100,500,700,800,1200 |
| 20 | Pelog | 165,270,520,670,950,1150,1200 (approximation, clone choice) |
| 21 | Slendro | 240,480,720,960,1200 (approximation, clone choice) |
| 22 | 19-EDO | i×1200/19 for i=1..19 |
| 23 | 24-EDO | i×50 for i=1..24 |
| 24 | 31-EDO | i×1200/31 for i=1..31 |
| 25 | Bohlen–Pierce | i×1902/13 for i=1..13, period 1902 |
| 26 | Colundi | Absolute list of §8 (37 file pitches over implicit 0) |
| 27 | Custom Scala file | Loaded degrees (§10), or Chromatic if none loaded |

Factory definitions live in code (`src/ScaleData.hpp`, Rack-free) as the single source of truth; the preset generator (§13) reads scale *names by index* and must match this order — a build-time assertion compares the generator's name list against the code list.

## 8. Quantization maths, CV control, and displays (locked)

All inputs/params sanitised (`isfinite`) and clamped. Pitch volts ↔ semitones: semitones = volts×12 (0 V = C4). Root pitch class is in semitones 0–11 plus Fine cents/100.

- **Effective root:** `rootSemi = rootSelector + fineCents/100 + (RootCV connected ? round(rootAtten × clamp(rootCv,−10,10)) : 0)`, wrapped into [0,12) pitch-class space for repeating scales (the octave base is carried separately by period multiplication below). Root CV attenuverter default +1 (locked). Root selector quantity speaks the effective root name while Root CV is patched (snapshot updated per sample), using the same note-name/cents formatting as SGS 301.
- **Effective direction:** Direction CV patched ⇒ zones over 0–10 V: [0, 10/3) Nearest, [10/3, 20/3) Up, [20/3, 10] Down (negative CV clamps to Nearest). Selector quantity speaks the effective direction from the snapshot.
- **Repeating scales:** period = last degree cents (factory tables §7; loaded files §10). Degrees for search exclude the period endpoint (implicit 0 included). `rel = fmod(inputCents − rootCents, period)` normalised to [0,period). Nearest: closest degree on the circle (wrap distance). Up: smallest degree ≥ rel, else degree 0 of the next period. Down: largest degree ≤ rel, else last degree of the previous period. Output cents = rootCents + periodBase + chosenDegree; output volts = cents/1200, clamped −10…+10 V.
- **Absolute scales (Colundi and any scale under Absolute behaviour):** degrees are the full ascending list including implicit 0 and **no wrap**. Reference Degree (selector, 1-based spoken, stored 0-based index, default index 29 = degree 30) and Reference Frequency (Hz, default 440) anchor the list: degree i sounds at `refFreq × 2^((deg[i] − deg[refIdx])/1200)` Hz. Input pitch frequency `261.626 × 2^volts` is converted to cents relative to the reference frequency, shifted by `deg[refIdx]`, then the nearest/up/down degree in the full list is chosen (clamped at both ends, no wrap). Root selector, Fine Tune, and Root CV are ignored in Absolute mode. Colundi (factory index 26) forces Absolute behaviour for voices using it regardless of the Behaviour switch.
- **Scale selector quantity:** speaks "<Name>, <N> notes" for factory scales, "Custom Scala file: <loaded name or 'none loaded'>" for Custom, and the effective scale (after any mode/editor sync) — the editor pattern of §9 means the spoken value always matches what the selected/global voice will use.

## 9. Editor model: Global vs Per Voice (locked)

Stored state (JSON): `globalScaleIdx`, `globalRootSemi`, `globalRootCents` (editor fields in Global mode), per-voice arrays `voiceScaleIdx[8]`, `voiceRootSemi[8]`, `voiceRootCents[8]`, `customGlobal` (Scala data §10), `customVoices[8]` (Scala data or empty), `behaviour`, `direction` (selector base values; CVs override live), `voiceSplit`, `scalesMode`, `refDegreeIdx`, `refFreqHz`, `statusText` is **not** stored (derived, §12).

- **Global mode:** Scale/Root/Fine editor fields read/write the global stored values; all voices use them (custom slot = `customGlobal`).
- **Per Voice mode:** Voice selector chooses the edited voice; changing it syncs Scale/Root/Fine editor params from that voice's stored values; every sample the editor params apply back into the selected voice (suite focused-editor pattern). Switching Global→Per Voice copies the current global scale/root/fine into all eight voices at the moment of the switch (inside the switch's normal parameter handling — implemented in `process()` transition detection, not a menu action, so it is not a history action; documented in code).
- **Voice Split mode** (§3): Pitch Input 1 poly channels 1–8 → Outputs 1–8 mono. Voice index = channel−1 for scale/root assignment. Missing channels output that voice's quantized root pitch (Repeating) or reference pitch (Absolute: the reference frequency in volts). Other pitch inputs are ignored for pitch in Split mode (their cables may remain patched harmlessly).

## 10. Scala loading, validation, and export (locked)

`src/ScalaParser.hpp` (Rack-free):

- **Parse rules (Scala spec):** lines beginning with `!` (after optional whitespace) are comments. First remaining line (possibly empty) is the description/name. Second line is the note count N (1–128 accepted; above 128 the file is rejected). Following non-empty lines supply N pitch tokens: a token containing `.` is cents (float); a token with `/` is a ratio `n/d` (d≠0, ratio>0); a bare integer is a ratio `n/1`. Trailing text after a valid pitch token on its line is ignored. Degrees = [0] + parsed cents, sorted ascending, duplicates within 0.001 cents removed. Period = last degree cents if >0 else 1200. Rejection (file unchanged, status shows failure): unreadable file, missing/invalid count, fewer pitch lines than N, non-finite or non-positive ratio values, N=0 with no pitches (empty scale rejected).
- **Load targets:** context menu "Load Scala file…" (osdialog picker, `.scl` filter). Global mode → `customGlobal` and global scale index set to Custom (27). Per Voice mode → selected voice's custom slot, that voice's scale index set to Custom. Loaded name = description line if non-empty else file basename without extension. On success the status field shows "Loaded <name>"; on failure "Scala load failed" (persisted only in the live status member, not in patch JSON beyond the flag below).
- **Export:** context menu "Save Scala file…" writes the currently effective scale (Global: global/custom as selected; Per Voice: selected voice's) as a standard `.scl`: `! Quant8` comment, name line, count = degrees−1 (excluding implicit 0, including the period entry), pitch lines in cents with 5 decimals (`%.5f`). For factory scales this exports their §7 cents tables.
- **Colundi file supplied by owner** (`Colundi.scl`: 37 pitches from 1933.72165 to 12141.34485 cents over implicit 0) parses as a 38-degree absolute list; the built-in Colundi factory scale (§7 index 26) embeds exactly these values so the sound is available without loading the file.

## 11. Defaults, Reset, Randomize (locked)

- New module: Scale Chromatic, Scales Global, Voice Split Off, Behaviour Repeating, Direction Nearest, Root C, Fine 0, Reference Degree 30 (index 29), Reference Frequency 440 Hz, Root CV attenuverter +1, all per-voice stored values Chromatic/C/0, custom slots empty.
- `onReset`: Rack restores parameter defaults; module additionally clears custom Scala slots, resets per-voice stored scale/root to Chromatic/C/0, global stored values likewise, status to the default summary. No audio state exists to clear (quantization is per-sample stateless except snapshots).
- Randomize: Fine Tune, Reference Frequency, and Root CV Attenuverter randomize; every selector/switch (Scale, Scales Mode, Voice, Split, Behaviour, Direction, Root, Reference Degree) has `randomizeEnabled=false`.

## 12. Status field (locked)

One tabbable read-only `ui::TextField` (EasyCords pattern, created last). Text is derived per widget step from module state: normally `"<Scale name>, <Global|Voice N>, <Direction>"` for the currently edited context, `"Custom Scala: <name>"` after a load in the relevant mode, or `"Scala load failed"` after a rejected load (cleared on the next successful load or parameter change). It is not a parameter and is not stored in patch JSON.

## 13. Presets (locked system)

- **Factory presets:** one Rack preset per factory scale (27 files under `presets/Quant8/`, named by scale, generated at build time by `tools/generate_presets.py` from the §7 order — the generator asserts its name list matches `ScaleData.hpp`), each with Root C, Nearest, Global, Repeating (Colundi preset sets Absolute via its scale index), Reference 440 Hz/degree 30. Factory presets are the primary preset path (owner requirement: Rack factory presets, not a custom browser).
- **Patch persistence:** all settings in §9 (including custom Scala degree arrays) live in module JSON, so saved patches restore exact tunings across sessions and machines. Presets are plain JSON text and travel with the plugin package.
- **User presets:** Rack's own Preset menu save/load applies unchanged. The `.scl` loader/exporter (§10) is supplementary for original Scala files, never the only way to load a shipped scale.

## 14. Package file structure and verification (build contract)

```
Quant8/
  README.md
  docs/Quant8-Design.md
  Makefile
  plugin.json               (slug/name/brand per §1 confirmations, GPL-3.0-or-later)
  LICENSE                   (GPL-3.0 text — required because Scala parsing follows the public spec and factory scale data tables are factual pitch lists; include attribution note for the Colundi list source, Tubbutec/colundi.net, in both LICENSE-adjacent NOTICE and plugin description)
  src/plugin.cpp, src/plugin.hpp
  src/Quant8.cpp            (module + widget per §§2–13)
  src/ScaleData.hpp         (Rack-free factory scale tables incl. Colundi list, quantize search)
  src/ScalaParser.hpp       (Rack-free .scl parser/writer per §10)
  res/Quant8.svg            (420×380 panel per §2)
  presets/Quant8/*.vcvpreset (27 factory scale presets per §13)
  tools/generate_presets.py (preset generator + name-list assertion, build-time only)
```

Per the workspace Build Checklist (Gates 1–8 equivalent for this project), plus Quant8-specific tests (standalone harnesses against `ScaleData.hpp`/`ScalaParser.hpp`):

1. Parser: the owner's `Colundi.scl` parses to 38 degrees (0 + 37) with last value 12141.34485; the Scala spec's meantone example parses with mixed cents/ratios; truncated/bad-count/negative-ratio files are rejected without state change.
2. Quantize (Repeating): Chromatic input 0.4 V (C4+480c) → nearest 0.4167 V (500c), Down → 0.3333 V, Up → 0.5 V; Major scale wraps across the octave (input 1190c Up → next root +0c).
3. Absolute/Colundi: with Reference 440 Hz at degree index 29, input 440 Hz (0.75 V… C4-relative volts `log2(440/261.626)`) quantizes to itself; input midway between degrees 29 and 30 snaps nearest per direction rules; no wrap at the list ends (clamps to first/last degree pitch).
4. Root CV: Root C + Root CV +2 V at +100% attenuator transposes the effective root by +2 semitones (wrap into pitch class), display speaks D.
5. Direction CV zones: 0 V Nearest, 5 V Up, 10 V Down effective displays.
6. Voice Split: poly input with channels at C4/E4/G4 (0, 0.333, 0.583 V) in Split+Global Major produces mono outputs 1–3 at the same quantized pitches and outputs 4–8 at root C; Per Voice mode with voice 2 set to Minor Pentatonic quantizes channel 2 differently from channel 1.
7. Persistence: JSON round-trip with a loaded custom scale restores degrees, name, per-voice indices, and reference settings; corrupt fields (count mismatch, NaN cents in JSON) clamp/reject safely to the previous scale.
8. Static: 11 params / 10 inputs / 8 outputs (+status field last) once each in §4 order; no duplicate names; widgets inside 420×380; preset generator name list matches `ScaleData.hpp` order.
9. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end, including Colundi tuning judgement against the reference video/audio if the owner supplies it.

## 15. Clone decisions and deviations summary

- Colundi is implemented as an absolute-pitch collection with Reference Frequency/Degree mapping (Tubbutec µTune method), not as a repeating Scala scale, and is also reachable through the generic Absolute behaviour for loaded files (§8).
- Non-western factory scales (Rast, Bayati, Persian, Pelog, Slendro) are cent approximations documented in §7; they are starting points for musical exploration, not ethnomusicological claims.
- Voice Split missing-channel behaviour (quantized root pitch) and the Global→Per Voice copy-on-switch (§9) are clone choices where the original hardware concepts do not map one-to-one to Rack cables.
- No gate, clock, sequencer, arpeggiator, or MIDI functions exist on this module by owner decision; external Rack sequencers drive it through pitch/gate patching around the module.

## 16. Acceptance criteria

Complete when implemented exactly as above, checklist gates pass (including §14 parser/quantize harnesses and the preset-generator assertion), packaging/installation is hash-verified in the owner-confirmed test-build location on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.

## 17. Amendment (2026-12-11, owner-requested): voice renaming

- Each of the eight voices may carry a custom name (default: none, spoken as "Voice N"). The context menu gains a single inline text field for the selector-chosen voice, labelled "Rename selected voice <voice label> (type then Enter):" and pre-filled with its current custom name (placeholder shows the default), resolving the target from the Voice selector parameter value at menu-build time. (History: a focused-port item was tried first, but RackAccess keyboard focus is internal to RackAccess and invisible to modules via Rack's selected-widget APIs — verified in RackAccess source and by owner testing — so selector-based targeting is the reliable mechanism; the same conclusion applies to FD16/Crossfire, whose expanders differ only in FD16 Expander using per-channel submenu rows because it has no selector parameter.) Selecting it closes the menu and opens a centred dialogue (dimmed backdrop, panel, "Rename Voice N" heading, text field pre-filled with the current custom name and focused on open, hint line, OK and Cancel buttons). Typing then Enter (in the field), the OK button, or clicking OK commits; Escape, Cancel, or clicking outside the panel cancels. Tab from the field moves to OK. (Superseded same day: custom Rack-widget dialogues are invisible to RackAccess focus — verified owner-reported failure and in RackAccess source, which captures plugin menus into its own native menus and converts menu TextFields into native Edit prompt dialogues. The shipped flow is therefore an inline labelled text field in the context menu for the selector-chosen voice, pre-filled with the current custom name; RackAccess presents it as its native Edit dialogue with OK/Cancel, and with a mouse it is the classic type+Enter menu field, Escape closing the menu. The custom dialogue overlay was removed.) Commits are undoable (ModuleChange "rename voice"); the status field confirms transiently ("Voice N renamed to X" / "Voice N name cleared"), cleared on the next editor change like other transient status. (Supersedes the original per-voice submenu and the subsequent focused-port attempt.)
- A custom name applies to: the Voice selector spoken value, the Per Voice status text, and both port names — "<name> pitch input" / "<name> pitch output" (owner-chosen format, both normal and Voice Split modes; port names are updated live via PortInfo). Panel SVG labels are static artwork and do not change.
- Names are sanitised (control characters stripped, trimmed, capped at 48 characters), stored per voice in patch JSON (`voices[i].name`, additive/backward-compatible), carried by user presets, cleared by `onReset`, and an empty commit restores the default naming. Factory presets carry no names (default naming).
