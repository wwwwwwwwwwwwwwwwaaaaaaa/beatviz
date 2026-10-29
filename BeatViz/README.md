# BeatViz – beat visualiser plugin for FL Studio (VST3)

A mixer-insert plugin that listens to your track and draws it as scrolling notes on a
playhead, with a waveform underneath, a pulsing centre piece, BPM + key readout and four
"track" tabs. Three genre presets: **Ginseng**, **Ambient**, **Opium / Darktrap**.

## Getting the plugin (easiest: let GitHub build it for you, no Visual Studio needed)

1. Make a free GitHub account, create a new empty repository, and upload everything in this
   folder (drag & drop works in the browser; keep the `.github` folder).
2. Open the **Actions** tab -> the "Build BeatViz" run -> wait ~10-15 min (green tick).
3. Scroll to **Artifacts**, download `BeatViz-VST3-windows-latest` (or `macos-latest`), unzip.
4. Copy the `BeatViz.vst3` **folder** to
   - Windows: `C:\Program Files\Common Files\VST3\`
   - macOS: `/Library/Audio/Plug-Ins/VST3/`

## Or build it yourself

Windows: install Visual Studio 2022 Community ("Desktop development with C++"), CMake and Git, then in a terminal in this folder:

    cmake -S . -B build
    cmake --build build --config Release --target BeatViz_VST3

The result is in `build\BeatViz_artefacts\Release\VST3\BeatViz.vst3`. (JUCE downloads itself.)
macOS: same commands with Xcode command line tools installed.

## Using it in FL Studio

1. Options -> Manage plugins -> **Find installed plugins** (or "Start scan").
2. Put **BeatViz** on the **Master** mixer track (or any track you want to visualise) as an effect.
3. Press play. Open the little menu button (bottom-right of the plugin) for settings.

Streaming: capture the plugin window in OBS (Window Capture). The window is resizable and keeps
a phone-style 9:16 shape, which is good for vertical video too.

## How it works / things to know

* The plugin only hears audio, not MIDI. Each tab is a frequency band; peaks in that band
  become notes (pitch = height, loudness = the number next to the playhead dot).
  Tabs are fixed per preset: Ginseng = pluck/lead/bass/chords, Ambient = pad/texture/sub/air,
  Opium = 808/stabs/lead/hats (hats are shown as hits, not pitches).
* Notes scroll **left to right**: they come in from the left (upcoming, bright), cross the playhead
  when you hear them, then trail off to the right (played, dim).
* **Lookahead** (default 0.5 s): the audio is delayed by that amount so the visuals can show
  notes *before* they play (the bright notes on the left). FL Studio compensates this delay
  automatically on mixer tracks, so playback stays in time. Set it to "Off" if you want zero
  latency (e.g. when playing live); then notes only appear at the playhead.
* **Sensitivity**: higher = more notes, lower = only the clear ones. **Sync (ms)** nudges note timing
  if the notes look early/late against the sound. **Glow** is the bloom strength.
* **Title**, **background image** (gets blurred + darkened like your reference) and a **centre image**
  (shown inside the diamond) are in the settings panel and are saved with the project.
* BPM comes from FL. Key is detected from the audio after a few seconds.
* Dense mixes are hard for any audio-only note detector: expect it to be best on sparse beats
  (which suits ambient/trap). Tweak Sensitivity per track.
