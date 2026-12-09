# SonicPen

A graphic-score synthesizer by [ixi audio](https://www.ixi-audio.net): draw on the paper, or drop a picture on it,
and SonicPen plays the image. A playhead sweeps across the score and every mark under it becomes sound —
height is pitch (snapped to a scale), the strength of the mark is loudness, colour is stereo position and timbre.
Standalone app plus VST3, AU (macOS) and LV2 (Linux) instrument plugins, built with JUCE. License: GPL v3.

![SonicPen: the score on the left, the sound panel on the right](docs/screenshot.png)

SonicPen started as a web page (kept in `web/sonicpen.html`); this is the native version of the same instrument.

## How it works

- **The paper is the score.** Draw with pen, brush, spray or lines, erase, undo; load a picture under the
  drawing (fit or fill). The image is analysed on a 256 × 256 grid every time it changes.
- **Play the image:** *Across* (a playhead sweeps left to right), *Down* (it falls from top to bottom) or
  *All at once* (the whole picture as one sustained chord); scan time, loop, and scrub by hand with the scrub tool.
- **Sound source:** Lines, Spectral, Breath or Pluck, with tone, glide, shimmer, ring and brightness.
- **Pitch:** scale and key, lowest note, range in octaves, frequency grid.
- **Reading the image:** Ink, Light or Dark; ignore faint marks, contrast; colour places sound in space and
  adds grain to the timbre.
- **Space:** tone filter, echo and reverb, then a gentle compressor.
- Generators and transforms (retrograde, inversion, rotate, *Surprise me*) make new scores from a seed.
- Sessions (settings + drawing + picture) are saved as `.json` files and kept in a session list.
- **MIDI:** any note-on plays the score from the start; CC 120 / 123 stop.
- *Rec WAV* records the output to `Music/SonicPen/`.

Press **Help** in the app for the full description and the keyboard shortcuts.

## Platforms and formats

| Platform | Standalone | VST3 | AU | LV2 |
|----------|:----------:|:----:|:--:|:---:|
| Linux    | ✓ | ✓ |   | ✓ |
| Windows  | ✓ | ✓ |   |   |
| macOS (universal) | ✓ | ✓ | ✓ |   |

## Download and install

Tagged versions are published under *Releases* (`SonicPen-vX.Y.Z-<Linux|macOS|Windows>.zip`); test builds are under
*Actions* → run → *Artifacts*. Each package has the folders `Standalone/`, `VST3/`, `AU/` or `LV2/`,
plus this README and the license.

SonicPen is an instrument: put it on a MIDI/instrument track and rescan plugins in your DAW.

- **Linux:** run `Standalone/SonicPen` (if it does not start after downloading from *Actions*, make it executable:
  `chmod +x Standalone/SonicPen`). Copy `VST3/SonicPen.vst3` to `~/.vst3/` and `LV2/SonicPen.lv2` to `~/.lv2/`.
  The Standalone uses JACK (also PipeWire's JACK) when a JACK server is running the first time it starts, so
  it shows up as its own client in qpwgraph / Helvum / Carla; otherwise ALSA. Change it in *Options → Audio/MIDI
  Settings…*: that choice is kept.
- **Windows:** run `Standalone/SonicPen.exe`. Copy `VST3/SonicPen.vst3` to `C:\Program Files\Common Files\VST3\`.
  The files are not signed: SmartScreen may warn the first time (*More info* → *Run anyway*).
- **macOS** (Apple Silicon and Intel): drag `Standalone/SonicPen.app` to `/Applications`, copy
  `VST3/SonicPen.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `AU/SonicPen.component` to
  `~/Library/Audio/Plug-Ins/Components/`. The builds are **not signed** yet: open the app the first time with
  right-click → *Open*, or remove the download quarantine in Terminal:
  `xattr -dr com.apple.quarantine /Applications/SonicPen.app ~/Library/Audio/Plug-Ins/VST3/SonicPen.vst3 ~/Library/Audio/Plug-Ins/Components/SonicPen.component`

## Building

Requirements: CMake ≥ 3.22 and a C++17 compiler. JUCE 9.0.6 is downloaded automatically
(or pass `-DJUCE_DIR=<path>` to use a local checkout).
On Linux (Debian/Ubuntu): `sudo apt install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxi-dev libfreetype-dev libfontconfig1-dev libjack-jackd2-dev lv2-dev`

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Output in `build/SonicPen_artefacts/Release/`. For a universal macOS build add
`-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
Tests: `ctest --test-dir build -C Release` (on a headless Linux: `xvfb-run ctest …`).

## Building on GitHub

`.github/workflows/build.yml` builds, runs the tests and pluginval, and packages. Work branches and pull requests
build Linux only; `main`, `v*` tags and manual runs build Linux, macOS and Windows. A `v*` tag also publishes a
Release with one zip per platform. macOS signing is optional (see `docs/macos-signing.md`).

## Contents

- `plugin/Source/` — plugin code (DSP in `dsp/`, user interface in `ui/`).
- `plugin/tests/` — engine tests, integration tests and a VST3/LV2 test host.
- `packaging/` — macOS signing script used by the CI.
- `web/sonicpen.html` — the original web version (reference).
- `docs/DECISIONS.md` — decisions taken while porting.

## License

GPL v3 or later — see `LICENSE`. © ixi audio.
