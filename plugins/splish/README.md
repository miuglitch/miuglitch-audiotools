# Splish

Procedural MIDI clip generator (plugin code `Spls`). The generator lives in
`seq/splish/` with no JUCE in it, so Splæsh can run the exact same code per step.

## Using it in Ableton Live
Live can't load VST3 MIDI effects, so Splish registers as an instrument with MIDI out.
- Live playback: put Splish on a MIDI track, then on another MIDI track set
  *MIDI From* to that track / Splish. The clip loops in time with the transport.
- Clip: drag anywhere in the piano roll's note area onto a MIDI track.

## Controls
- **Length**: Sync (1/64 note to 128 bars) or Time (ms / s).
- **Notes**: synced counts snap to musical divisions (T / D add triplet and
  dotted counts). Free counts go up to 500,000. **Max notes** caps everything.
- **Key**: root (C3 = MIDI 60) and Ableton's scale list. With the scale on,
  pitch, scatter and arp all stay in the scale.
- **Arp**: chord (scale degrees when a scale is on, intervals when not),
  octave steps, arp type. Arp Amount curve = chance a note is arpeggiated.
- **Seed / New seed**: scatter and random arp are repeatable until you roll a new seed.

Every field: drag up/down, mouse wheel, or click to type. Shift = fine.

## Curves (one editor, tabs, other curves shown behind at the overlay opacity)
| Curve | Range | Default |
|---|---|---|
| Distribution | note density, 50% = even | 50% → 50% |
| Note Length | 0% = 1/4096 note, 100% = back to back, 200% = overlap | 100% → 98% |
| Pitch | a note per node | C3 → C3 |
| Scatter | share of the scatter amount | 100% → 100% |
| Arp Amount | chance a note gets the arp | 100% → 100% |
| Velocity | 1–127 | 100 → 100 |

Drag nodes, drag the small circle on a segment to bend it, drag empty space to
draw on the grid, Shift-drag to draw steps, double-click to add or delete a
node, right-click to delete. The editor shares the piano roll's zoom and grid.

Piano roll: drag the ruler up/down to zoom, left/right to scroll, double-click
the ruler to fit. Ctrl + wheel zooms, wheel scrolls.
