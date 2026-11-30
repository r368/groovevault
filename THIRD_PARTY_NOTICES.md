# Third-party notices

## Groove MIDI Dataset (bundled with GrooveVault Drums)
- Source: https://magenta.tensorflow.org/datasets/groove (groove-v1.0.0-midionly.zip)
- Authors: Jon Gillick, Adam Roberts, Jesse Engel, Douglas Eck, David Bamman (Google Magenta).
  "Learning to Groove with Inverse Sequence Transformations", ICML 2019.
- Licence: **Creative Commons Attribution 4.0 International (CC BY 4.0)**, https://creativecommons.org/licenses/by/4.0/
- Changes made: notes are remapped from Roland TD-11 numbers to General MIDI, and 2- and 4-bar
  loop slices are cut from the full performances. The original files are kept unchanged.
- Attribution is also shown in the plugin's About box.

## GrooveVault Melodic Pack (bundled with GrooveVault Melodic)
- Original chord and bass patterns generated for this project by `tools/make_melodic_pack.py`.
- No third-party MIDI. Owned by Red Media.

## Built-in drum kit and synth
- All sounds are synthesised in code (`src/engine/KitSampler.cpp`, `src/engine/PolySynth.cpp`).
- No third-party samples.

## SQLite 3.54.1
- Source: https://sqlite.org (amalgamation vendored in `libs/sqlite`, taken from the better-sqlite3 npm package).
- Licence: public domain.

## JUCE 8
- Source: https://github.com/juce-framework/JUCE (fetched at build time, tag 8.0.10)
- Licence: JUCE 8 licence (AGPLv3 or commercial JUCE licence; the Starter/Personal tier no longer requires a splash screen).
- **Re-check the licence tier before any paid release.**

## Inter and JetBrains Mono (interface fonts)

- Inter by Rasmus Andersson, JetBrains Mono by JetBrains.
- Licence: **SIL Open Font License 1.1**. Full texts: `resources/fonts/Inter-LICENSE.txt`, `resources/fonts/JetBrainsMono-OFL.txt`.
- Embedded in the plugin binaries for the user interface only.
