#include "splish.h"
#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>

namespace Splish
{

const char* curveName (CurveId id)
{
    switch (id)
    {
        case Distribution: return "Distribution";
        case NoteLength:   return "Note Length";
        case Pitch:        return "Pitch";
        case Scatter:      return "Scatter";
        case ArpAmount:    return "Arp Amount";
        case Velocity:     return "Velocity";
        case ModWheel:     return "Mod Wheel";
        case PitchBend:    return "Pitch Bend";
        case NumCurves:    break;
    }
    return "";
}

std::array<Curve, NumCurves> SplishParams::defaultCurves()
{
    std::array<Curve, NumCurves> c;
    c[Distribution] = Curve::flat (1.0);
    c[NoteLength]   = Curve::line (curveY (NoteLength, 100.0), curveY (NoteLength, 98.0));
    c[Pitch]        = Curve::flat (curveY (Pitch, 60.0));
    c[Scatter]      = Curve::flat (1.0);
    c[ArpAmount]    = Curve::flat (1.0);
    c[Velocity]     = Curve::flat (curveY (Velocity, 100.0));
    c[ModWheel]     = Curve::flat (0.0);
    c[PitchBend]    = Curve::flat (0.5);
    return c;
}

double curveValue (CurveId id, double y)
{
    y = std::clamp (y, 0.0, 1.0);
    switch (id)
    {
        case Pitch:
        case Velocity:
        case ModWheel:   return y * 127.0;
        case PitchBend:  return y * 200.0 - 100.0;
        default:         return y * 100.0;
    }
}

double curveY (CurveId id, double v)
{
    switch (id)
    {
        case Pitch:
        case Velocity:
        case ModWheel:   return std::clamp (v / 127.0, 0.0, 1.0);
        case PitchBend:  return std::clamp ((v + 100.0) / 200.0, 0.0, 1.0);
        default:         return std::clamp (v / 100.0, 0.0, 1.0);
    }
}

std::string curveValueText (CurveId id, double y)
{
    const double v = curveValue (id, y);
    char buf[32];
    switch (id)
    {
        case Pitch:    return noteName ((int) std::lround (v));
        case Velocity:
        case ModWheel: std::snprintf (buf, sizeof buf, "%d", (int) std::lround (v)); break;
        case PitchBend: std::snprintf (buf, sizeof buf, "%+.1f%%", v); break;
        default:       std::snprintf (buf, sizeof buf, "%.1f%%", v); break;
    }
    return buf;
}

//==============================================================================
std::vector<CountOption> syncCountOptions (double lengthBeats, bool triplets, bool dotted, int maxCount)
{
    std::vector<CountOption> opts;
    maxCount = std::clamp (maxCount, 1, kMaxNotes);

    struct Family { double factor; const char* suffix; bool on; };
    const Family families[] = { { 1.0, "", true }, { 2.0 / 3.0, "T", triplets }, { 1.5, "D", dotted } };

    for (const auto& f : families)
    {
        if (! f.on)
            continue;
        // note values from 128 whole notes down to a 1/4096 note
        for (int k = -7; k <= 12; ++k)
        {
            const double noteBeats = 4.0 * std::ldexp (1.0, -k) * f.factor;
            if (noteBeats > lengthBeats * (1.0 + 1e-9))
                continue;
            const double exact = lengthBeats / noteBeats;
            const int count = (int) std::floor (exact + 1e-9);
            if (count < 1 || count > maxCount)
                continue;

            std::string name;
            if (k <= 0) name = std::to_string (1 << -k) + "/1";
            else        name = "1/" + std::to_string (1 << k);
            name += f.suffix;

            // keep the first (straight before triplet before dotted) per count
            if (std::none_of (opts.begin(), opts.end(), [&] (const CountOption& o) { return o.count == count; }))
                opts.push_back ({ count, noteBeats, name });
        }
    }
    std::sort (opts.begin(), opts.end(), [] (const CountOption& a, const CountOption& b) { return a.count < b.count; });
    return opts;
}

static ClipSpec syncedClip (const SplishParams& p, double lengthBeats)
{
    ClipSpec c;
    c.beats = true;
    c.length = std::max (lengthBeats, 1e-6);
    c.minNoteLength = 1.0 / 1024.0;

    const int cap = std::clamp (p.maxNotes, 1, kMaxNotes);
    auto opts = syncCountOptions (c.length, p.triplets, p.dotted, cap);
    if (opts.empty())
    {
        // shorter than a 1/4096 note: one note over the whole clip
        c.count = 1;
        c.span = c.length;
        return c;
    }

    const CountOption* best = &opts.front();
    for (const auto& o : opts)
        if (std::abs (o.count - p.noteCount) < std::abs (best->count - p.noteCount))
            best = &o;

    c.count = best->count;
    c.span = std::min (c.length, best->count * best->noteBeats);
    c.division = best->division;
    return c;
}

ClipSpec resolveClip (const SplishParams& p, const HostInfo& h)
{
    if (p.lengthMode == LengthMode::Sync)
        return syncedClip (p, syncLengthBeats (p.syncLengthIndex, h.beatsPerBar));

    ClipSpec c;
    c.beats = false;
    c.length = std::max (p.timeLengthMs, 0.01) / 1000.0;
    c.span = c.length;
    c.count = std::clamp (p.noteCount, 1, std::clamp (p.maxNotes, 1, kMaxNotes));
    c.minNoteLength = (1.0 / 1024.0) * 60.0 / std::max (h.bpm, 1.0);
    return c;
}

ClipSpec clipForLength (const SplishParams& p, double lengthBeats, const HostInfo&)
{
    return syncedClip (p, lengthBeats);
}

//==============================================================================
namespace
{
    // Stateless per-note random numbers: the value for note i never depends
    // on how many notes came before it.
    double rand01 (std::uint32_t seed, std::uint64_t index, std::uint64_t stream)
    {
        std::uint64_t z = ((std::uint64_t) seed << 32) ^ (index * 0x9E3779B97F4A7C15ull) ^ (stream * 0xD1B54A32D192ED03ull);
        z += 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        z ^= z >> 31;
        return (double) (z >> 11) * (1.0 / 9007199254740992.0);
    }

