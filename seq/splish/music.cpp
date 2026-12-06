#include "music.h"
#include <algorithm>
#include <cmath>

namespace Splish
{

int numScales() { return (int) GlitchCore::kScales.size(); }

const char* scaleName (int index)
{
    return GlitchCore::kScales[(size_t) std::clamp (index, 0, numScales() - 1)].name;
}

std::uint16_t scaleMask (int index)
{
    return GlitchCore::kScales[(size_t) std::clamp (index, 0, numScales() - 1)].mask;
}

static int pitchClass (int pitch, int root)
{
    return ((pitch - root) % 12 + 12) % 12;
}

bool inScale (int pitch, int root, std::uint16_t mask)
{
    return (mask >> pitchClass (pitch, root)) & 1u;
}

int snapToScale (int pitch, int root, std::uint16_t mask)
{
    if (mask == 0)
        return pitch;
    for (int d = 0; d <= 6; ++d)
    {
        if (inScale (pitch - d, root, mask)) return pitch - d;
        if (inScale (pitch + d, root, mask)) return pitch + d;
    }
    return pitch;
}

int scaleStep (int pitch, int steps, int root, std::uint16_t mask)
{
    if (mask == 0)
        return pitch + steps;
    const int dir = steps < 0 ? -1 : 1;
    for (int n = std::abs (steps); n > 0;)
    {
        pitch += dir;
        if (inScale (pitch, root, mask))
            --n;
    }
    return pitch;
}

int scaleSize (std::uint16_t mask)
{
    int n = 0;
    for (int i = 0; i < 12; ++i)
        n += (mask >> i) & 1;
    return n;
}

int scaleDistance (int from, int to, int root, std::uint16_t mask)
{
    if (mask == 0)
        return to - from;
    from = snapToScale (from, root, mask);
    to = snapToScale (to, root, mask);
    int n = 0;
    if (to >= from) { for (int p = from + 1; p <= to; ++p) n += inScale (p, root, mask); }
    else            { for (int p = to; p < from; ++p) n -= inScale (p, root, mask); }
    return n;
}

int foldIntoRange (int pitch, int lo, int hi)
{
    lo = std::clamp (lo, 0, 127);
    hi = std::clamp (hi, lo, 127);
    if (hi - lo < 11)
        return std::clamp (pitch, lo, hi);
    while (pitch < lo) pitch += 12;
    while (pitch > hi) pitch -= 12;
    return pitch;
}

std::string noteName (int pitch)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((pitch % 12) + 12) % 12;
    const int octave = (pitch - pc) / 12 - 2;
    return std::string (names[pc]) + std::to_string (octave);
}

//==============================================================================
static const ChordDef kChords[] =
{
    { "1-2",          2, { 0, 1 },          { 0, 2 }, "Second" },
    { "1-3",          2, { 0, 2 },          { 0, 4 }, "Major Third" },
    { "1-b3",         2, { 0, 2 },          { 0, 3 }, "Minor Third" },
    { "1-4",          2, { 0, 3 },          { 0, 5 }, "Fourth" },
    { "1-5",          2, { 0, 4 },          { 0, 7 }, "Power" },
    { "1-8",          2, { 0, 7 },          { 0, 12 }, "Octave" },
    { "1-3-5",        3, { 0, 2, 4 },       { 0, 4, 7 }, "Major" },
    { "1-b3-5",       3, { 0, 2, 4 },       { 0, 3, 7 }, "Minor" },
    { "1-2-5",        3, { 0, 1, 4 },       { 0, 2, 7 }, "Sus2" },
    { "1-4-5",        3, { 0, 3, 4 },       { 0, 5, 7 }, "Sus4" },
    { "1-b3-b5",      3, { 0, 2, 4 },       { 0, 3, 6 }, "Diminished" },
    { "1-3-#5",       3, { 0, 2, 4 },       { 0, 4, 8 }, "Augmented" },
    { "1-4-b7",       3, { 0, 3, 6 },       { 0, 5, 10 }, "Quartal" },
    { "1-5-9",        3, { 0, 4, 8 },       { 0, 7, 14 }, "Open Fifths" },
    { "1-3-5-6",      4, { 0, 2, 4, 5 },    { 0, 4, 7, 9 }, "Major 6" },
    { "1-b3-5-6",     4, { 0, 2, 4, 5 },    { 0, 3, 7, 9 }, "Minor 6" },
    { "1-3-5-7",      4, { 0, 2, 4, 6 },    { 0, 4, 7, 11 }, "Major 7" },
    { "1-3-5-b7",     4, { 0, 2, 4, 6 },    { 0, 4, 7, 10 }, "Dominant 7" },
    { "1-b3-5-b7",    4, { 0, 2, 4, 6 },    { 0, 3, 7, 10 }, "Minor 7" },
    { "1-b3-b5-b7",   4, { 0, 2, 4, 6 },    { 0, 3, 6, 10 }, "Half-Diminished" },
    { "1-b3-b5-6",    4, { 0, 2, 4, 5 },    { 0, 3, 6, 9 }, "Diminished 7" },
    { "1-3-5-9",      4, { 0, 2, 4, 8 },    { 0, 4, 7, 14 }, "Add 9" },
    { "1-3-5-7-9",    5, { 0, 2, 4, 6, 8 }, { 0, 4, 7, 11, 14 }, "Major 9" },
    { "1-b3-5-b7-9",  5, { 0, 2, 4, 6, 8 }, { 0, 3, 7, 10, 14 }, "Minor 9" },
    { "1-3-5-b7-9",   5, { 0, 2, 4, 6, 8 }, { 0, 4, 7, 10, 14 }, "Dominant 9" },
    { "1-3-5-7-9-11", 6, { 0, 2, 4, 6, 8, 10 }, { 0, 4, 7, 11, 14, 17 }, "Major 11" },
};

