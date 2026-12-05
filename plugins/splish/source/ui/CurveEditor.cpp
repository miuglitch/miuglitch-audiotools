#include "CurveEditor.h"
#include "Theme.h"

using namespace SplishTheme;
using Splish::Curve;
using Splish::CurveNode;

namespace
{
    constexpr float kTopPad = 20.0f;      // room for value labels
    constexpr float kBottomPad = 8.0f;
    constexpr float kNodeRadius = 5.0f;

    void tidy (Curve& c)
    {
        // drop exact duplicates and the middle of three nodes sharing one x
        std::vector<CurveNode> out;
        for (const auto& n : c.nodes)
        {
            if (! out.empty() && out.back().x == n.x && out.back().y == n.y)
                continue;
            if (out.size() >= 2 && out[out.size() - 1].x == n.x && out[out.size() - 2].x == n.x)
                out.pop_back();
            out.push_back (n);
        }
        c.nodes = std::move (out);
        c.sanitise();
    }

    void setStep (Curve& c, double a, double b, double v)
    {
        const double leftVal = c.eval (a - 1e-9);
        const double rightVal = c.eval (b);
        std::vector<CurveNode> out;
        for (const auto& n : c.nodes)
            if (n.x < a) out.push_back (n);
        if (a > 0.0) out.push_back ({ a, leftVal, 0.0 });
        out.push_back ({ a, v, 0.0 });
        out.push_back ({ b, v, 0.0 });
        if (b < 1.0) out.push_back ({ b, rightVal, 0.0 });
        for (const auto& n : c.nodes)
            if (n.x > b) out.push_back (n);
        c.nodes = std::move (out);
        tidy (c);
    }

    void setPoint (Curve& c, double g, double v, double halfStep)
    {
        if (g <= 0.0) { c.nodes.front().y = v; return; }
        if (g >= 1.0) { c.nodes.back().y = v; return; }
        std::vector<CurveNode> out;
        for (size_t i = 0; i < c.nodes.size(); ++i)
        {
            const auto& n = c.nodes[i];
            const bool endpoint = i == 0 || i + 1 == c.nodes.size();
            if (! endpoint && std::abs (n.x - g) < halfStep)
                continue;
            out.push_back (n);
        }
        auto it = std::upper_bound (out.begin(), out.end(), g, [] (double v2, const CurveNode& n) { return v2 < n.x; });
        out.insert (it, { g, v, 0.0 });
        c.nodes = std::move (out);
        tidy (c);
    }
}

CurveEditor::CurveEditor (Timeline& t) : timeline (t)
{
    curves = Splish::SplishParams::defaultCurves();
    timeline.listeners.push_back ([this] { repaint(); });
}

CurveEditor::~CurveEditor() = default;

void CurveEditor::setCurves (const std::array<Curve, Splish::NumCurves>& c)
{
    if (drag != Drag::None)
        return;   // don't fight the user mid-gesture
    curves = c;
    if (selected >= (int) activeCurve().nodes.size())
        select (-1);
    repaint();
}

void CurveEditor::setActive (Splish::CurveId id)
{
    if (id != active)
    {
        active = id;
        select (-1);
        repaint();
    }
}

void CurveEditor::setOverlayOpacity (float o)
{
    overlayOpacity = o;
    repaint();
}

void CurveEditor::select (int i)
{
    selected = i;
    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

//==============================================================================
juce::Rectangle<float> CurveEditor::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedTop (kTopPad).withTrimmedBottom (kBottomPad);
}

float CurveEditor::xToScreen (double x) const
{
    const auto a = plotArea();
    return a.getX() + (float) timeline.toX (x * timeline.length, a.getWidth());
}

double CurveEditor::screenToX (float sx) const
{
    const auto a = plotArea();
    return juce::jlimit (0.0, 1.0, timeline.toU (sx - a.getX(), a.getWidth()) / timeline.length);
}

float CurveEditor::yToScreen (double y) const
{
    const auto a = plotArea();
    return a.getBottom() - (float) y * a.getHeight();
}

double CurveEditor::screenToY (float sy) const
{
    const auto a = plotArea();
    return juce::jlimit (0.0, 1.0, (double) (a.getBottom() - sy) / a.getHeight());
}

