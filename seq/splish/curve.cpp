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

Curve Curve::smoothed() const
{
    if (smooth <= 0.0 || nodes.size() < 2)
    {
        Curve c = *this;
        c.smooth = 0.0;
        return c;
    }

    constexpr int n = 512;
    const int radius = std::max (1, (int) std::lround (std::clamp (smooth, 0.0, 1.0) * 0.1 * n));
    std::vector<double> v ((size_t) n + 1);
    for (int i = 0; i <= n; ++i)
        v[(size_t) i] = eval ((double) i / n);

    // two box passes = a triangle kernel; the ends are held
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<double> sum ((size_t) n + 2, 0.0);
        for (int i = 0; i <= n; ++i)
            sum[(size_t) i + 1] = sum[(size_t) i] + v[(size_t) i];
        std::vector<double> o ((size_t) n + 1);
        for (int i = 0; i <= n; ++i)
        {
            const int lo = i - radius, hi = i + radius;
            const int a = std::max (lo, 0), b = std::min (hi, n);
            double acc = sum[(size_t) b + 1] - sum[(size_t) a];
            acc += (double) std::max (0, -lo) * v.front() + (double) std::max (0, hi - n) * v.back();
            o[(size_t) i] = acc / (2 * radius + 1);
        }
        v.swap (o);
    }

    Curve c;
    c.nodes.reserve ((size_t) n + 1);
    for (int i = 0; i <= n; ++i)
        c.nodes.push_back ({ (double) i / n, std::clamp (v[(size_t) i], 0.0, 1.0), 0.0 });
    return c;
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
    smooth = std::clamp (smooth, 0.0, 1.0);
    std::stable_sort (nodes.begin(), nodes.end(),
                      [] (const CurveNode& a, const CurveNode& b) { return a.x < b.x; });
    nodes.front().x = 0.0;
    nodes.back().x = 1.0;
}

bool Curve::operator== (const Curve& o) const
{
    if (nodes.size() != o.nodes.size() || smooth != o.smooth)
        return false;
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].x != o.nodes[i].x || nodes[i].y != o.nodes[i].y || nodes[i].bend != o.nodes[i].bend)
            return false;
    return true;
}

} // namespace Splish
