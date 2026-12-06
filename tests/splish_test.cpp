// Offline tests for the Splish generator (seq/splish). No JUCE.
// These pin the note output, so the Splish plugin and Splaesh can't drift.
#include "seq/splish/splish.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>

using namespace Splish;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool near (double a, double b, double eps = 1e-9) { return std::abs (a - b) <= eps; }

static Pattern gen (const SplishParams& p) { return generate (p, resolveClip (p, {})); }

// Checksum over values quantised to 1e-6 so it is stable across compilers.
static std::uint64_t checksum (const Pattern& pat)
{
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&] (std::int64_t v) { h ^= (std::uint64_t) v; h *= 1099511628211ull; };
    for (const auto& n : pat.notes)
    {
        mix (std::llround (n.start * 1e6));
        mix (std::llround (n.length * 1e6));
        mix (n.pitch);
        mix (n.velocity);
    }
    return h;
}

static void testDefaults()
{
    SplishParams p;     // 4 bars, 16 notes, C3, no scale
    const auto pat = gen (p);
    CHECK (pat.clip.beats);
    CHECK (near (pat.clip.length, 16.0));
    CHECK (pat.clip.count == 16);
    CHECK (pat.clip.division == "1/4");
    CHECK (pat.notes.size() == 16);
    for (size_t i = 0; i < pat.notes.size(); ++i)
    {
        CHECK (near (pat.notes[i].start, (double) i));
        CHECK (pat.notes[i].pitch == 60);
        CHECK (pat.notes[i].velocity == 100);
        CHECK (pat.notes[i].length <= 1.0 + 1e-9);
    }
    // 100% at the start: back to back. 98% at the end: a small gap.
    CHECK (near (pat.notes.front().length, 1.0, 1e-6));
    CHECK (pat.notes.back().length < 0.99 && pat.notes.back().length > 0.97);
}

static void testSyncCounts()
{
    // 8 bars = 32 beats
    auto straight = syncCountOptions (32.0, false, false, kMaxNotes);
    bool has400 = false, has256 = false, has48 = false;
    for (auto& o : straight) { has400 |= o.count == 400; has256 |= o.count == 256; has48 |= o.count == 48; }
    CHECK (! has400);
    CHECK (has256);
    CHECK (! has48);

    auto trip = syncCountOptions (32.0, true, false, kMaxNotes);
    for (auto& o : trip) has48 |= o.count == 48;
    CHECK (has48);

    // asking for 400 notes over 8 bars snaps to a musical count
    SplishParams p;
    p.syncLengthIndex = 6 + 7;   // 8 bars
    p.noteCount = 400;
    auto c = resolveClip (p, {});
    CHECK (c.count == 512);
    CHECK (c.division == "1/64");

    // max notes filter
    p.maxNotes = 300;
    c = resolveClip (p, {});
    CHECK (c.count == 256);
}

static void testFreeTime()
{
    SplishParams p;
    p.lengthMode = LengthMode::Time;
    p.timeLengthMs = 1000.0;
    p.noteCount = 400;
    p.maxNotes = kMaxNotes;
    auto pat = gen (p);
    CHECK (! pat.clip.beats);
    CHECK (pat.notes.size() == 400);
    CHECK (near (pat.notes[1].start, 1.0 / 400.0));

    p.noteCount = 500000;
    pat = gen (p);
    CHECK (pat.notes.size() == 500000);
}

static void testDistribution()
{
    SplishParams p;
    p.noteCount = 64;
    p.curves[Distribution] = Curve::line (0.0, 1.0);   // speeds up
    auto pat = gen (p);
    CHECK (near (pat.notes.front().start, 0.0));
    const double firstGap = pat.notes[1].start - pat.notes[0].start;
    const double lastGap = pat.notes[63].start - pat.notes[62].start;
    CHECK (firstGap > lastGap * 4.0);
    for (size_t i = 1; i < pat.notes.size(); ++i)
        CHECK (pat.notes[i].start > pat.notes[i - 1].start);

    // 0% everywhere is still even (density is relative)
    p.curves[Distribution] = Curve::flat (0.0);
    pat = gen (p);
    CHECK (near (pat.notes[5].start, 5.0 * 16.0 / 64.0, 1e-6));
}