int numChords() { return (int) (sizeof (kChords) / sizeof (kChords[0])); }

const ChordDef& chord (int index)
{
    return kChords[std::clamp (index, 0, numChords() - 1)];
}

//==============================================================================
const char* arpTypeName (ArpType t)
{
    switch (t)
    {
        case ArpType::Up:            return "Up";
        case ArpType::Down:          return "Down";
        case ArpType::UpDown:        return "UpDown";
        case ArpType::DownUp:        return "DownUp";
        case ArpType::UpAndDown:     return "Up & Down";
        case ArpType::Converge:      return "Converge";
        case ArpType::Diverge:       return "Diverge";
        case ArpType::ConAndDiverge: return "Con & Diverge";
        case ArpType::PinkyUp:       return "Pinky Up";
        case ArpType::ThumbUp:       return "Thumb Up";
        case ArpType::Random:        return "Random";
        case ArpType::Chord:         return "Chord";
        case ArpType::DownAndUp:     return "Down & Up";
        case ArpType::PinkyUpDown:   return "Pinky UpDown";
        case ArpType::ThumbUpDown:   return "Thumb UpDown";
        case ArpType::RandomOther:   return "Random Other";
        case ArpType::RandomOnce:    return "Random Once";
        case ArpType::Brownian:      return "Brownian Walk";
        case ArpType::Alberti:       return "Alberti";
        case ArpType::BrokenThirds:  return "Broken Thirds";
        case ArpType::Rolling:       return "Rolling";
        case ArpType::Cascade:       return "Cascade";
        case ArpType::PlainHunt:     return "Plain Hunt";
        case ArpType::EuclideanStride: return "Euclid Stride";
        case ArpType::Golden:        return "Golden Ratio";
        case ArpType::Fibonacci:     return "Fibonacci";
        case ArpType::ThueMorse:     return "Thue-Morse";
        case ArpType::GrayCode:      return "Gray Code";
        case ArpType::Collatz:       return "Collatz";
        case ArpType::Logistic:      return "Logistic Chaos";
        case ArpType::PrimeSkip:     return "Prime Skip";
        case ArpType::NumTypes:      break;
    }
    return "";
}

