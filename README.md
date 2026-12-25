# Multiverse — ECHOSCAPE

A Zoom MultiStomp-style effect chain for **MPC standalone** and the **MPC desktop software** (VST3/AU).
Six pedal slots, each with a pixel LCD screen and footswitch, up to nine knobs per effect, and a library of
**477 Zoom effects** read from the MS-50G, MS-60B, MS-70CDR, G1on/G1Xon, B1on/B1Xon, Four/n-series and
community ZDL packs.


> **Altiverse**: the same chain as an MPC-SDK plugin with a code-drawn neon pedalboard skin, as a fallback in case Multiverse's skin doesn't load on the MPC. Source, previews and release zips are in [`altiverse/`](altiverse/).

## How it uses your Zoom files

Zoom's `.ZDL` effects are machine code for the pedal's TI C6000 DSP chip. The MPC runs ARM Linux, so that
code can't run on it (and copying Zoom's code isn't an option anyway). What Multiverse takes from each file is the effect's
**descriptor**:

| From the file | Used for |
|---|---|
| Effect name and category | Slot screen, browser menu, which Multiverse model voices it |
| Knob names, ranges, defaults | The knob page: same knobs, same steps, same defaults as the pedal |
| Knob descriptions (ZD2 `PRME`) | Help text when you touch a knob |
| Delay-time note values | Tempo sync to the MPC's BPM (e.g. raw 4009 = 1/4 note) |

Each effect is voiced by one of 24 original Multiverse DSP models (drive, amp, comp, EQ, wah, step filter, chorus,
flanger, phaser, tremolo/slicer, pitch, delay ×12 variants, FDN reverb ×12 variants, lo-fi, synth, glitch, and more).
`EFFECTS.md` lists every effect, its knobs and its model. Stock Zoom effects will sound *in the family* of the
originals, not identical.

### Updates: adding new effects

* Drop `.ZDL` / `.ZD2` files (or whole folders) into `Documents/ECHOSCAPE/Multiverse/Effects/`, then press **RESCAN FOLDER**. Or
* press **IMPORT ZDL/ZD2** and pick files or a folder.

Imported effects appear under each category's **Imported** submenu. If a file has the same name and knobs as a
built-in effect, the built-in one is reused. If a firmware update changed its knobs, the new layout is added alongside.
Imported file paths are saved with your MPC project, so they reload with the project.
Tested on all 2,689 uploaded files: 2,684 import. The 5 that don't are Zoom's shared code libraries (`CMN_*.ZDL`), not effects.

## On the MPC: the LED pedalboard

The window (1280×800, made for the MPC Live 3 touchscreen, and it scales) is a pedalboard of six black stompboxes in the MultiStomp style, with labels, name plate and trim in each category's color:

* **Red LEDs** (top and above the footswitch) show the pedal is on. **Metal footswitch** = on/off, with a 10 ms crossfade.
* **Pixel LCD**: white-on-black 128×64 screen with the effect name, knob page and the three knob values. **Tap it to open that pedal's edit page.** Tap the name plate for a quick effect menu.
* **< / >** step through effects in the same category, like the pedal's type buttons.
* **Three knobs per page**. Tap **PAGE** (amber LEDs) to flip through pages 1–3, like the MultiStomp's knob pages.
* **Header**: red 7-segment patch number and patch-name LCD (tap for factory patches), IN/OUT, output meter LEDs, IMPORT, RESCAN.
* **Edit page** (one pedal, full screen): a big pedal with an LCD that lists every knob, a footswitch and < > type buttons on the left. On the right, category tabs with a scrolling effect list, all knobs (up to 9) at once with LED value rings and readouts, help text for the knob you touch, and which Multiverse engine voices the effect. **< SLOT / SLOT >** jumps to the neighbouring pedal, and **BOARD** goes back to the board.
* **Lettering**: each category has its own type style (squashed 3D for dynamics, wave-warped for filters, hard italic for drives, extruded blocks for amps, stencil for cabs, chorus ghosts for mod, 8-bit dot matrix for SFX, echo trails for delays, glow for reverbs, tall for pedals, wireframe for EQ). Each effect gets its own variation, and all of it gets a red/cyan stereoscopic split with random glitch-slice bursts. No font files needed. To use your own, drop `DYN.ttf`, `DLY.otf` etc. into `Documents/ECHOSCAPE/Multiverse/Fonts`.
* The pedal you last touched gets a white outline. That's the one the Q-Link focus knobs control. Delays and reverbs that have a `Tail` knob keep ringing when bypassed.
* **Q-Links**: assign them to *Focus Knob 1–9*. These always control the slot that's on screen, like the pedal's knob pages.
* **Factory patches** (also MPC programs): Glitter Vox (hyperpop), Bit Arp Crunch and Pixel Dungeon (chiptune), Slush Wash,
  PlugnB Glide, Silk Room (future R&B), Idol Shine (K-pop), Stutter Heaven (glitch), Galaxy Pad, Clean Stack.

## Building

Desktop (VST3 / AU / Standalone):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release      # fetches JUCE 8 if ./JUCE is absent
cmake --build build --config Release
```

MPC standalone (ARM64 Linux):

```
cmake -B build-mpc -DMULTIVERSE_MPC=ON -DCMAKE_TOOLCHAIN_FILE=cmake/mpc-aarch64.cmake
cmake --build build-mpc
```

If you're building inside **Akai's MPC plugin SDK**, add `Source/PluginProcessor.cpp`, `Source/PluginEditor.cpp`
and the `Source/` + `Source/dsp/` include paths to the SDK's project template, and use its toolchain file. The
DSP in `Source/dsp/` is header-only standard C++17 with no JUCE or OS dependencies.

## Releases on GitHub

`.github/workflows/build.yml` builds the Windows **VST3** and **CLAP** on every push to `main`. Push a tag (`git tag v1.0.0 && git push --tags`) and it creates a GitHub Release with `Multiverse-v1.0.0-Windows-VST3.zip` and `Multiverse-v1.0.0-Windows-CLAP.zip` attached. MPC Gen 1 / Gen 2 builds need Akai's SDK: see `MPC-BUILD.md`.

## Tests

```
g++ -std=c++17 -O2 -ISource/dsp tests/engine_test.cpp -o engine_test
./engine_test path/to/*.ZDL path/to/*.ZD2
```

This runs every built-in effect on a test loop and checks for NaN, blow-ups and silence. It also checks that the factory
patches resolve, imports any files you pass in, and writes demo WAVs. Current result: 477/477 clean, patches 0 problems.
CPU: all six slots loaded with the heaviest effects use about 3.5% of one desktop core.

## Regenerating the built-in library

`tools/scan.py` → `tools/catalog2.py` → `tools/genlib.py` rebuild `Source/dsp/BuiltinLibrary.h` from a folder of
ZDL/ZD2 files (edit the paths at the top). `scan.py` uses `dump_zdl_descriptor.py` from ZoomMultistompZDL.

## Credits

ZDL/ZD2 format knowledge comes from [ZoomMultistompZDL](https://github.com/themanro/ZoomMultistompZDL) (MIT, Roman Rusinov /
Jannik Assfalg), zoom-zt2, Zoom-Firmware-Editor and ZoomPedalFun. No Zoom DSP code is included. Zoom effect names
and knob help text are Zoom Corporation's. If you sell Multiverse rather than using it yourself, consider
rewording the help text and avoiding Zoom's product names.