static void testPitchAndScale()
{
    SplishParams p;
    p.noteCount = 16;
    p.curves[Pitch] = Curve::line (curveY (Pitch, 31), curveY (Pitch, 91));   // G1 -> G6
    auto pat = gen (p);
    CHECK (pat.notes.front().pitch == 31);
    CHECK (pat.notes.back().pitch > 80);
    for (size_t i = 1; i < pat.notes.size(); ++i)
        CHECK (pat.notes[i].pitch >= pat.notes[i - 1].pitch);

    p.scaleEnabled = true;
    p.scaleIndex = 0;   // C major
    pat = gen (p);
    for (auto& n : pat.notes)
        CHECK (inScale (n.pitch, 60, scaleMask (0)));

    CHECK (noteName (60) == "C3");
    CHECK (noteName (0) == "C-2");
    CHECK (snapToScale (61, 60, scaleMask (0)) == 60);   // C#: tie goes down
    CHECK (scaleStep (60, 2, 60, scaleMask (0)) == 64);
}

static void testScatter()
{
    SplishParams p;
    p.noteCount = 256;
    p.scatterChance = 1.0;
    p.scatterAmount = 5;
    p.scatterDir = ScatterDir::Up;
    auto pat = gen (p);
    for (auto& n : pat.notes)
        CHECK (n.pitch >= 61 && n.pitch <= 65);

    p.scatterDir = ScatterDir::Bipolar;
    pat = gen (p);
    bool below = false, above = false;
    for (auto& n : pat.notes)
    {
        CHECK (n.pitch != 60 && n.pitch >= 55 && n.pitch <= 65);
        below |= n.pitch < 60; above |= n.pitch > 60;
    }
    CHECK (below && above);

    p.scatterChance = 0.25;
    pat = gen (p);
    int moved = 0;
    for (auto& n : pat.notes) moved += n.pitch != 60;
    CHECK (moved > 30 && moved < 100);

    // curve at 0% switches it off
    p.curves[Scatter] = Curve::flat (0.0);
    pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.pitch == 60);
}

static void testArp()
{
    SplishParams p;
    p.noteCount = 8;
    p.arpEnabled = true;
    p.chordIndex = 6;           // 1-3-5
    p.arpType = ArpType::Up;
    auto pat = gen (p);
    const int expect[] = { 60, 64, 67, 60, 64, 67, 60, 64 };
    for (int i = 0; i < 8; ++i) CHECK (pat.notes[(size_t) i].pitch == expect[i]);

    // with C minor on, 1-3-5 is diatonic: C Eb G
    p.scaleEnabled = true;
    p.scaleIndex = 1;
    pat = gen (p);
    CHECK (pat.notes[1].pitch == 63);

    // two octaves, UpDown
    p.scaleEnabled = false;
    p.octaveSteps = 2;
    p.arpType = ArpType::UpDown;
    p.noteCount = 16;
    pat = gen (p);
    CHECK (pat.notes[5].pitch == 79);   // C E G C' E' G'
    CHECK (pat.notes[6].pitch == 76);

    // chord: all tones together
    p.octaveSteps = 1;
    p.arpType = ArpType::Chord;
    pat = gen (p);
    CHECK (pat.notes.size() == 48);

    // amount 0 switches it off
    p.curves[ArpAmount] = Curve::flat (0.0);
    pat = gen (p);
    CHECK (pat.notes.size() == 16);
    for (auto& n : pat.notes) CHECK (n.pitch == 60);

    CHECK (arpSequence (ArpType::Converge, 4) == (std::vector<int> { 0, 3, 1, 2 }));
    CHECK (arpSequence (ArpType::Alberti, 3) == (std::vector<int> { 0, 2, 1, 2 }));
    CHECK (arpSequence (ArpType::BrokenThirds, 4) == (std::vector<int> { 0, 2, 1, 3 }));
    CHECK (arpSequence (ArpType::Cascade, 3) == (std::vector<int> { 0, 0, 1, 0, 1, 2 }));
    CHECK (arpSequence (ArpType::EuclideanStride, 5) == (std::vector<int> { 0, 3, 1, 4, 2 }));
    CHECK (arpSequence (ArpType::PlainHunt, 3).size() == 18);

    // every type gives valid indices, and random-ish ones are repeatable
    for (int t = 0; t < (int) ArpType::NumTypes; ++t)
    {
        if ((ArpType) t == ArpType::Chord) continue;
        const auto a = arpIndices ((ArpType) t, 5, 64, 7);
        CHECK (a.size() == 64);
        for (int v : a) CHECK (v >= 0 && v < 5);
        CHECK (a == arpIndices ((ArpType) t, 5, 64, 7));
        CHECK (std::string (arpTypeName ((ArpType) t)).size() > 0);
    }
    // Random Other plays each tone once per cycle
    {
        const auto a = arpIndices (ArpType::RandomOther, 4, 8, 3);
        for (int c = 0; c < 2; ++c)
        {
            int seen = 0;
            for (int i = 0; i < 4; ++i) seen |= 1 << a[(size_t) (c * 4 + i)];
            CHECK (seen == 15);
        }
    }
    CHECK (arpSequence (ArpType::ThumbUp, 3) == (std::vector<int> { 0, 1, 0, 2 }));
}

