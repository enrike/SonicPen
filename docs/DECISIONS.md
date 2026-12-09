# SonicPen — decisions

Decisions taken while porting the web version (`web/sonicpen.html`) to JUCE. General ones belong in
the [ixi JUCE guide](https://github.com/enrike/ixi-juce-guide).

## Port

- **Everything the web version does is in v0.1.0**: drawing tools, picture under the drawing, the four
  sound sources, three play modes, pitch, reading, space, generators, transforms, *Surprise me*, sessions,
  help. The engine is a sample-for-sample port of the web `SonicEngine` (32-sample sub-blocks, `tanh`).
- **Look:** the light ixi look of the guide (Lauki's LookAndFeel), not the web version's dark theme. The
  web *Day paper* option is kept for the paper itself.
- **Mobile layout dropped:** the editor is 1280 × 940 by default (clamped to the screen), minimum 960 × 600.
  When the window is narrow the top bar hides the site link and the scope first; transport always fits.
- **Volume** moved from the side panel to the top bar, in dB (−60…+6, default −1 dB), as in the other apps.
- **Rec WAV** (24-bit, `Music/SonicPen/`) replaces the web recorder (WebM).
- **Reverb:** convolution with the same seeded 3.4 s noise impulse as the web version, with non-uniform
  partitions (`Convolution::NonUniform {512}`): zero latency and cheap with small host blocks.
- **Paste image** (Ctrl+V) is not supported: load or drag & drop a picture instead.
- **Clear** has no confirmation: Undo (Ctrl/Cmd+Z, 20 steps) brings the drawing back.

## Keys

- **H** opens Help (guide convention), so the **scrub** tool moved from H to **C**. Pen P, Brush B,
  Spray S, Line L, Eraser E, staff lines G, Space play/stop, Esc stop / close help.

## Sessions

- A session is a `.json` file (`"app": "SonicPen"`) with the settings, the paper, the tool state and the
  drawing and picture layers embedded as base64 PNG, so a session file is self-contained. Other apps'
  session files are refused.
- The plugin state stores the current session (same JSON) and the session list as name + file only; the
  files are re-read when a session is opened.

## MIDI

- Any note-on plays the score from the start; CC 120 (all sound off) stops at once and silences the voices,
  CC 123 (all notes off) stops with the normal fade. No pitch/velocity mapping yet.

## Standalone

- **JACK on Linux** (`JUCE_JACK=1`, as Lauki v0.3.0; all ixi apps): JUCE loads libjack at run time, so there is
  no new dependency. The first time the Standalone starts (also over an audio setup saved by an older version),
  if a JACK server answers (jackd or pipewire-jack) it switches to JACK and saves it, so SonicPen is one client in
  qpwgraph / Helvum / Carla (`out_1`, `out_2`; no inputs). The flag `jackChecked` in the settings file makes this
  happen only once: a device chosen later in Audio/MIDI Settings always wins. No server: ALSA as before.

## CI

- Work branches build only the **Linux Standalone** (no tests, VST3, LV2, pluginval or other platforms):
  the owner tests the Linux Standalone, and the tests already run in the session.
- Pushes to `main` and pull requests build **nothing**; merging is not a build.
- The full build (all formats, three platforms, tests, pluginval) runs for a `v*` tag, which is the release
  check, or when asked explicitly (manual "Run workflow").
