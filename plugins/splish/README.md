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
- **Length**: Sync (1/64 note to 128 bars) or Time (ms / s).
- **Notes**: synced counts snap to musical divisions (T / D add triplet and
  dotted counts). Free counts go up to 500,000. **Max notes** caps everything.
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
- **Velocity** (velocity tab): a base velocity scattered like pitch, with
  up / down / bipolar, amount and chance.
- **Seed / New seed**: the clip is baked; scatter and random arp only change when you roll a new seed.
- **MIDI in** (key follow): Off, Diatonic (an incoming key moves the pattern by
  scale steps from the root, staying in the scale), Chromatic (semitones).
  Last key held wins. RETRIGGER (orange) restarts the pattern on each key;
  LATCH (teal) transposes it and keeps going. HOLD keeps it playing after
  release; stop it by pressing the same key again, turning Hold off, or
  stopping the host. The sustain pedal works as Hold. KEY VEL scales the
  pattern's velocities by the incoming velocity.
- **Note range** (bottom-left of the piano roll): every note is folded by
  octaves into Lowest..Highest (default C0..C7), including key-follow output.
- **Presets**: SAVE / LOAD, stored in Documents/MIUGLITCH/Splish/Presets.

Every field: drag up/down, mouse wheel, click to type, or focus it and type /
use the arrow keys. Shift = fine. Switching Sync/Time keeps the clip length
(converted at the host tempo, snapped to the nearest synced length).

With a scale on, the piano roll only shows the notes of the scale.

## Curves (one editor, tabs, other curves shown behind at the overlay opacity)
| Curve | Range | Default |
|---|---|---|
| Distribution | relative note density 0–100% (any flat line is even) | 100% → 100% |
| Note Length | 0% = 1/4096 note, 100% = back to back, 200% = overlap | 100% → 98% |
| Pitch | a note per node | C3 → C3 |
| Scatter | share of the scatter amount | 100% → 100% |
| Arp Amount | blend toward the arp | 100% → 100% |
| Velocity | share of the velocity scatter amount | 100% → 100% |

Drag empty space to box-select (Ctrl adds), drag a node to move it or the
whole selection, Delete / right-click deletes, Ctrl+A selects all. Drag the
small circle on a segment to bend it. Shift-drag draws steps on the grid,
Alt-drag draws lines through grid points. Double-click adds or deletes a node.
Undo / Redo (Ctrl+Z / Ctrl+Shift+Z) and Reset (this curve to default) are
above the editor. The editor shares the piano roll's zoom and grid;
the grid menu picks Auto (adapts to zoom) or a fixed division, including triplets.

Piano roll: drag the ruler up/down to zoom, left/right to scroll, double-click
the ruler to fit. Ctrl + wheel zooms, wheel scrolls. Drag up/down on the keys
to zoom vertically, wheel over the keys scrolls pitch, double-click the keys
to fit. Middle-mouse drag pans (piano roll and curve editor). The velocity tab
shows the notes' velocities in the lower 60% of the editor.
