# GrooveVault by Red Media

Two VST3 instruments that browse MIDI grooves, play them in time with your DAW, and let you
drag them onto a track at the project tempo.

| Plugin | Library | Built-in sound |
|---|---|---|
| **GrooveVault Drums** | Groove MIDI Dataset: 1,150 human-played drum performances plus 2- and 4-bar loop slices (about 6,850 items) | Synthesised drum kit (GM notes) |
| **GrooveVault Melodic** | GrooveVault Melodic Pack: 1,152 original chord and bass grooves (12 keys, major/minor, pop/soul/hip hop/house) | Warm poly synth |

Status: **Phase 1, core loop, plus the drum map converter (early Phase 2).** History, Most Played, presets, random, groove controls and
your own pack imports arrive in Phase 2. Sample to MIDI is Phase 3.

## Build on Windows

You need:
1. **Visual Studio 2022** (Community is fine) with the **"Desktop development with C++"** workload.
2. **CMake 3.22+** (ships with VS 2022; or install from cmake.org and tick "add to PATH").
3. **Git** (CMake uses it to download JUCE 8 on the first build).

Double-click `build_windows.bat`. It builds both plugins and runs the unit tests.
The first run downloads JUCE (a few minutes). Or by hand, from a "Developer Command Prompt for VS 2022":

```
cmake -B build -A x64
cmake --build build --config Release
build\GrooveVaultTests_artefacts\Release\GrooveVaultTests.exe
```