double CurveEditor::snapY (double y) const
{
    if (active == Splish::Pitch)
        return Splish::curveY (Splish::Pitch, std::round (Splish::curveValue (Splish::Pitch, y)));
    if (active == Splish::Velocity)
        return Splish::curveY (Splish::Velocity, std::round (Splish::curveValue (Splish::Velocity, y)));
    return y;
}

double CurveEditor::gridStepX() const
{
    return timeline.grid (plotArea().getWidth(), 12.0f).minor / timeline.length;
}

juce::Point<float> CurveEditor::handlePos (int seg) const
{
    const auto& n = activeCurve().nodes;
    const double mx = (n[(size_t) seg].x + n[(size_t) seg + 1].x) * 0.5;
    const double t = Splish::applyBend (0.5, n[(size_t) seg].bend);
    const double my = n[(size_t) seg].y + (n[(size_t) seg + 1].y - n[(size_t) seg].y) * t;
    return { xToScreen (mx), yToScreen (my) };
}

int CurveEditor::hitNode (juce::Point<float> p) const
{
    const auto& n = activeCurve().nodes;
    int best = -1;
    float bestD = kNodeRadius + 4.0f;
    for (int i = 0; i < (int) n.size(); ++i)
    {
        const float d = p.getDistanceFrom ({ xToScreen (n[(size_t) i].x), yToScreen (n[(size_t) i].y) });
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

int CurveEditor::hitHandle (juce::Point<float> p) const
{
    const auto& n = activeCurve().nodes;
    for (int i = 0; i + 1 < (int) n.size(); ++i)
    {
        if (n[(size_t) i + 1].x - n[(size_t) i].x <= 0.0 || n[(size_t) i].y == n[(size_t) i + 1].y)
            continue;
        if (xToScreen (n[(size_t) i + 1].x) - xToScreen (n[(size_t) i].x) < 18.0f)
            continue;
        if (p.getDistanceFrom (handlePos (i)) <= 7.0f)
            return i;
    }
    return -1;
}

//==============================================================================
void CurveEditor::paintCurve (juce::Graphics& g, const Curve& c, juce::Colour col, float alpha, bool fill)
{
    const auto a = plotArea();
    juce::Path p;
    const int x0 = (int) a.getX(), x1 = (int) a.getRight();
    for (int x = x0; x <= x1; ++x)
    {
        const double cx = screenToX ((float) x);
        const float y = yToScreen (c.eval (cx));
        if (x == x0) p.startNewSubPath ((float) x, y);
        else p.lineTo ((float) x, y);
    }
    if (fill)
    {
        juce::Path f (p);
        f.lineTo ((float) x1, a.getBottom());
        f.lineTo ((float) x0, a.getBottom());
        f.closeSubPath();
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.28f * alpha), 0.0f, a.getY(),
                                                 col.withAlpha (0.03f * alpha), 0.0f, a.getBottom(), false));
        g.fillPath (f);
    }
    g.setColour (col.withAlpha (alpha));
    g.strokePath (p, juce::PathStrokeType (fill ? 2.0f : 1.5f, juce::PathStrokeType::curved));
}

void CurveEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto a = plotArea();

    // horizontal guides
    g.setColour (gridMinor);
    if (active == Splish::Pitch)
    {
        for (int p = 0; p <= 120; p += 12)
            g.drawHorizontalLine ((int) yToScreen (Splish::curveY (Splish::Pitch, p)), a.getX(), a.getRight());
    }
    else
        for (int i = 1; i < 4; ++i)
            g.drawHorizontalLine ((int) yToScreen (i / 4.0), a.getX(), a.getRight());
    if (active == Splish::Distribution)
    {
        g.setColour (gridMajor);
        g.drawHorizontalLine ((int) yToScreen (0.5), a.getX(), a.getRight());   // even
    }
    if (active == Splish::NoteLength)
    {
        g.setColour (gridMajor);
        g.drawHorizontalLine ((int) yToScreen (0.5), a.getX(), a.getRight());   // 100%: back to back
    }

    // vertical grid, same as the piano roll
    const auto grid = timeline.grid (a.getWidth());
    auto drawGrid = [&] (double step, juce::Colour c)
    {
        if (step / (timeline.viewEnd - timeline.viewStart) * a.getWidth() < 3.0)
            return;
        g.setColour (c);
        const double first = std::ceil (timeline.viewStart / step - 1e-9) * step;
        for (double u = first; u <= timeline.viewEnd + 1e-9; u += step)
            g.drawVerticalLine ((int) std::round (a.getX() + timeline.toX (u, a.getWidth())), a.getY(), a.getBottom());
    };
    drawGrid (grid.minor, gridMinor);
    drawGrid (grid.major, gridMajor);

    // other curves behind
    if (overlayOpacity > 0.001f)
        for (int i = 0; i < Splish::NumCurves; ++i)
            if (i != active)
                paintCurve (g, curves[(size_t) i], curveColour (i), overlayOpacity, false);

    const auto col = curveColour (active);
    const auto& c = activeCurve();
    paintCurve (g, c, col, 1.0f, true);

    // bend handles
    for (int i = 0; i + 1 < (int) c.nodes.size(); ++i)
    {
        if (c.nodes[(size_t) i + 1].x - c.nodes[(size_t) i].x <= 0.0 || c.nodes[(size_t) i].y == c.nodes[(size_t) i + 1].y)
            continue;
        if (xToScreen (c.nodes[(size_t) i + 1].x) - xToScreen (c.nodes[(size_t) i].x) < 18.0f)
            continue;
        const auto h = handlePos (i);
        g.setColour (bg);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (h));
        g.setColour (col.withAlpha (0.8f));
        g.drawEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (h), 1.2f);
    }

    // nodes + value labels
    g.setFont (font (11.0f, true));
    float lastLabelRight = -1e9f;
    for (int i = 0; i < (int) c.nodes.size(); ++i)
    {
        const auto& n = c.nodes[(size_t) i];
        const juce::Point<float> p (xToScreen (n.x), yToScreen (n.y));
        if (p.x < a.getX() - 8 || p.x > a.getRight() + 8)
            continue;
        const bool sel = i == selected;
        g.setColour (sel ? white : col);
        g.fillEllipse (juce::Rectangle<float> (kNodeRadius * 2, kNodeRadius * 2).withCentre (p));
        if (sel)
        {
            g.setColour (col);
            g.drawEllipse (juce::Rectangle<float> (kNodeRadius * 2 + 5, kNodeRadius * 2 + 5).withCentre (p), 1.5f);
        }

        const auto txt = juce::String (Splish::curveValueText (active, n.y));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 6.0f;
        auto box = juce::Rectangle<float> (tw, 14.0f).withCentre ({ p.x, p.y - 14.0f });
        box = box.withX (juce::jlimit (0.0f, getWidth() - tw, box.getX())).withY (juce::jmax (1.0f, box.getY()));
        if (box.getX() > lastLabelRight + 2.0f || sel)
        {
            g.setColour (panel.withAlpha (0.85f));
            g.fillRoundedRectangle (box, 2.0f);
            g.setColour (sel ? white : col);
            g.drawText (txt, box, juce::Justification::centred);
            lastLabelRight = box.getRight();
        }
    }

    g.setColour (line);
    g.drawRect (getLocalBounds());
}