static void testRootOffset()
{
    SplishParams p;
    p.noteCount = 4;
    p.rootNote = 67;    // G3: the whole pitch curve moves up 7
    auto pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.pitch == 67);
    p.curves[Pitch] = Curve::line (curveY (Pitch, 48), curveY (Pitch, 72));
    p.rootNote = 48;
    pat = gen (p);
    CHECK (pat.notes.front().pitch == 36);
}

static void testArpBlend()
{
    SplishParams p;
    p.noteCount = 4;
    p.arpEnabled = true;
    p.chordIndex = 6;           // 1-3-5: 0, 4, 7 semitones
    p.curves[ArpAmount] = Curve::flat (0.5);
    auto pat = gen (p);
    CHECK (pat.notes[1].pitch == 62);   // half of +4
    CHECK (pat.notes[2].pitch == 64);   // half of +7, rounded
}

static void testVelocity()
{
    SplishParams p;
    p.noteCount = 256;
    p.curves[Velocity] = Curve::flat (curveY (Velocity, 90));
    auto pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.velocity == 90);

    p.velocityChance = 1.0;
    p.velocityAmount = 10;
    p.velocityDir = ScatterDir::Down;
    pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.velocity >= 80 && n.velocity <= 89);

    p.velocityDir = ScatterDir::Up;
    p.curves[Velocity] = Curve::flat (curveY (Velocity, 125));
    pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.velocity >= 126 && n.velocity <= 127);

    // the curve is the velocity: a ramp rises across the clip
    p.velocityChance = 0.0;
    p.curves[Velocity] = Curve::line (curveY (Velocity, 20), curveY (Velocity, 120));
    pat = gen (p);
    CHECK (pat.notes.front().velocity <= 21);
    CHECK (pat.notes.back().velocity >= 118);
    for (size_t i = 1; i < pat.notes.size(); ++i) CHECK (pat.notes[i].velocity >= pat.notes[i - 1].velocity);
}

static void testRangeAndFollow()
{
    SplishParams p;
    p.noteCount = 16;
    p.curves[Pitch] = Curve::line (curveY (Pitch, 0), curveY (Pitch, 127));
    p.noteMin = 48; p.noteMax = 72;
    auto pat = gen (p);
    for (auto& n : pat.notes) CHECK (n.pitch >= 48 && n.pitch <= 72);

    // key follow helpers: A minor, root A2 (57). G2 is one step down.
    const auto am = scaleMask (1);
    CHECK (scaleDistance (57, 55, 57, am) == -1);
    CHECK (scaleDistance (57, 69, 57, am) == 7);
    CHECK (scaleDistance (57, 56, 57, am) == -1);   // G#: snaps to G (tie goes down)
    CHECK (scaleStep (60, -1, 57, am) == 59);       // C3 one step down in A minor: B2
    CHECK (foldIntoRange (20, 24, 108) == 32);
    CHECK (foldIntoRange (130, 24, 108) == 106);
}

