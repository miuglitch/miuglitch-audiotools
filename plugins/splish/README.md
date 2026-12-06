# Splish

Procedural MIDI clip generator (plugin code `Spls`).
Fonts: Bungee (title) and Barlow Semi Condensed (interface), both SIL Open
Font License, embedded from `assets/fonts/`. Logo: `assets/MiuLogo.svg`. The generator lives in
`seq/splish/` with no JUCE in it, so Splæsh can run the exact same code per step.

## Using it in Ableton Live
Live can't load VST3 MIDI effects, so Splish registers as an instrument with MIDI out.
- Live playback: put Splish on a MIDI track, then on another MIDI track set
  *MIDI From* to that track / Splish. The clip loops in time with the transport.
- Clip: drag the DRAG MIDI button (or the piano roll) onto a MIDI track.
- SYNTH (top right) turns on a simple triangle preview synth on the audio output.

## Controls
- **Length**: Sync (1/64 note to 256 bars) or Time (ms / s).
- **Notes**: synced counts snap to musical divisions (TRIP / DOTS add triplet and
  dotted counts). Free counts go up to 500,000.
- **Key**: root (C3 = MIDI 60) and Ableton's scale list. With the scale on,
  pitch, scatter and arp all stay in the scale. Moving the root also shifts
  the pitch curve (root − C3 semitones).
- **Arp**: chord (scale degrees when a scale is on, intervals when not),
  octave steps, arp type (31 types: Live's set plus Alberti, Broken Thirds,
  Rolling, Cascade, Brownian Walk, Random Other/Once, and number-sequence
  walks: Plain Hunt (change ringing), Euclid Stride, Golden Ratio, Fibonacci,
  Thue-Morse, Gray Code, Collatz, Logistic Chaos, Prime Skip). The orange
  frame sketches the selected pattern. The Arp Amount curve blends each note from its
  plain pitch (0%) to its full arp offset (100%).
- **Velocity** (velocity tab): the Velocity curve is the velocity (default 100),
  scattered like pitch, with up / down / bipolar, amount and chance.
- **Legato extend** (note length tab): adds 0–100% of the gap to the next note
  on top of the Note Length curve. Same-pitch overlaps are cut at the next note.
- **Seed / New seed**: the clip is baked; scatter and random arp only change when you roll a new seed.
- **MIDI in** (key follow): Off or On. An incoming key moves the pattern from
  the root, by scale steps with a scale on (staying in key), by semitones without.
  Last key held wins. RETRIGGER (orange) restarts the pattern on each key;
  LATCH (teal) transposes it and keeps going. HOLD keeps it playing after
  release; stop it by pressing the same key again, turning Hold off, or
  stopping the host. The sustain pedal works as Hold. KEY VEL scales the
  pattern's velocities by the incoming velocity (in Settings).
- **Note range** (bottom-left of the piano roll): every note is folded by
  octaves into Lowest..Highest (default C0..C7), including key-follow output.
- **Chord / arp browsers**: click the chord or arp field for a pop-up grid
  (name, thumbnail, intervals or step order); clicking one picks it.
- **Settings** (cog, top right): visual style (Default, Sand, Airwolf, Cave
  Diver Trauma; shared by all instances, saved in Documents/MIUGLITCH/Splish/Settings.xml),
  max notes (safety limit, default 10,000), Key Velocity.
- **Mod Wheel** curve tab: sends CC1 across the clip while playing (once the
  curve is edited; untouched it sends nothing), and is written into dragged clips.
- **Distribution scatter** (distribution tab): moves each note's start at
  random, up to halfway to its neighbours at 100%, so notes never cross or
  overlap. Applied before note length, so gaps are still possible.
- **Shuffle** (distribution tab): swings every second note of the chosen
  resolution (1/2 to 1/32). 0% is straight, 100% pushes it onto the triplet.
- **Scatter Range / Scatter Amount** (scatter tab): Range is the furthest a
  note can travel (semitones, snapped to the scale). Amount is the share of
  notes that move; at 100% every note moves somewhere between its own pitch
  and the range (never snapped back onto its own pitch).
- **CHORD** (Arp row): every note plays as a chord of the chosen type (and
  the Chords lane). ARP on turns CHORD on and arpeggiates that chord; CHORD
  off turns ARP off. Scatter works on each chord note; **LOCK CHORDS** (Scatter
  tab) moves whole chords instead, by scale steps with the scale on. With
  Retrigger Pitch, each chord note keeps its own rate and the hits interleave.
- **Chords / Arp tabs** (experimental; the Chords lane needs CHORD on, the
  Arp lane ARP on): stepped lanes that change the chord or arp pattern over
  time. While a lane's tab light is on it decides every step on its own,
  whatever the CHORD / ARP buttons say: an empty
  Chords step plays single notes, an empty Arp step plays no arp. Painting a
  lane switches it on. The dice fills the grid steps with random highlighted
  entries and leaves about one in four empty.
