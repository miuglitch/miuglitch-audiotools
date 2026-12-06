#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "curve.h"
#include "music.h"

//==============================================================================
// Splish: a procedural MIDI clip generator.
//
// generate() is a pure function: the same SplishParams + ClipSpec always give
// the same notes, on every machine. The Splish plugin and Splaesh (one
// SplishParams per step) both call it, so they sound identical.
//
// The only thing that differs between the two hosts is where the clip length
// comes from: Splish resolves it from its own length settings
// (resolveClip), Splaesh passes the step length (clipForLength).
//==============================================================================
namespace Splish
{

enum class LengthMode { Sync, Time };
enum class ScatterDir { Up, Down, Bipolar };

enum CurveId
{
    Distribution,   // relative note density over the clip, 0..100% (flat = even)
    NoteLength,     // 0..100% of the gap to the next note (legatoExtend adds on top)
    Pitch,          // MIDI note 0..127, shifted by (root - C3)
    Scatter,        // 0..100% of the scatter range
    ArpAmount,      // 0..100% blend from the plain note to the full arp offset
    Velocity,       // MIDI velocity 0..127 (scatter is added on top)
    ModWheel,       // mod wheel (CC1) 0..127 over the clip; only sent once edited
    PitchBend,      // pitch bend -100..+100% over the clip; only sent once edited
    NumCurves
};

const char* curveName (CurveId id);

constexpr int kMaxNotes = 500000;

// A stepped lane over the clip: each step holds an id from its start x
// (0..1) until the next step. Id -1 means "use the plugin's own setting".
// Ids are fixed (chord / arp type indices), so changing which ones the editor
// shows never changes what is programmed.
struct StepLane
{
    struct Step { double x; int id; };
    std::vector<Step> steps;   // sorted by x; empty = lane off

    int at (double x) const;
    void paint (double from, double to, int id);   // sets [from, to) to id
    bool operator== (const StepLane& o) const;
    bool operator!= (const StepLane& o) const { return ! (*this == o); }
};

struct SplishParams
{
    // Length (ignored by clipForLength, i.e. in Splaesh)
    LengthMode lengthMode = LengthMode::Sync;
    int syncLengthIndex = defaultSyncLengthIndex();
    double timeLengthMs = 2000.0;

    // Notes
    int noteCount = 16;         // snapped to musical divisions when synced
    bool triplets = false;
    bool dotted = false;
    int maxNotes = 10000;       // safety filter on top of noteCount

    // Pitch
    int rootNote = 60;          // C3. Also shifts the pitch curve: root - 60 semitones
    bool scaleEnabled = false;
    int scaleIndex = 0;

    // Every generated note is folded by octaves into this range.
    int noteMin = 24;           // C0
    int noteMax = 108;          // C7

    // Scatter
    ScatterDir scatterDir = ScatterDir::Bipolar;
    int scatterAmount = 12;     // "Scatter Range": how far a note can move, semitones 0..48
    double scatterChance = 0.0; // "Scatter Amount" 0..1: share of notes that move (1 = every note)

    // Note length: extra length on top of the Note Length curve, 0..1 of the
    // gap to the next note. Same-pitch overlaps are cut at the next note.
    double legatoExtend = 0.0;

    // Velocity: the Velocity curve, scattered like pitch
    ScatterDir velocityDir = ScatterDir::Bipolar;
    int velocityAmount = 20;    // 0..126
    double velocityChance = 0.0;

    // Distribution scatter, 0..1: moves each note's start at random. At 1 a
    // note can move halfway to either neighbour, so notes never cross.
    double distributionScatter = 0.0;

    // Shuffle (synced clips): 0..1, 1 = the off-beat moves to the triplet
    // position. shuffleDivision: 0 = 1/2, 1 = 1/4, 2 = 1/8, 3 = 1/16, 4 = 1/32.
    double shuffle = 0.0;
    int shuffleDivision = 3;

    // Chords: with Chord on and Arp off every note becomes a chord of the
    // chord type (and the Chords lane). Arp plays the same chord tones.
    bool chordsEnabled = false;
    // Scatter happens after the chord is built, per chord tone. Lock chords
    // scatters the whole chord instead (by scale steps when the scale is on).
    bool lockChords = false;

    // Arp
    bool arpEnabled = false;
    int chordIndex = 6;         // 1-3-5
    int octaveSteps = 1;        // 1..4
    ArpType arpType = ArpType::Up;

    // Experimental: chord / arp type over time. While a lane is on it decides
    // per step: an empty step plays no chord (single notes) / no arp.
    StepLane chordLane, arpLane;
    bool chordLaneOn = false, arpLaneOn = false;

    // Tab enable lights: a curve tab that is off uses its default curve and
    // drops the controls on its tab (Distribution: scatter + shuffle, Note
    // Length: legato extend, Scatter: all pitch scatter, Velocity: scatter).
    std::array<bool, NumCurves> curveOn { true, true, true, true, true, true, true, true };

    std::uint32_t seed = 1;

    std::array<Curve, NumCurves> curves = defaultCurves();

    static std::array<Curve, NumCurves> defaultCurves();
};

// Curve y (0..1) <-> the value it stands for.
double curveValue (CurveId id, double y);
double curveY (CurveId id, double value);
std::string curveValueText (CurveId id, double y);

//==============================================================================
struct HostInfo
{
    double bpm = 120.0;
    double beatsPerBar = 4.0;
};

struct ClipSpec
{
    bool beats = true;      // true: units are quarter-note beats, false: seconds
    double length = 4.0;    // clip length in units
    double span = 4.0;      // the notes fill [0, span); span <= length
    int count = 16;         // number of generated (base) notes
    double minNoteLength = 1.0 / 1024.0;   // a 1/4096 note, in units
    std::string division;   // e.g. "1/16T" when synced, empty when free
};

// A musical note count for a synced length.
struct CountOption
{
    int count;
    double noteBeats;       // spacing of the notes
    std::string division;   // "1/16", "1/8T", "1/4D" ...
};

// Every count the synced note-count control can take, sorted ascending.
std::vector<CountOption> syncCountOptions (double lengthBeats, bool triplets, bool dotted, int maxCount);

ClipSpec resolveClip (const SplishParams&, const HostInfo&);
ClipSpec clipForLength (const SplishParams&, double lengthBeats, const HostInfo&);

//==============================================================================
struct NoteEvent
{
    double start;       // units of the ClipSpec
    double length;
    std::uint8_t pitch;
    std::uint8_t velocity;
};

struct Pattern
{
    ClipSpec clip;
    std::vector<NoteEvent> notes;   // sorted by start, then pitch

    // Mod wheel (CC1) across the clip, kModWheelSteps evenly spaced values.
    // Empty while the ModWheel curve is at its default (nothing is sent).
    std::vector<std::uint8_t> modWheel;
    static constexpr int kModWheelSteps = 2048;
    int modWheelAt (double clipFraction) const;   // -1 when empty

    // Pitch bend across the clip (14-bit, 8192 = centre), same spacing as the
    // mod wheel. Empty while the PitchBend curve is at its default.
    std::vector<std::uint16_t> pitchBend;
    int pitchBendAt (double clipFraction) const;  // -1 when empty
};

Pattern generate (const SplishParams&, const ClipSpec&);

// The tone index (0..numTones-1) each of the first `count` notes plays for an
// arp type. Empty for Chord (all tones at once). Used by the generator and
// by the editor's pattern preview.
std::vector<int> arpIndices (ArpType, int numTones, int count, std::uint32_t seed);

} // namespace Splish