static void testOverlapAndLength()
{
    SplishParams p;
    p.noteCount = 16;
    p.curves[NoteLength] = Curve::flat (1.0);   // 100% + 100% legato: overlap
    p.legatoExtend = 1.0;
    auto pat = gen (p);
    // same pitch, so each note is cut where the next one starts
    for (size_t i = 0; i + 1 < pat.notes.size(); ++i)
        CHECK (near (pat.notes[i].start + pat.notes[i].length, pat.notes[i + 1].start));

    p.legatoExtend = 0.0;
    p.curves[NoteLength] = Curve::flat (0.0);   // 1/4096 note
    pat = gen (p);
    CHECK (near (pat.notes[0].length, 1.0 / 1024.0));
}

static void testModWheel()
{
    SplishParams p;
    auto pat = gen (p);
    CHECK (pat.modWheel.empty());               // untouched: nothing is sent
    CHECK (pat.modWheelAt (0.5) == -1);
    CHECK (pat.pitchBend.empty() && pat.pitchBendAt (0.5) == -1);
    {
        SplishParams q;
        q.curves[PitchBend] = Curve::line (0.0, 1.0);
        const auto pb = gen (q);
        CHECK ((int) pb.pitchBend.size() == Pattern::kModWheelSteps);
        CHECK (pb.pitchBendAt (0.0) < 100 && pb.pitchBendAt (0.999) > 16200);
        CHECK (std::abs (pb.pitchBendAt (0.5) - 8192) < 20);
        q.curveOn[PitchBend] = false;
        CHECK (gen (q).pitchBend.empty());
    }
    p.curves[ModWheel] = Curve::line (0.0, 1.0);
    pat = gen (p);
    CHECK ((int) pat.modWheel.size() == Pattern::kModWheelSteps);
    CHECK (pat.modWheelAt (0.0) == 0);
    CHECK (pat.modWheelAt (0.999) == 127);
    CHECK (std::abs (pat.modWheelAt (0.5) - 64) <= 1);
}

static void testDistributionScatter()
{
    SplishParams p;
    p.noteCount = 64;
    const auto plain = gen (p);
    p.distributionScatter = 1.0;
    const auto sc = gen (p);
    CHECK (sc.notes.size() == plain.notes.size());
    bool moved = false;
    for (size_t i = 0; i < sc.notes.size(); ++i)
    {
        moved = moved || ! near (sc.notes[i].start, plain.notes[i].start);
        if (i + 1 < sc.notes.size())   // never cross or overlap the next note
            CHECK (sc.notes[i].start + sc.notes[i].length <= sc.notes[i + 1].start + 1e-9);
    }
    CHECK (moved);
}