//==============================================================================
void CurveEditor::mouseMove (const juce::MouseEvent& e)
{
    if (hitNode (e.position) >= 0)
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else if (hitHandle (e.position) >= 0)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    const int node = hitNode (e.position);
    if (e.mods.isPopupMenu())
    {
        auto& n = curves[(size_t) active].nodes;
        if (node > 0 && node + 1 < (int) n.size())
        {
            n.erase (n.begin() + node);
            select (-1);
            commit();
        }
        return;
    }

    if (node >= 0)
    {
        drag = Drag::Node;
        dragIndex = node;
        select (node);
        return;
    }
    if (const int h = hitHandle (e.position); h >= 0)
    {
        drag = Drag::Bend;
        dragIndex = h;
        bendStart = activeCurve().nodes[(size_t) h].bend;
        return;
    }

    drag = Drag::Draw;
    lastDrawX = -1.0;
    drawAt (screenToX (e.position.x), snapY (screenToY (e.position.y)), e.mods.isShiftDown());
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto& c = curves[(size_t) active];
    switch (drag)
    {
        case Drag::Node:
        {
            auto& n = c.nodes[(size_t) dragIndex];
            n.y = snapY (screenToY (e.position.y));
            const bool endpoint = dragIndex == 0 || dragIndex + 1 == (int) c.nodes.size();
            if (! endpoint)
            {
                double x = screenToX (e.position.x);
                if (e.mods.isShiftDown())
                    x = std::round (x / gridStepX()) * gridStepX();
                n.x = juce::jlimit (c.nodes[(size_t) dragIndex - 1].x, c.nodes[(size_t) dragIndex + 1].x, x);
            }
            commit();
            if (onSelectionChanged) onSelectionChanged();
            break;
        }
        case Drag::Bend:
        {
            const auto& a = c.nodes[(size_t) dragIndex];
            const auto& b = c.nodes[(size_t) dragIndex + 1];
            const double rising = b.y >= a.y ? 1.0 : -1.0;
            c.nodes[(size_t) dragIndex].bend = juce::jlimit (-1.0, 1.0, bendStart + rising * e.getDistanceFromDragStartY() * 0.006);
            commit();
            break;
        }
        case Drag::Draw:
            drawAt (screenToX (e.position.x), snapY (screenToY (e.position.y)), e.mods.isShiftDown());
            break;
        case Drag::None:
            break;
    }
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    drag = Drag::None;
    dragIndex = -1;
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto& n = curves[(size_t) active].nodes;
    const int node = hitNode (e.position);
    if (node > 0 && node + 1 < (int) n.size())
    {
        n.erase (n.begin() + node);
        select (-1);
    }
    else if (node < 0)
    {
        const double x = screenToX (e.position.x);
        const CurveNode nn { x, snapY (screenToY (e.position.y)), 0.0 };
        auto it = std::upper_bound (n.begin(), n.end(), x, [] (double v, const CurveNode& k) { return v < k.x; });
        if (it == n.end()) --it;
        const int idx = (int) std::distance (n.begin(), n.insert (it, nn));
        select (idx);
    }
    drag = Drag::None;
    commit();
}

void CurveEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // same zoom / scroll as the piano roll
    const auto a = plotArea();
    const float dy = w.isReversed ? -w.deltaY : w.deltaY;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        timeline.zoomAround (timeline.toU (e.position.x - a.getX(), a.getWidth()), std::exp (-dy * 1.5));
    else
        timeline.scrollBy (-dy * (timeline.viewEnd - timeline.viewStart) * 0.5);
}

//==============================================================================
void CurveEditor::drawAt (double x, double y, bool steps)
{
    auto& c = curves[(size_t) active];
    const double step = juce::jmax (1e-6, gridStepX());

    // fill every grid cell between the last point and this one
    const double fromX = lastDrawX < 0.0 ? x : lastDrawX;
    const double fromY = lastDrawX < 0.0 ? y : lastDrawY;
    const long k0 = (long) std::floor ((steps ? fromX : fromX + step * 0.5) / step);
    const long k1 = (long) std::floor ((steps ? x : x + step * 0.5) / step);
    const long lo = std::min (k0, k1), hi = std::max (k0, k1);
    if (hi - lo > 4096)
        return;

    for (long k = lo; k <= hi; ++k)
    {
        const double cellX = steps ? (k + 0.5) * step : k * step;
        const double t = (k1 == k0) ? 1.0 : juce::jlimit (0.0, 1.0, (cellX - fromX) / (x - fromX));
        const double v = snapY (fromY + (y - fromY) * t);
        if (steps)
        {
            const double a = juce::jlimit (0.0, 1.0, k * step);
            const double b = juce::jlimit (0.0, 1.0, (k + 1) * step);
            if (b > a)
                setStep (c, a, b, v);
        }
        else
            setPoint (c, juce::jlimit (0.0, 1.0, k * step), v, step * 0.5);
    }
    lastDrawX = x;
    lastDrawY = y;
    select (-1);
    commit();
}

void CurveEditor::setSelectedNodeX (double x)
{
    auto& n = curves[(size_t) active].nodes;
    if (selected <= 0 || selected + 1 >= (int) n.size())
        return;
    n[(size_t) selected].x = juce::jlimit (n[(size_t) selected - 1].x, n[(size_t) selected + 1].x, x);
    commit();
}

void CurveEditor::setSelectedNodeY (double y)
{
    auto& n = curves[(size_t) active].nodes;
    if (selected < 0 || selected >= (int) n.size())
        return;
    n[(size_t) selected].y = juce::jlimit (0.0, 1.0, y);
    commit();
}

void CurveEditor::commit()
{
    repaint();
    if (onCurveChanged)
        onCurveChanged (active, curves[(size_t) active]);
}
