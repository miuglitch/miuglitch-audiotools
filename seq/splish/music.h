#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "dsp/polychromatic/scales.h"   // Ableton Live's scale list, shared with Polychromatic

namespace Splish
{

//==============================================================================
// Scales: the same list and order as Ableton Live (GlitchCore::kScales).
//==============================================================================
int numScales();
const char* scaleName (int index);
std::uint16_t scaleMask (int index);

bool inScale (int pitch, int root, std::uint16_t mask);
// Nearest in-scale pitch; a tie goes down.
int snapToScale (int pitch, int root, std::uint16_t mask);
// Move by `steps` notes of the scale (negative = down). `pitch` should be in scale.
int scaleStep (int pitch, int steps, int root, std::uint16_t mask);
int scaleSize (std::uint16_t mask);
// Signed number of scale steps from `from` to `to` (both snapped to the scale first).
int scaleDistance (int from, int to, int root, std::uint16_t mask);
// Moves a pitch by octaves into [lo, hi]; clamps when the range is under an octave.
int foldIntoRange (int pitch, int lo, int hi);

// Ableton naming: MIDI 60 = C3, MIDI 0 = C-2.
std::string noteName (int pitch);

//==============================================================================
// Chords for the arp. `degrees` are 0-based scale steps used when a scale is
// on (so 1-3-5 is diatonic), `semis` are the chromatic intervals used when it
// is off (so 1-3-5 is a major triad and 1-b3-5 a minor one).
//==============================================================================
struct ChordDef
{
    const char* name;
    int numTones;
    std::array<int, 6> degrees;
    std::array<int, 6> semis;
    const char* title;      // a readable name for the chord browser
};

int numChords();
const ChordDef& chord (int index);

//==============================================================================
enum class ArpType
{
    Up, Down, UpDown, DownUp, UpAndDown, Converge, Diverge, ConAndDiverge,
    PinkyUp, ThumbUp, Random, Chord,
    // added 2026-12 (appended so saved presets keep their type)
    DownAndUp, PinkyUpDown, ThumbUpDown, RandomOther, RandomOnce, Brownian,
    Alberti, BrokenThirds, Rolling, Cascade, PlainHunt, EuclideanStride,
    Golden, Fibonacci, ThueMorse, GrayCode, Collatz, Logistic, PrimeSkip,
    NumTypes
};

const char* arpTypeName (ArpType t);

// The cycle of tone indices a cyclic arp type walks through, for `numTones`
// tones. Empty for the non-cyclic types (random, chaotic, number sequences)
// and Chord; use Splish::arpIndices for those.
std::vector<int> arpSequence (ArpType t, int numTones);

//==============================================================================
// Host-synced clip lengths: 1/64 note up to 256 bars.
//==============================================================================
struct SyncLength
{
    std::string name;
    double wholeNotes;  // > 0 for note values (1/64 ... 1/2), else 0
    int bars;           // > 0 for bar lengths
};

const std::vector<SyncLength>& syncLengths();
int defaultSyncLengthIndex();               // 4 bars
double syncLengthBeats (int index, double beatsPerBar);

} // namespace Splish