static void testChords()
{
    SplishParams p;
    p.noteCount = 8;
    p.chordsEnabled = true;                 // Chord on, Arp off: plain chords
    p.chordIndex = 6;                       // 1-3-5
    auto pat = gen (p);
    CHECK (pat.notes.size() == 8 * 3);
    CHECK (pat.notes[0].pitch == 60 && pat.notes[1].pitch == 64 && pat.notes[2].pitch == 67);

    p.chordLane.paint (0.5, 1.0, 4);        // the Chords lane works without the arp too
    pat = gen (p);
    CHECK (pat.notes.size() == 8 * 3);      // ...but only while its tab is on
    p.chordLaneOn = true;
    pat = gen (p);
    CHECK (pat.notes.size() == 4 * 1 + 4 * 2);   // empty first half: single notes
    p.chordLane = {};
    p.chordLaneOn = false;

    // arp lane: empty steps play the plain chord, set steps arpeggiate
    {
        SplishParams q = p;
        q.arpEnabled = true;
        q.arpType = ArpType::Up;
        q.arpLaneOn = true;
        q.arpLane.paint (0.5, 1.0, (int) ArpType::Up);
        CHECK (gen (q).notes.size() == 4 * 3 + 4);
        // a lane that is on decides even with the buttons off
        q.arpEnabled = false;
        q.chordsEnabled = false;
        CHECK (gen (q).notes.size() == 4 + 4);   // empty: single notes, arp step: one note each
    }

    // scatter after the chord: tones move one by one
    p.scatterChance = 1.0;
    p.scatterAmount = 5;
    p.scatterDir = ScatterDir::Up;
    pat = gen (p);
    bool shapeChanged = false;
    for (size_t i = 0; i + 2 < pat.notes.size(); i += 3)
        if (pat.notes[i + 1].pitch - pat.notes[i].pitch != 4 || pat.notes[i + 2].pitch - pat.notes[i].pitch != 7)
            shapeChanged = true;
    CHECK (shapeChanged);

    // Lock chords: the whole chord moves, so the shape holds (no scale: semitones)
    p.lockChords = true;
    pat = gen (p);
    CHECK (pat.notes.size() == 8 * 3);
    for (size_t i = 0; i + 2 < pat.notes.size(); i += 3)
    {
        CHECK (pat.notes[i].pitch > 60);
        CHECK (pat.notes[i + 1].pitch - pat.notes[i].pitch == 4);
        CHECK (pat.notes[i + 2].pitch - pat.notes[i].pitch == 7);
    }

    // Scatter tab off: no scatter at all
    p.curveOn[Scatter] = false;
    pat = gen (p);
    CHECK (pat.notes[0].pitch == 60 && pat.notes[1].pitch == 64 && pat.notes[2].pitch == 67);
    p.curveOn[Scatter] = true;

    // with the arp on, Chord is just the chord the arp plays
    p.arpEnabled = true;
    p.arpType = ArpType::Up;
    p.scatterChance = 0.0;
    CHECK (gen (p).notes.size() == 8);
}

static void testShuffleAndScatterMoves()
{
    SplishParams p;
    p.noteCount = 16;                       // 16ths over 4 beats... clip is 4 bars: 1/4 notes
    p.syncLengthIndex = 6;                  // 1 bar
    p.shuffle = 1.0;
    p.shuffleDivision = 3;                  // 1/16
    const auto pat = gen (p);
    CHECK (near (pat.notes[0].start, 0.0));
    CHECK (near (pat.notes[1].start, 1.0 / 3.0));   // off-beat 16th at the triplet spot
    CHECK (near (pat.notes[2].start, 0.5));

    // every note moves at Amount 100%, even with a scale and a small range
    SplishParams q;
    q.noteCount = 64;
    q.scaleEnabled = true;
    q.scaleIndex = 0;
    q.scatterChance = 1.0;
    q.scatterAmount = 1;
    const auto plain = [&] { auto r = q; r.scatterChance = 0.0; return gen (r); }();
    const auto moved = gen (q);
    for (size_t i = 0; i < moved.notes.size(); ++i)
        CHECK (moved.notes[i].pitch != plain.notes[i].pitch);
}

