# GrooveVault Harmony (Red Media)

A chord helper for Ableton Live that listens to **every instrument in your song at once**,
names the chord they make together, and gives you variations, scales, arpeggios and voicings
you can drag straight onto any track as MIDI.

It comes as two VST3 plugins:

| Plugin | Where it goes | What it does |
| --- | --- | --- |
| **GrooveVault Harmony** | One MIDI track (its own, or your main keys track) | The main window: live chord, every note playing, feels, scales, arpeggios, history, drag-out MIDI |
| **GrooveVault Harmony Link** | Every instrument track you want it to hear | Tiny and silent. Shares the notes on its track with the Harmony window |

## Why two plugins?

Ableton (like every DAW) never lets a plugin read another track's MIDI. So each instrument
track gets a small **Harmony Link** that tells the **Harmony** window which notes are playing
on that track. The Links talk to Harmony through a shared memory block on your PC, about
30 times a second, with no routing and no extra latency. Your instruments still receive their
MIDI exactly as before: the Link only listens.

## Setup in Ableton Live (2 minutes)

1. Copy both `.vst3` folders to `C:\Program Files\Common Files\VST3\`, then in Ableton
   **Options > Settings > Plug-Ins > Rescan**.
2. Make a new MIDI track and drop **GrooveVault Harmony** on it. This is your chord window.
   (Arm the track or set Monitor to In if you also want to play into it directly.)
3. On each instrument track (bass, keys, guitar, pad...):
   * Click the instrument and press **Ctrl+G** to put it in an Instrument Rack.
   * Show the rack's chain list and drop **GrooveVault Harmony Link** in the empty area
     under the instrument. It becomes a second chain that receives the same MIDI.
   * The Link takes the track's name automatically (you can type a different one) and you can
     tell it what the track **plays** (Bass, Guitar, Keys...).
   * Tip: save that rack as your default instrument rack so new tracks already have a Link.
4. Leave drums out (or tick **Ignore this track** on a Link) so drum hits don't count as notes.

Clips, your keyboard, and arpeggiators before the rack are all heard.

## The window

**Top:** the chord everything makes together, live (for example `Cmaj9`), its notes with their
role in the chord (`C R  E 3  G 5  B 7  D 9`), any notes that clash, and which feels it already
has. **Hold** freezes a chord so you can explore it while the song keeps going.

**Left, Everything playing:** a keyboard lit in each track's colour, then one row per track
with its notes and what each note is in the chord (the bass playing the root, the guitar adding
the 9th...). **Also reads as** lists other names for the same notes (click one to explore it
that way). **Song key** is a running guess from everything you've played.

**Tabs:**

* **Feels** - Happy, Dreamy, Sad, Dark, Bluesy, Jazzy, Open, Epic, Neo-Soul, Cinematic.
  Each shows chords on *your* chord's root that create that feel, with one line on why
  (`Cmaj7(#11)` - "Lydian float, the classic film sound"). Click to hear, drag to a track.
* **Build a feel** - pick a feel, then choose the elements yourself: the 3rd (major, minor,
  sus2, sus4, diminished, augmented, power), the 7th, 9th, 11th, 13th, and which note is in
  the bass. The elements that make the chosen feel are outlined, and every element tells you
  what it does. The chord name and notes update as you click.
* **Scale / key** - the chord's **own key** (not necessarily your song's key: `G7` gives
  G Mixolydian, `Cm7` gives C natural minor, then Dorian, pentatonics...), every scale that fits,
  and which keys the chord lives in with its roman numeral. Click to hear a run, drag it out.
* **Arpeggios** - patterns for the instrument you pick in the bottom bar:
  * Bass: whole notes, root quarters, root 8ths, root-5th, root-5th-octave, octave pump,
    chord tones up, walking (with a chromatic approach into the next chord), funk 16ths,
    pedal 16ths, half-time ballad.
  * Guitar: one strum, pop strum D-D-U-U-D-U, arp up, arp up-down, broken ballad, Travis
    pick, ambient 16ths, palm-muted power 8ths, funk chops.
  * Keys: block, pulse 8ths, broken ballad, Alberti, offbeat stabs, gospel rhythm.
  The roll at the top previews the pattern on the selected chord.
* **History** - every chord change in order with how long it lasted. Click one to hold it.
  **Drag progression** turns the last 4/8/16/all chords into one MIDI clip using the current
  instrument and rhythm (lengths as played, or 1/2/half bar each).

**Bottom bar:** the selected chord, a guitar chord box when a guitar is chosen, and the
settings every drag uses:

* **Instrument** - Keys, Electric Guitar, Acoustic Guitar, Bass, Pad/Strings. Guitar voicings
  are real 6-string shapes (playable, max 4-fret stretch, correct bass note, open chords on
  acoustic). Bass gives the bass note in bass-guitar range. Keys give a left-hand bass plus a
  right-hand chord around middle C. Pad spreads over three octaves.
* **Voicing** (keys/pad) - Close, Open (drop-2), Wide.
* **Octave**, **Length** (1, 2, 4, 8 bars), **Rhythm / arpeggio**.
* **Play / Stop** - hear it on the built-in sound. Previews also go out as MIDI, so you can route
  the Harmony track to any instrument (MIDI From: Harmony track) and hear it there.
* **DRAG MIDI** - drag onto any track. Every card and pattern can also be dragged directly.

Note names follow Ableton (middle C = C3).

## Building

Same as the rest of GrooveVault: `build_windows.bat`, or push to GitHub and download the
`GrooveVault-Harmony-Windows` artifact from the Actions run. Unit tests:
`build\harmony\HarmonyTests_artefacts\Release\HarmonyTests.exe`.

Code: `harmony/src/theory` (chord detection, naming, feels, scales, voicings, patterns; plain
C++), `harmony/src/bus` (the shared-memory link), `HarmonyProcessor` / `HarmonyEditor`
(both plugins, `HM_LINK` picks which one).
