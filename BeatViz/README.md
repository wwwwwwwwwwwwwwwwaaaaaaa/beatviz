# BeatViz MIDI – note visualiser instrument for FL Studio (VST3)

An instrument that makes no sound. You add it to the **Channel Rack**, put notes in its piano roll
(usually copied from your melody), and it draws them: a white playhead, notes that cross it, the
note name (like G4) on the note being played, a pulse strip underneath, BPM and key at the top.

## Install (GitHub builds it for you)
1. Upload the project to a GitHub repo and let the "Build BeatViz" action run (Actions tab).
2. Download the **BeatViz-VST3-windows-latest** artifact and unzip it.
3. Copy the **BeatViz MIDI.vst3** folder into `C:\Program Files\Common Files\VST3\`
   (delete any old BeatViz.vst3 from earlier versions).
4. FL Studio: Options -> Manage plugins -> Find installed plugins.

## Use it
1. Channel Rack: click **+**, choose **BeatViz MIDI** (it is an instrument now).
2. Open its piano roll. Copy your melody/808/etc. notes from their patterns and paste them here.
3. **Note colour = MIDI channel = tab.** Select notes and give them a colour (colour 1 -> Tab 1,
   colour 2 -> Tab 2, ...). FL sends the colour as the MIDI channel number.
4. Click the round menu button (bottom-right):
   * **Tabs**: type a name for each tab (FL does not share pattern names), tick/untick **Show**,
     set which MIDI channel each tab listens to ("Any" = everything left over).
   * **Notes**: click a tab at the top first, then set its **Lowest note**, **Height** and
     **Move up / down**. Notes never move by themselves.
   * **Look**: title, style (Ginseng / Ambient / Opium-Darktrap), glow, scroll direction, pictures.

## Good to know
* FL only sends a note at the moment it plays, so the plugin can't show *upcoming* notes.
  Notes appear at the white line and travel away from it.
* The sound is not affected: this plugin outputs silence.