std::vector<int> arpSequence (ArpType t, int m)
{
    std::vector<int> s;
    if (m <= 0)
        return s;
    if (m == 1 && t != ArpType::Random && t != ArpType::Chord)
        return { 0 };

    auto up = [&] { for (int i = 0; i < m; ++i) s.push_back (i); };
    auto down = [&] { for (int i = m - 1; i >= 0; --i) s.push_back (i); };
    auto converge = [&] (std::vector<int>& out)
    {
        for (int lo = 0, hi = m - 1; lo <= hi; ++lo, --hi)
        {
            out.push_back (lo);
            if (hi != lo) out.push_back (hi);
        }
    };

    switch (t)
    {
        case ArpType::Up:        up(); break;
        case ArpType::Down:      down(); break;
        case ArpType::UpDown:    up(); for (int i = m - 2; i >= 1; --i) s.push_back (i); break;
        case ArpType::DownUp:    down(); for (int i = 1; i <= m - 2; ++i) s.push_back (i); break;
        case ArpType::UpAndDown: up(); down(); break;
        case ArpType::Converge:  converge (s); break;
        case ArpType::Diverge:   converge (s); std::reverse (s.begin(), s.end()); break;
        case ArpType::ConAndDiverge:
        {
            converge (s);
            std::vector<int> d (s.rbegin(), s.rend());
            s.insert (s.end(), d.begin() + 1, d.end() - 1);
            break;
        }
        case ArpType::PinkyUp:   for (int i = 0; i < m - 1; ++i) { s.push_back (i); s.push_back (m - 1); } break;
        case ArpType::ThumbUp:   for (int i = 1; i < m; ++i) { s.push_back (0); s.push_back (i); } break;
        case ArpType::DownAndUp: down(); up(); break;
        case ArpType::PinkyUpDown:
            for (int i = 0; i < m - 1; ++i) { s.push_back (i); s.push_back (m - 1); }
            for (int i = m - 3; i >= 1; --i) { s.push_back (i); s.push_back (m - 1); }
            break;
        case ArpType::ThumbUpDown:
            for (int i = 1; i < m; ++i) { s.push_back (0); s.push_back (i); }
            for (int i = m - 2; i >= 2; --i) { s.push_back (0); s.push_back (i); }
            break;
        case ArpType::Alberti:      // low, high, middle, high
            if (m < 3) up(); else { s = { 0, m - 1, m / 2, m - 1 }; }
            break;
        case ArpType::BrokenThirds: // 1-3, 2-4, 3-5 ...
            if (m < 3) up(); else for (int i = 0; i + 2 < m; ++i) { s.push_back (i); s.push_back (i + 2); }
            break;
        case ArpType::Rolling:      // 1-2-3, 2-3-4, 3-4-5 ...
            if (m < 3) up(); else for (int i = 0; i + 2 < m; ++i) { s.push_back (i); s.push_back (i + 1); s.push_back (i + 2); }
            break;
        case ArpType::Cascade:      // 1, 1-2, 1-2-3 ...
            for (int k = 1; k <= m; ++k) for (int i = 0; i < k; ++i) s.push_back (i);
            break;
        case ArpType::PlainHunt:    // change ringing: swap pairs, alternating offsets, until back home
        {
            std::vector<int> row ((size_t) m);
            for (int i = 0; i < m; ++i) row[(size_t) i] = i;
            const int rows = m <= 2 ? 2 : 2 * m;
            for (int r = 0; r < rows; ++r)
            {
                s.insert (s.end(), row.begin(), row.end());
                for (int i = r % 2; i + 1 < m; i += 2)
                    std::swap (row[(size_t) i], row[(size_t) i + 1]);
            }
            break;
        }
        case ArpType::EuclideanStride: // visit every tone with a stride coprime to the count
        {
            int k = std::max (1, (int) std::lround (m * 0.618));
            auto gcd = [] (int a, int b) { while (b) { const int t = a % b; a = b; b = t; } return a; };
            while (gcd (k, m) != 1) ++k;
            for (int i = 0; i < m; ++i) s.push_back ((i * k) % m);
            break;
        }
        default: break;
    }
    return s;
}

//==============================================================================
const std::vector<SyncLength>& syncLengths()
{
    static const std::vector<SyncLength> list = []
    {
        std::vector<SyncLength> l;
        for (int d : { 64, 32, 16, 8, 4, 2 })
            l.push_back ({ "1/" + std::to_string (d), 1.0 / d, 0 });
        for (int b = 1; b <= 256; ++b)
            l.push_back ({ std::to_string (b) + (b == 1 ? " bar" : " bars"), 0.0, b });
        return l;
    }();
    return list;
}

int defaultSyncLengthIndex() { return 6 + 3; }

double syncLengthBeats (int index, double beatsPerBar)
{
    const auto& l = syncLengths()[(size_t) std::clamp (index, 0, (int) syncLengths().size() - 1)];
    return l.bars > 0 ? l.bars * beatsPerBar : l.wholeNotes * 4.0;
}

} // namespace Splish
