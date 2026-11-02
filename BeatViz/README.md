# BeatViz – note visualiser for FL Studio (VST3)

Two small plugins come out of the build, in the same folder:

* **BeatViz MIDI** – an instrument that makes no sound. Add it to the **Channel Rack**. It draws your notes.
* **BeatViz Tap** – an effect for the **Master** mixer track. It doesn't change your sound; it only tells
  BeatViz how loud the beat is, so the waveform at the bottom follows your real master channel.
  (Without the Tap, the strip falls back to little pulses from your MIDI notes.)

## Install
1. Upload the project to a GitHub repo, let the "Build BeatViz" action run (Actions tab).
2. Download the **BeatViz-VST3-windows-latest** artifact and unzip it. Copy BOTH folders
   (`BeatViz MIDI.vst3` and `BeatViz Tap.vst3`) into `C:\Program Files\Common Files\VST3\`.
   Delete any older BeatViz.vst3 from earlier versions.
3. FL Studio: Options -> Manage plugins -> Find installed plugins.

## Use it
1. Channel Rack: **+** -> **BeatViz MIDI**. Mixer: put **BeatViz Tap** on the Master track.
2. In BeatViz MIDI's piano roll, paste the notes you want to see. Use FL's **note colour number**
   (the 1-16 grid at the top-left of the piano roll; select notes first, then pick a number) to send
   them to a tab: number 1 -> Tab 1, 2 -> Tab 2 ...
3. Press play. The first time through your pattern the notes appear as they play; BeatViz remembers them,
   so from the second pass on they are already there (dim) and light up when the white line reaches them.
   Set **Notes -> Loop length** to your pattern length (or leave Auto).
4. Round menu button (bottom-right):
   * **Tabs**: names (FL doesn't share pattern names), Show/hide, note colour number per tab.
   * **Notes**: lowest note, height, move up/down, spread, loop length. Notes never move by themselves.
   * **Look**: title, style (Ginseng / Ambient / Opium-Darktrap), glow, scroll direction.
   * **Backdrop**: colour picker, blur, darkness, cinema bars, background/centre pictures.

## Good to know
* FL only sends a note when it plays, so notes can't be shown before BeatViz has heard the pattern once.
* If you delete a note from the pattern it disappears from BeatViz after about two passes.
* If your pattern is longer than the Loop length, set Loop length to match (or use Auto).
