#include "curve.h"
#include <algorithm>
#include <cmath>

namespace Splish
{

Curve Curve::line (double yStart, double yEnd)
{
    Curve c;
    c.nodes = { { 0.0, yStart, 0.0 }, { 1.0, yEnd, 0.0 } };
    return c;
}

double applyBend (double t, double bend)
{
    t = std::clamp (t, 0.0, 1.0);
    bend = std::clamp (bend, -1.0, 1.0);
    if (bend == 0.0)
        return t;
    const double e = 1.0 + 7.0 * std::abs (bend);
    return bend > 0.0 ? std::pow (t, e) : 1.0 - std::pow (1.0 - t, e);
}

double Curve::eval (double x) const
{
    if (nodes.empty())
        return 0.0;
    if (nodes.size() == 1 || x <= nodes.front().x)
        return nodes.front().y;
    if (x >= nodes.back().x)
        return nodes.back().y;

    // first node strictly to the right of x
    auto it = std::upper_bound (nodes.begin(), nodes.end(), x,
                                [] (double v, const CurveNode& n) { return v < n.x; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const double dx = b.x - a.x;
    if (dx <= 0.0)
        return b.y;
    const double t = applyBend ((x - a.x) / dx, a.bend);
    return a.y + (b.y - a.y) * t;
}

void Curve::sanitise()
{
    if (nodes.empty())
        nodes = { { 0.0, 0.5, 0.0 }, { 1.0, 0.5, 0.0 } };
    if (nodes.size() == 1)
        nodes.push_back (nodes.front());

    for (auto& n : nodes)
    {
        n.x = std::clamp (n.x, 0.0, 1.0);
        n.y = std::clamp (n.y, 0.0, 1.0);
        n.bend = std::clamp (n.bend, -1.0, 1.0);
    }
    std::stable_sort (nodes.begin(), nodes.end(),
                      [] (const CurveNode& a, const CurveNode& b) { return a.x < b.x; });
    nodes.front().x = 0.0;
    nodes.back().x = 1.0;
}

bool Curve::operator== (const Curve& o) const
{
    if (nodes.size() != o.nodes.size())
        return false;
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].x != o.nodes[i].x || nodes[i].y != o.nodes[i].y || nodes[i].bend != o.nodes[i].bend)
            return false;
    return true;
}

} // namespace Splish
