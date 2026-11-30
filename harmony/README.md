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

The layout follows the shared Red Media design (graphite with Harmony's violet), and is built
so the thing you need most is the biggest thing on screen:

**Hearing now** - the chord everything makes together (for example `Am7`), what it is in the
song key (`vi of C major - rest`), and its notes with their role (`A R  C b3  E 5  G b7`).
Notes that clash and the chord's feels show underneath. **Hold** (top right) freezes it.

**Song key** - detected from everything you have played, with a confidence meter. Click it to
set the key yourself or lock the one it found. Every roman numeral and suggestion uses this key.

**Progression** - the chords so far as chips with their roman numerals (`C I`, `Am7 vi`,
`F IV`...). Click one to hold it, drag one out as MIDI. The dashed slot at the end shows the
chord you picked to come next.

**Tabs:**

* **Next** - what could come next, steered by a direction you choose:
  * *Natural* - the moves songs make most often from here.
  * *Go home* - release the tension and land on the home chord.
  * *Build tension* - pull away and make the listener lean in.
  * *Lift* - brighter, more open, more hopeful.
  * *Darker* - moodier, often borrowed from the minor key.
  * *Smooth* - chords that share the most notes, so the parts barely move.
  * *Surprise* - colour from outside the key that still connects.

  Each card shows the chord, its roman numeral, one plain reason ("Points at Am: a strong push
  into it next", "Borrowed from the minor key: bittersweet and emotional"), and a tension meter.
  Click a card to hear the move from your chord to it, drag it onto a track. **Outside the key**
  turns borrowed chords, secondary dominants and other colour on or off; **7th chords** swaps
  triads for 7ths.
* **Feels** - Happy, Dreamy, Sad, Dark, Bluesy, Jazzy, Open, Epic, Neo-Soul, Cinematic, each
  with chords on *your* chord's root and a line on why.
* **Build** - pick a feel, then choose the elements yourself: the 3rd, 7th, 9th, 11th, 13th and
  the bass note. The elements that make the feel are outlined.
* **Scales** - the chord's **own key** (not necessarily the song's: `G7` gives G Mixolydian),
  every scale that fits, and which keys the chord lives in.
* **Patterns** - arpeggios, strums and bass lines for the instrument you pick (walking bass,
  Travis pick, Alberti, funk chops...), previewed on a mini piano roll.
* **Tracks** - every linked track with its notes and what each note is in the chord, plus other
  names for the same notes ("Also reads as").

**Keyboard** (bottom) - every note playing, in each track's colour. Violet rings show where the
selected chord would be played.

**Right column** - the selected chord and how it comes out when you drag it:

* **Instrument** (Keys, Electric Guitar, Acoustic Guitar, Bass, Pad/Strings), **Voicing**,
  **Octave**, **Length**, **Rhythm**. Guitar shows a chord box with a real, playable grip.
* **Play / Stop**, **Built-in sound** (previews also go out as MIDI).
* **Drag chord** - drag onto any track.
* **Progression clip** - how many chords and how long each (as played, 1 bar, 2 bars, half bar),
  **Play**, and **Drag progression**: the progression as one clip, with your "next" pick on the
  end. Keys and pads are *voice-led*: each chord picks the inversion closest to the one before,
  so shared notes stay put and the rest move by step, the way a player would.

Note names follow Ableton (middle C = C3).

## The theory behind "Next"

* **Chord function** - every chord in a key is *rest* (I, iii, vi), *moving* (ii, IV) or
  *pull home* (V, vii). Music mostly flows rest, moving, pull home, rest.
* **How common a move is** - a built-in table of how often pop songs move between chords
  (IV goes to I or V, vi goes to IV...).
* **Voice leading** - chords a third apart share two notes, so they sound smooth together;
  the guide counts shared notes and how far the others move.
* **Tension** - from the function, notes outside the key, tritones and b9s.
* **Brightness** - where the chord's notes sit on the circle of fifths compared with the key.
* **Colour from outside the key** - borrowed chords (iv, bVI, bVII in a major key), secondary
  dominants (E7 pointing at Am), the tritone sub (Db7 sliding to C), chromatic mediants and the
  one-note-moves (C to Cm, C to Em).

## Building

Same as the rest of GrooveVault: `build_windows.bat`, or push to GitHub and download the
`GrooveVault-Harmony-Windows` artifact from the Actions run. Unit tests:
`build\harmony\HarmonyTests_artefacts\Release\HarmonyTests.exe`.

Code: `harmony/src/theory` (chord detection, naming, feels, scales, voicings, patterns,
`Guide` for "what comes next"; plain C++), `harmony/src/bus` (the shared-memory link), `HarmonyProcessor` / `HarmonyEditor`
(both plugins, `HM_LINK` picks which one).