    enum Stream : std::uint64_t { ScatterChance = 1, ScatterValue, ArpChance, ArpRandom, VelocityChance, VelocityValue, ArpShuffle, DistScatter, ToneScatterChance, ToneScatterValue };

    // Random offset of 1..range in the given direction (never 0).
    int scatterOffset (ScatterDir dir, int range, double r)
    {
        switch (dir)
        {
            case ScatterDir::Up:   return 1 + std::min ((int) (r * range), range - 1);
            case ScatterDir::Down: return -(1 + std::min ((int) (r * range), range - 1));
            case ScatterDir::Bipolar:
            {
                const int k = std::min ((int) (r * 2 * range), 2 * range - 1);   // 0 .. 2*range-1
                return k < range ? k - range : k - range + 1;                       // -range..-1, 1..range
            }
        }
        return 0;
    }

    // Note onsets (0..1 of the span) from the distribution curve, read as a
    // relative density (0% is floored at 0.5%). Only the shape matters: any
    // flat curve is even. Notes sit where the running density integral
    // crosses i/N, so there is always a note at 0.
    std::vector<double> onsets (const Curve& dist, int n, double spanFraction)
    {
        constexpr int cells = 16384;
        std::vector<double> cum (cells + 1, 0.0);
        for (int c = 0; c < cells; ++c)
        {
            const double x = (c + 0.5) / cells * spanFraction;
            const double w = std::max (2.0 * dist.eval (x), 0.01);
            cum[(size_t) c + 1] = cum[(size_t) c] + w;
        }
        const double total = cum[cells];

        std::vector<double> out ((size_t) n);
        int c = 0;
        for (int i = 0; i < n; ++i)
        {
            const double target = total * i / n;
            while (c < cells - 1 && cum[(size_t) c + 1] < target)
                ++c;
            const double w = cum[(size_t) c + 1] - cum[(size_t) c];
            const double f = w > 0.0 ? (target - cum[(size_t) c]) / w : 0.0;
            out[(size_t) i] = std::clamp ((c + f) / cells, 0.0, 1.0);
        }
        out[0] = 0.0;
        return out;
    }