static void testLanes()
{
    StepLane l;
    CHECK (l.at (0.5) == -1);
    l.paint (0.25, 0.5, 3);
    CHECK (l.at (0.1) == -1 && l.at (0.3) == 3 && l.at (0.5) == -1);
    l.paint (0.5, 1.0, 7);
    CHECK (l.at (0.75) == 7);
    l.paint (0.0, 1.0, -1);
    CHECK (l.steps.empty());

    SplishParams p;
    p.noteCount = 8;
    p.arpEnabled = true;
    p.chordIndex = 6;                       // 1-3-5
    p.arpType = ArpType::Chord;
    p.chordLane.paint (0.5, 1.0, 4);        // second half: 1-5
    p.chordLaneOn = true;
    const auto pat = gen (p);
    int first = 0, second = 0;
    for (const auto& n : pat.notes) (n.start < 8.0 ? first : second)++;
    CHECK (first == 4 * 1 && second == 4 * 2);

    // an Arp-lane step plays even with ARP off; where the Chords lane is
    // empty it arpeggiates the Arp panel's chord
    SplishParams q;
    q.noteCount = 8;
    q.arpEnabled = false;
    q.chordsEnabled = false;
    q.chordIndex = 6;                       // 1-3-5
    q.arpLaneOn = true;
    q.arpLane.paint (0.0, 1.0, (int) ArpType::Chord);
    q.chordLaneOn = true;
    q.chordLane.paint (0.5, 1.0, 4);        // second half: 1-5
    const auto qa = gen (q);
    int qf = 0, qs = 0;
    for (const auto& n : qa.notes) (n.start < 8.0 ? qf : qs)++;
    CHECK (qf == 4 * 3 && qs == 4 * 2);
    q.arpLaneOn = false;                    // without the arp step: single notes there
    const auto qb = gen (q);
    qf = qs = 0;
    for (const auto& n : qb.notes) (n.start < 8.0 ? qf : qs)++;
    CHECK (qf == 4 && qs == 4 * 2);
}

static void testCurve()
{
    Curve c;
    c.nodes = { { 0.0, 0.0, 0.0 }, { 0.5, 0.0, 0.0 }, { 0.5, 1.0, 0.0 }, { 1.0, 1.0, 0.0 } };   // a step
    CHECK (near (c.eval (0.25), 0.0));
    CHECK (near (c.eval (0.75), 1.0));
    CHECK (near (c.eval (0.5), 1.0));

    Curve b = Curve::line (0.0, 1.0);
    b.nodes[0].bend = 0.5;
    CHECK (b.eval (0.5) < 0.5);
    b.nodes[0].bend = -0.5;
    CHECK (b.eval (0.5) > 0.5);

    // smoothing rounds a step off but keeps the ends
    Curve s = c;
    s.smooth = 0.5;
    const Curve sm = s.smoothed();
    CHECK (sm.smooth == 0.0);
    CHECK (near (sm.eval (0.0), 0.0) && near (sm.eval (1.0), 1.0));
    CHECK (sm.eval (0.5) > 0.3 && sm.eval (0.5) < 0.7);
    CHECK (sm.eval (0.47) > 0.0 && sm.eval (0.53) < 1.0);
    CHECK (c.smoothed() == c);
}

static void testDeterminism()
{
    SplishParams p;
    p.noteCount = 128;
    p.scaleEnabled = true;
    p.scaleIndex = 3;
    p.scatterChance = 0.5;
    p.arpEnabled = true;
    p.arpType = ArpType::Random;
    p.curves[Distribution] = Curve::line (0.2, 0.9);
    p.curves[Pitch] = Curve::line (curveY (Pitch, 48), curveY (Pitch, 84));

    const auto a = gen (p);
    const auto b = gen (p);
    CHECK (checksum (a) == checksum (b));

    // Splaesh path gives the same notes for the same length
    const auto c = generate (p, clipForLength (p, 16.0, {}));
    CHECK (checksum (a) == checksum (c));

    p.seed = 2;
    CHECK (checksum (gen (p)) != checksum (a));

    // Golden value: if this changes, Splish output changed. Update on purpose only.
    const std::uint64_t golden = checksum (a);
    std::printf ("golden checksum: %llu\n", (unsigned long long) golden);
    CHECK (golden == 7767637995985090185ull);
}

int main()
{
    testDefaults();
    testSyncCounts();
    testFreeTime();
    testDistribution();
    testPitchAndScale();
    testScatter();
    testArp();
    testRootOffset();
    testArpBlend();
    testVelocity();
    testRangeAndFollow();
    testOverlapAndLength();
    testCurve();
    testModWheel();
    testDistributionScatter();
    testLanes();
    testShuffleAndScatterMoves();
    testChords();
    testDeterminism();
    std::printf (failures == 0 ? "splish_test: all passed\n" : "splish_test: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