Outputs:
- `build\GrooveVaultDrums_artefacts\Release\VST3\GrooveVault Drums.vst3`
- `build\GrooveVaultMelodic_artefacts\Release\VST3\GrooveVault Melodic.vst3`
- Standalone apps under `build\GrooveVault*_artefacts\Release\Standalone\`

### Install
Copy both `.vst3` folders to `C:\Program Files\Common Files\VST3\`, then in Ableton:
Options > Preferences > Plug-Ins, make sure "Use VST3 Plug-in System Folders" is on, and press Rescan.
They appear under Plug-Ins > Red Media.

The first time each plugin opens it unpacks and indexes its library (a few seconds; a progress bar shows).
Library files live in `%APPDATA%\Red Media\GrooveVault\Drums` and `...\Melodic`.

## Using it

- **For this BPM** ranks grooves by how close they are to the project tempo (half-time and double-time count
  as a match), top 50, at most two from any one performance. **Library** shows everything; **Favourites** shows starred items.
- Click a row to select it. While Ableton plays, the selected groove plays along, locked to the bars and
  retimed to the project tempo. A new selection starts on the next bar (tick "Switch instantly" to change that).
- With Ableton stopped, double-click a row, click its play icon, or press **Audition** to hear it on an internal clock
  (at the Ableton tempo, or untick "Use host BPM" and use the slider).
- **Drag** any row (or the big DRAG MIDI button) onto a MIDI track or clip slot. The clip is written at the current
  project tempo, so it lines up with the bars. **Export...** saves a .mid file instead.

## Drum maps and the MIDI converter (GrooveVault Drums)

Every drum VST puts its drums on different notes. GrooveVault keeps grooves in GM and translates them
on the way out through the **Drum map** chosen in the footer. The map applies to MIDI Out, drag and export.
The built-in kit always plays GM, so it sounds right whatever map you pick.

**Getting a map for your drum VST (e.g. GetGood Drums)**
- **Import a map file:** Maps... > Import map file, or drop the file onto the plugin. It reads
  GrooveVault `.gvmap`, Cubase drum maps (`.drm`), and plain note lists (`.txt`/`.csv`, lines like
  `36 Kick`, `Snare=38` or `C1 Kick`). Drum names are matched automatically ("HH Tip Closed", "Floor Tom 2", "Crash Right"...).
  Anything it can't match is listed so you can set it by hand.
- **Fill in the template:** copy `resources/maps/drum_map_template.txt`, type in the notes from your VST's manual, and import it.
- **Build one in the plugin:** Maps... > New custom map. It starts from GM, so you only change what's different.
  For each drum pick the note your VST uses, and optionally list extra notes it also uses (e.g. hi-hat articulations).
  Saved maps live in `%APPDATA%\Red Media\GrooveVault\DrumMaps`.
- Drums your map doesn't have fall back to the closest one (half-open hat -> open hat, Tom 4 -> Tom 3, China -> Crash 2...).

**Converting a clip from one drum VST to another** (Convert MIDI tab)
1. Drag a MIDI clip from Ableton (or a .mid from Explorer) onto GrooveVault, or use Import MIDI... / Paste (a copied file path).
2. Set "Clip made for" to the map the clip was written for. GrooveVault guesses which drum each note is.
3. Check the table: each note in the clip, how often it's hit, and the drum it's assigned to. Change any drum, press Hear
   to check it, or choose "(ignore this note)" to drop it. The last column shows the note it will export as.
4. Pick the target VST in the footer's Drum map.
5. Drag **DRAG CONVERTED** onto a track, or Export.... **Save to library** adds it to your library (Source: User) so it
   works like any other groove.

## Find by pattern (GrooveVault Drums)

The **Find by pattern** tab finds grooves by where the hits are.

1. Click the grid where you want kicks, snares, hats and so on (16th notes, 1 or 2 bars). Drag to paint. Click a drum's name to hear it.
2. Or fill the grid from a clip:
   - **Capture from track**: put GrooveVault on the track that holds your drum clip, press Capture, then play Ableton. The first bar (or two) the clip plays lands on the grid.
   - **Load clip...**, or drop a `.mid` onto the plugin while this tab is open (in Ableton: right-click the clip > Export MIDI Clip).
   - Set **Clip's notes** to the drum map the clip was written for (GM, or an imported map such as your GetGood kit's), so each note lands on the right row.
3. Matching grooves list underneath with a match percentage. Rows you leave empty don't count, so a kick-and-snare-only search ignores the hats.

**Half-time / double-time.** With "Also match half-time / double-time" ticked, each groove is also tried stretched to twice its length and squeezed to half. Those results are marked `[Half-time]` or `[Double-time]`, and picking one sets **Feel** to match, so it plays (and drags/exports) the way it matched at your tempo.

The filters at the top (style, type, bars, source) narrow the search too. It searches the loops (up to 8 bars) in 4/4.

## Feel: half-time and double-time any groove

The **Feel** box next to the selected groove plays any groove at **Half-time** (twice as long, every hit twice as far apart) or **Double-time** (half as long). It applies to playback, drag and export. A 1-bar loop at double time is repeated to fill the bar.

## Starting Ableton's timeline from the plugin

Pressing play in Ableton always plays the selected groove in sync. To go the other way (press play in
GrooveVault and have Ableton's timeline start), Ableton needs a one-time MIDI mapping, because it doesn't
let VST3 plugins control its transport directly:

1. Install **loopMIDI** (free, by Tobias Erichsen) and create a port (the default "loopMIDI Port" is fine).
2. In GrooveVault, set **Control DAW play** (footer) to that loopMIDI port. The header button becomes **Play DAW**.
3. In Ableton: Options > Preferences > Link, Tempo & MIDI. Under MIDI Ports, turn **Remote** on for the loopMIDI *input*.
4. Press **Ctrl+M** (MIDI Map mode). Click Ableton's **Play** button, then click GrooveVault's **Play DAW**.
   Click Ableton's **Stop** button, then click GrooveVault's **Stop DAW** (start Ableton playing first so the button says Stop).
   Press Ctrl+M again to leave MIDI Map mode.
5. Now Play DAW / Stop DAW start and stop Ableton, and the groove follows the timeline.

GrooveVault sends CC 118 (play) and CC 119 (stop) on MIDI channel 16. In DAWs that let plugins control the
transport, Play DAW works directly with no setup.

## Ableton: hearing the groove on your own instrument (MIDI Out)

Ableton can take MIDI from a plugin on another track:

1. Put **GrooveVault** on a MIDI track (call it "GV"). Set its Output to **MIDI Out** (or **Both** to also hear the built-in sound).
2. Create a second MIDI track with your instrument (Drum Rack, Simpler, any VST).
3. On that second track, set **MIDI From** to **GV**, and in the chooser under it pick **GrooveVault Drums** (or Melodic)
   instead of "Pre FX"/"Post FX".
4. Set the second track's **Monitor** to **In**.
5. Press play. The groove now plays your instrument.

Drums go out in the footer's Drum map (General MIDI by default: kick C1/36, snare D1/38, closed hat F#1/42,
open hat A#1/46, which match an Ableton Drum Rack's pads). Pick or import your drum VST's map to drive it directly.
Ableton's own guide: https://help.ableton.com/hc/en-us/articles/209070189-Accessing-the-MIDI-output-of-a-VST-plug-in

## Project layout
```
CMakeLists.txt               two plugin targets (Drums, Melodic) + unit tests
src/PluginProcessor.*        audio thread: host sync, player, built-in sound, MIDI out
src/PluginEditor.*           UI shell, browser, filters, drag/export
src/engine/Pattern.*         MIDI file region -> tempo-free loop (in beats)
src/engine/GroovePlayer.*    ppq-locked looping, next-bar switching, lock-free pattern hand-over
src/engine/KitSampler.*      synthesised drum kit
src/engine/PolySynth.*       melodic synth
src/engine/DrumMap.*         drum lanes, maps, fallbacks, map file import (.gvmap/.drm/text), GMD -> GM
src/engine/ClipConverter.*   which note in a clip is which drum
src/library/DrumMapLibrary.* built-in + saved maps
src/library/LibraryDB.*      SQLite wrapper (items, favourites, plays, history table)
src/library/Importer.*       bundled pack unzip + index, loop slicing
src/library/Recommender.*    BPM-fit scoring
src/library/LibraryManager.* background first-run indexing
src/export/MidiExporter.*    .mid at host tempo, temp files, 24 h cleanup
src/ui/                      theme, groove list, convert page, map editor
tests/TestMain.cpp           recommender, retiming, next-bar switch, exporter, sounds, importer, drum maps, converter
tools/make_melodic_pack.py   generates the melodic pack
resources/                   bundled zips (embedded into the plugins at build time)
libs/sqlite                  SQLite amalgamation
```

## Automatic Windows builds

Every push to `main` builds both plugins on GitHub (Actions > "Build Windows VST3"), runs the unit tests,
and attaches a **GrooveVault-Windows** zip to the run with both `.vst3` folders, the standalone apps and INSTALL.txt.

## GrooveVault Harmony

A third plugin pair lives in [`harmony/`](harmony/README.md): **GrooveVault Harmony** (a chord window
that hears every track, suggests chord variations by feel, scales, arpeggios and voicings, and drags
them out as MIDI) and **GrooveVault Harmony Link** (a silent per-track sender). See
[harmony/README.md](harmony/README.md) for the Ableton setup.