- **Length switch**: SYNC, FREE (ms / s) or MANUAL. In Manual the Scan knob
  (0–100%, automatable; greyed out otherwise) becomes the playhead: notes play
  as it passes them, either way, and the transport no longer moves it. The
  clip length from Sync / Free still applies.
- **Pitch Bend** tab: like Mod Wheel, sends pitch bend (−100%..+100%) once
  edited, and writes it into dragged clips.
- **Step editing** (Chords / Arp tabs): drag a step to move it (also to
  another row), click it to delete it, drag its ends to lengthen or shorten it
  (the dragged step wins over its neighbours). Right-click still erases to
  the grid. Hold Alt while dragging to switch snap off.
- **Editors** zoom on their own (independent of the piano roll), show the
  playhead, and have their own zoom-to-fit button.
- **Tab lights**: every curve / lane tab has a small light next to its name.
  Off bypasses the whole tab: the curve falls back to its default, and the
  controls on that tab stop acting (Distribution: scatter and shuffle; Note
  Length: legato extend; Scatter: all pitch scatter; Velocity: velocity scatter).
- **Key**: with Scale on the key is absolute; chromatic MIDI-in follow is
  snapped back into the key. The CHORDS... / ARP PATTERNS...
  button picks which ones the lane shows (click to highlight, again to
  remove); programmed steps keep their chord even if it is removed from the
  list. Grid X and Snap apply. Right-click / Alt-drag clears a range.
- **Retrigger Pitch** (top bar, red): instead of each note, Splish plays the
  root key over and over at the note's frequency (A at 440 Hz = 440 hits a
  second) for as long as the note lasts, for pitched drums or granular
  sampling. No hit runs past the end of its note. The red cog sets the hit
  length (default 1 ms, never more than 90% of the gap between hits; the field
  shows the rate and note it equals) and the max rate (also shown as a note) (default 2,000 Hz; higher notes
  drop by octaves). A block never holds more than 1,024 hits; above that the
  hits are thinned evenly, so dense patterns can't flood the host. Dragged
  clips still contain the plain notes.
- **Presets**: SAVE / LOAD, stored in Documents/MIUGLITCH/Splish/Presets, or
  a folder picked with "Select preset folder..." in the preset list. The list
  starts with "Default preset" (what new instances load); "Set current as
  default" overwrites it (Documents/MIUGLITCH/Splish/Default.splish). Settings
  > Reset to default puts the built-in factory settings back (the old default
  is kept as Default.splish.bak).

Every field: drag up/down, mouse wheel, click to type, or focus it and type /
use the arrow keys. Shift = fine. Double-click = default (toggles too). A field
being typed in can still be dragged. Musical fields (length, notes, root,
lowest / highest) show a list when clicked; typing jumps the list to a match.
Clicking anywhere else closes a field. The hint bar (lower right) explains
whatever is under the mouse. Switching Sync/Time keeps the clip length
(converted at the host tempo, snapped to the nearest synced length).

With a scale on, the piano roll only shows the notes of the scale.

## Curves (one editor, tabs, other curves shown behind at the overlay opacity)
| Curve | Range | Default |
|---|---|---|
| Distribution | relative note density 0–100% (any flat line is even) | 100% → 100% |
| Note Length | 0% = 1/4096 note, 100% = back to back (Legato extend adds on top) | 100% → 98% |
| Pitch | a note per node | C3 → C3 |
| Scatter | share of the scatter range | 100% → 100% |
| Arp Amount | blend toward the arp | 100% → 100% |
| Velocity | MIDI velocity 0–127 | 100 → 100 |
| Mod Wheel | CC1 value 0–127 | 0 → 0 (off until edited) |

Drag empty space to box-select (Ctrl adds), drag a node to move it or the
whole selection, Delete / right-click deletes, Ctrl+A selects all. Drag the
small circle on a segment to bend it. Shift-drag draws steps on the grid,
Alt-drag draws lines through grid points. Double-click adds or deletes a node.
Undo / Redo (Ctrl+Z / Ctrl+Shift+Z) are the arrows in the top bar; Reset (this
curve to default) is above the editor. Grid X / Grid Y (default 8 x 8) set the
curve grid; SNAP (default on) snaps nodes to it, Alt while dragging a node
does the opposite. SMOOTH (per curve) rounds off corners and steps, like a
Serum LFO's smooth. The editor shares the piano roll's zoom; the piano roll's
grid menu (its top-left corner) picks Auto or a fixed division, including triplets.

Piano roll: drag the ruler up/down to zoom, left/right to scroll, double-click
the ruler to fit. The mouse wheel zooms (over the keys: zooms pitch), Shift + wheel scrolls.
On a trackpad, sideways swipes scroll time and up/down swipes scroll pitch;
Ctrl + swipe zooms. The square button next to the grid menu zooms to fit.
TRIP / DOTS add triplet / dotted lines on top of the straight grid. Drag up/down on the keys
to zoom vertically, wheel over the keys scrolls pitch, double-click the keys
to fit. Middle-mouse drag pans (piano roll and curve editor). The velocity tab
shows the notes' velocities on the same scale as the curve.