    int clampPitch (int p, bool useScale, int root, std::uint16_t mask)
    {
        if (! useScale)
            return std::clamp (p, 0, 127);
        while (p > 127) p = scaleStep (p, -1, root, mask);
        while (p < 0)   p = scaleStep (p, 1, root, mask);
        return p;
    }
}

std::vector<int> arpIndices (ArpType type, int m, int count, std::uint32_t seed)
{
    std::vector<int> out;
    if (m <= 0 || count <= 0 || type == ArpType::Chord)
        return out;
    out.reserve ((size_t) count);
    auto r = [&] (int i, std::uint64_t stream) { return rand01 (seed, (std::uint64_t) i, stream); };
    auto pick = [&] (double v) { return std::min ((int) (v * m), m - 1); };

    switch (type)
    {
        case ArpType::Random:
            for (int i = 0; i < count; ++i) out.push_back (pick (r (i, ArpRandom)));
            return out;

        case ArpType::RandomOther:   // a fresh shuffle every cycle: each tone once per cycle
        case ArpType::RandomOnce:    // one shuffle, repeated
        {
            std::vector<int> perm ((size_t) m);
            for (int i = 0; i < count; ++i)
            {
                const int cycle = i / m;
                if (i % m == 0 && (i == 0 || type == ArpType::RandomOther))
                {
                    for (int k = 0; k < m; ++k) perm[(size_t) k] = k;
                    for (int k = m - 1; k > 0; --k)
                        std::swap (perm[(size_t) k], perm[(size_t) std::min ((int) (r (cycle * 64 + k, ArpShuffle) * (k + 1)), k)]);
                }
                out.push_back (perm[(size_t) (i % m)]);
            }
            return out;
        }

        case ArpType::Brownian:      // ±1 step, reflecting at the ends
        {
            int pos = 0;
            for (int i = 0; i < count; ++i)
            {
                out.push_back (pos);
                if (m > 1)
                {
                    pos += r (i, ArpRandom) < 0.5 ? -1 : 1;
                    if (pos < 0) pos = 1;
                    if (pos >= m) pos = m - 2;
                }
            }
            return out;
        }

        case ArpType::Golden:        // frac(i * phi): evenly spread, never repeating
            for (int i = 0; i < count; ++i)
            {
                const double v = i * 0.6180339887498949;
                out.push_back (pick (v - std::floor (v)));
            }
            return out;

        case ArpType::Fibonacci:
        {
            int a = 0, b = 1;
            for (int i = 0; i < count; ++i)
            {
                out.push_back (a % m);
                const int c = (a + b) % (m * 1000);
                a = b; b = c;
            }
            return out;
        }

        case ArpType::ThueMorse:     // step up, or down when the Thue-Morse bit is set
        {
            int pos = 0;
            for (int i = 0; i < count; ++i)
            {
                out.push_back (pos);
                int bits = 0;
                for (unsigned v = (unsigned) i; v; v &= v - 1) ++bits;
                pos = ((pos + ((bits & 1) ? -1 : 1)) % m + m) % m;
            }
            return out;
        }

        case ArpType::GrayCode:
            for (int i = 0; i < count; ++i)
                out.push_back ((int) (((unsigned) i ^ ((unsigned) i >> 1)) % (unsigned) m));
            return out;

        case ArpType::Collatz:       // hailstone numbers from 27, restarting at the next start
        {
            std::uint64_t start = 27, x = start;
            for (int i = 0; i < count; ++i)
            {
                out.push_back ((int) (x % (std::uint64_t) m));
                if (x == 1) x = ++start;
                else x = (x % 2 == 0) ? x / 2 : 3 * x + 1;
            }
            return out;
        }

        case ArpType::Logistic:      // x <- 3.9 x (1 - x), chaotic but repeatable per seed
        {
            double x = 0.1 + 0.8 * r (0, ArpShuffle);
            for (int i = 0; i < count; ++i)
            {
                out.push_back (pick (x));
                x = 3.9 * x * (1.0 - x);
            }
            return out;
        }

        case ArpType::PrimeSkip:     // jump forward by 2, 3, 5, 7, 11 ... tones
        {
            int pos = 0, cand = 2;
            for (int i = 0; i < count; ++i)
            {
                out.push_back (pos);
                auto isPrime = [] (int v) { for (int d = 2; d * d <= v; ++d) if (v % d == 0) return false; return v >= 2; };
                while (! isPrime (cand)) ++cand;
                pos = (pos + cand) % m;
                ++cand;
                if (cand > 100000) cand = 2;
            }
            return out;
        }

        default:
        {
            const auto seq = arpSequence (type, m);
            if (seq.empty())
                return out;
            for (int i = 0; i < count; ++i)
                out.push_back (seq[(size_t) i % seq.size()]);
            return out;
        }
    }
}

int StepLane::at (double x) const
{
    int id = -1;
    for (const auto& s : steps)
    {
        if (s.x > x) break;
        id = s.id;
    }
    return id;
}

void StepLane::paint (double from, double to, int id)
{
    from = std::clamp (from, 0.0, 1.0);
    to = std::clamp (to, 0.0, 1.0);
    if (to <= from) return;
    const int after = at (to);
    std::vector<Step> out;
    for (const auto& s : steps)
        if (s.x < from) out.push_back (s);
    out.push_back ({ from, id });
    if (to < 1.0) out.push_back ({ to, after });
    for (const auto& s : steps)
        if (s.x > to) out.push_back (s);
    // merge neighbours with the same id; drop a lane that is all "-1"
    std::vector<Step> merged;
    for (const auto& s : out)
    {
        if (! merged.empty() && merged.back().x == s.x) { merged.back().id = s.id; continue; }
        if ((! merged.empty() && merged.back().id == s.id) || (merged.empty() && s.id == -1 && s.x == 0.0))
            continue;
        merged.push_back (s);
    }
    bool any = false;
    for (const auto& s : merged) any = any || s.id >= 0;
    steps = any ? merged : std::vector<Step> {};
}

bool StepLane::operator== (const StepLane& o) const
{
    if (steps.size() != o.steps.size()) return false;
    for (size_t i = 0; i < steps.size(); ++i)
        if (steps[i].x != o.steps[i].x || steps[i].id != o.steps[i].id) return false;
    return true;
}

int Pattern::pitchBendAt (double x) const
{
    if (pitchBend.empty())
        return -1;
    const int i = std::clamp ((int) (x * (double) pitchBend.size()), 0, (int) pitchBend.size() - 1);
    return pitchBend[(size_t) i];
}

int Pattern::modWheelAt (double x) const
{
    if (modWheel.empty())
        return -1;
    const int i = std::clamp ((int) (x * (double) modWheel.size()), 0, (int) modWheel.size() - 1);
    return modWheel[(size_t) i];
}

Pattern generate (const SplishParams& p, const ClipSpec& clip)
{
    Pattern out;
    out.clip = clip;

    const auto on = [&] (CurveId id) { return p.curveOn[(size_t) id]; };
    if (on (ModWheel) && p.curves[ModWheel] != SplishParams::defaultCurves()[ModWheel])
    {
        const auto mw = p.curves[ModWheel].smoothed();
        out.modWheel.resize ((size_t) Pattern::kModWheelSteps);
        for (int i = 0; i < Pattern::kModWheelSteps; ++i)
        {
            const double x = (i + 0.5) / Pattern::kModWheelSteps;
            out.modWheel[(size_t) i] = (std::uint8_t) std::clamp ((int) std::lround (curveValue (ModWheel, mw.eval (x))), 0, 127);
        }
    }
    if (on (PitchBend) && p.curves[PitchBend] != SplishParams::defaultCurves()[PitchBend])
    {
        const auto pb = p.curves[PitchBend].smoothed();
        out.pitchBend.resize ((size_t) Pattern::kModWheelSteps);
        for (int i = 0; i < Pattern::kModWheelSteps; ++i)
        {
            const double x = (i + 0.5) / Pattern::kModWheelSteps;
            out.pitchBend[(size_t) i] = (std::uint16_t) std::clamp ((int) std::lround (pb.eval (x) * 16383.0), 0, 16383);
        }
    }
    const int n = std::max (clip.count, 1);
    const double length = std::max (clip.length, 1e-9);
    const double span = std::clamp (clip.span, 1e-9, length);
    const double spanFraction = span / length;

    std::array<Curve, NumCurves> curves;
    for (size_t c = 0; c < curves.size(); ++c)
        curves[c] = p.curveOn[c] ? p.curves[c].smoothed() : SplishParams::defaultCurves()[c];
    const bool useScale = p.scaleEnabled;
    const int root = std::clamp (p.rootNote, 0, 127);
    const std::uint16_t mask = useScale ? scaleMask (p.scaleIndex) : (std::uint16_t) 0;

    // Arp tones: scale steps when a scale is on, semitones when not.
    auto makeTones = [&] (int chordIndex)
    {
        std::vector<int> tv;
        const auto& ch = chord (chordIndex);
        const int octave = useScale ? scaleSize (mask) : 12;
        const int octaves = std::clamp (p.octaveSteps, 1, 4);
        for (int o = 0; o < octaves; ++o)
            for (int t = 0; t < ch.numTones; ++t)
                tv.push_back ((useScale ? ch.degrees[(size_t) t] : ch.semis[(size_t) t]) + o * octave);
        return tv;
    };
    std::vector<int> tones;
    std::vector<int> arpIdx;
    // Chord on, Arp off: plain chords (the arp's Chord type, without the arp)
    const bool chordsOnly = p.chordsEnabled && ! p.arpEnabled;
    if (p.arpEnabled || chordsOnly)
        tones = makeTones (p.chordIndex);
    if (p.arpEnabled)
        arpIdx = arpIndices (p.arpType, (int) tones.size(), n, p.seed);
    // chord / arp lanes (while on): per step chord and arp type, empty = none.
    // Tones and arp sequences per (chord, type) are built on demand.
    // a lane that is on decides on its own, whatever the CHORD / ARP buttons say
    const bool chordLane = p.chordLaneOn;
    const bool arpLane = p.arpLaneOn;
    const bool lanes = chordLane || arpLane;
    if (lanes && tones.empty())
        tones = makeTones (p.chordIndex);
    std::map<int, std::vector<int>> laneTones;
    std::map<std::pair<int, int>, std::vector<int>> laneIdx;
    auto toneOffset = [&] (int base, int tone)
    {
        return useScale ? scaleStep (base, tone, root, mask) : base + tone;
    };

    auto t = onsets (curves[Distribution], n, spanFraction);
    if (const double sc = on (Distribution) ? std::clamp (p.distributionScatter, 0.0, 1.0) : 0.0; sc > 0.0)
    {
        // each note moves at most halfway to its neighbour on that side, so
        // the order (and the gaps the note lengths are measured on) holds
        const auto base = t;
        for (int i = 0; i < n; ++i)
        {
            const double u = rand01 (p.seed, (std::uint64_t) i, DistScatter) * 2.0 - 1.0;
            const double room = u < 0.0 ? (i > 0 ? base[(size_t) i] - base[(size_t) i - 1] : 0.0)
                                        : (i + 1 < n ? base[(size_t) i + 1] : 1.0) - base[(size_t) i];
            t[(size_t) i] = base[(size_t) i] + u * sc * room * 0.5;
        }
    }
    if (const double sw = on (Distribution) ? std::clamp (p.shuffle, 0.0, 1.0) : 0.0; sw > 0.0 && clip.beats)
    {
        // swing: within each pair of `division` notes, the off-beat moves from
        // halfway toward 2/3 (triplet). The warp is monotonic, so order holds.
        const double res = 4.0 / (double) (2 << std::clamp (p.shuffleDivision, 0, 4));   // 1/2 .. 1/32 in beats
        const double period = 2.0 * res;
        const double m = 0.5 + sw / 6.0;
        for (auto& v : t)
        {
            const double u = v * span;
            const double base = std::floor (u / period + 1e-12) * period;
            double ph = (u - base) / period;
            ph = ph < 0.5 ? ph / 0.5 * m : m + (ph - 0.5) / 0.5 * (1.0 - m);
            v = (base + ph * period) / span;
        }
    }
    out.notes.reserve ((size_t) n * ((p.arpEnabled && p.arpType == ArpType::Chord) || chordsOnly ? tones.size() : 1));

    // scatter (in semitones, then back into the scale). `index` and the
    // streams pick the random numbers, so every chord tone can roll its own.
    auto scatter = [&] (int pitch, double x, std::uint64_t index, Stream chanceStream, Stream valueStream)
    {
        if (! on (Scatter) || p.scatterChance <= 0.0 || rand01 (p.seed, index, chanceStream) >= p.scatterChance)
            return pitch;
        const int range = (int) std::lround (std::clamp (p.scatterAmount, 0, 48) * curves[Scatter].eval (x));
        if (range <= 0)
            return pitch;
        const int offset = scatterOffset (p.scatterDir, range, rand01 (p.seed, index, valueStream));
        const int before = pitch;
        pitch += offset;
        if (useScale)
        {
            pitch = snapToScale (pitch, root, mask);
            if (pitch == before)   // snapped back home: take the next scale note that way
                pitch = scaleStep (before, offset > 0 ? 1 : -1, root, mask);
        }
        return pitch;
    };

    for (int i = 0; i < n; ++i)
    {
        const double start = t[(size_t) i] * span;
        const double next = (i + 1 < n ? t[(size_t) i + 1] : 1.0) * span;
        const double gap = std::max (next - start, clip.minNoteLength);
        const double x = start / length;   // curve position across the clip

        // length
        const double pct = curveValue (NoteLength, curves[NoteLength].eval (x)) / 100.0;
        double dur = clip.minNoteLength + (gap - clip.minNoteLength) * pct
                   + gap * (on (NoteLength) ? std::clamp (p.legatoExtend, 0.0, 1.0) : 0.0);
        dur = std::max (dur, clip.minNoteLength);

        // pitch
        int pitch = (int) std::lround (curveValue (Pitch, curves[Pitch].eval (x))) + (root - 60);
        if (useScale)
            pitch = snapToScale (pitch, root, mask);

        // which way this note is played: a chord (all tones) or one tone
        ArpType type = p.arpType;
        bool hasChord = p.arpEnabled || chordsOnly;
        bool hasArp = p.arpEnabled;
        int laneChord = p.chordIndex;
        if (chordLane)
        {
            const int c = p.chordLane.at (x);
            hasChord = c >= 0;                  // empty step: single notes
            if (hasChord) laneChord = std::clamp (c, 0, numChords() - 1);
        }
        if (arpLane)
        {
            const int a = p.arpLane.at (x);
            hasArp = a >= 0 && a < (int) ArpType::NumTypes;   // empty step: no arp
            if (hasArp) type = (ArpType) a;
        }
        if (hasArp && ! hasChord && arpLane)
        {
            hasChord = true;                    // an arp step with no chord step plays
            laneChord = p.chordIndex;           // the chord picked in the Arp panel
        }
        if (! hasChord) hasArp = false;         // nothing to arpeggiate
        const bool asChord = hasChord && (! hasArp || type == ArpType::Chord);
        const bool single = ! hasChord;

        // scatter: before the arp offset for single notes (and for locked
        // chords, which then move as one, by scale steps with the scale on);
        // chord tones are scattered one by one below
        if (! asChord || p.lockChords)
            pitch = scatter (pitch, x, (std::uint64_t) i, ScatterChance, ScatterValue);

        int velocity = std::clamp ((int) std::lround (curveValue (Velocity, curves[Velocity].eval (x))), 1, 127);
        if (on (Velocity) && p.velocityChance > 0.0 && rand01 (p.seed, (std::uint64_t) i, VelocityChance) < p.velocityChance)
        {
            const int range = std::clamp (p.velocityAmount, 0, 126);
            if (range > 0)
                velocity += scatterOffset (p.velocityDir, range, rand01 (p.seed, (std::uint64_t) i, VelocityValue));
        }
        const auto vel = (std::uint8_t) std::clamp (velocity, 1, 127);

        // arp: the amount curve blends from the plain note (0%) to the full
        // arp offset (100%), rounded to whole scale steps / semitones
        const double amount = std::clamp (curves[ArpAmount].eval (x), 0.0, 1.0);
        auto blended = [&] (int tone) { return toneOffset (pitch, (int) std::lround (tone * amount)); };
        static const std::vector<int> noTones;
        const std::vector<int>* noteTones = single ? &noTones : &tones;
        int toneIndex = arpIdx.empty() ? 0 : arpIdx[(size_t) i];
        if (lanes && ! single)
        {
            const int chordIndex = laneChord;
            auto& tv = laneTones[chordIndex];
            if (tv.empty()) tv = makeTones (chordIndex);
            noteTones = &tv;
            auto& seq = laneIdx[{ chordIndex, (int) type }];
            if (seq.empty() && ! asChord) seq = arpIndices (type, (int) tv.size(), n, p.seed);
            toneIndex = seq.empty() ? 0 : seq[(size_t) i];
        }
        const auto& useTones = *noteTones;
        if (! useTones.empty() && asChord)
        {
            for (size_t k = 0; k < useTones.size(); ++k)
            {
                int tp = blended (useTones[k]);
                if (! p.lockChords)
                    tp = scatter (tp, x, (std::uint64_t) i * 64 + k, ToneScatterChance, ToneScatterValue);
                out.notes.push_back ({ start, dur, (std::uint8_t) clampPitch (tp, useScale, root, mask), vel });
            }
            continue;
        }
        if (! useTones.empty())
        {
            pitch = blended (useTones[(size_t) std::clamp (toneIndex, 0, (int) useTones.size() - 1)]);
        }

        out.notes.push_back ({ start, dur, (std::uint8_t) clampPitch (pitch, useScale, root, mask), vel });
    }

    // Note range: fold by octaves (keeps the pitch class, so the scale holds)
    for (auto& e : out.notes)
        e.pitch = (std::uint8_t) foldIntoRange (e.pitch, p.noteMin, p.noteMax);

    // Order, then stop notes of the same pitch from overlapping (MIDI can't
    // hold two of the same key): the earlier one ends where the next starts.
    std::stable_sort (out.notes.begin(), out.notes.end(), [] (const NoteEvent& a, const NoteEvent& b)
    {
        return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
    });

    std::array<long long, 128> last;
    last.fill (-1);
    std::vector<NoteEvent> kept;
    kept.reserve (out.notes.size());
    for (const auto& e : out.notes)
    {
        auto& prev = last[e.pitch];
        if (prev >= 0)
        {
            auto& pe = kept[(size_t) prev];
            if (pe.start >= e.start)
                continue;   // duplicate at the same time
            if (pe.start + pe.length > e.start)
                pe.length = e.start - pe.start;
        }
        prev = (long long) kept.size();
        kept.push_back (e);
    }
    out.notes = std::move (kept);
    return out;
}

} // namespace Splish
