#pragma once
#include <vector>

namespace Splish
{

//==============================================================================
// A breakpoint curve over the clip, x and y both normalised to 0..1.
//
// Nodes are sorted by x. The first node sits at x = 0 and the last at x = 1.
// Two nodes may share an x: that is a vertical jump, which is how stepped
// shapes (shift-drawn in the editor) are stored.
//
// bend shapes the segment from a node to the next one, -1..1 (0 = straight).
//==============================================================================
struct CurveNode
{
    double x = 0.0;
    double y = 0.0;
    double bend = 0.0;
};

struct Curve
{
    std::vector<CurveNode> nodes;
    double smooth = 0.0;    // 0..1: rounds corners and steps (a moving average over up to 20% of the clip)

    static Curve line (double yStart, double yEnd);
    static Curve flat (double y) { return line (y, y); }

    double eval (double x) const;

    // The curve as it is actually used: itself when smooth is 0, otherwise a
    // dense polyline of the smoothed shape (smooth 0 in the copy).
    Curve smoothed() const;

    // Keeps the invariants: sorted, endpoints at 0 and 1, values clamped.
    void sanitise();

    bool operator== (const Curve& o) const;
    bool operator!= (const Curve& o) const { return ! (*this == o); }
};

// Applies a segment bend to a 0..1 position within the segment.
double applyBend (double t, double bend);

} // namespace Splish
