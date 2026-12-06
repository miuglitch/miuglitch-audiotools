#include "CurveEditor.h"
#include "Theme.h"
#include "Cursors.h"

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
    setWantsKeyboardFocus (true);
}

CurveEditor::~CurveEditor() = default;

void CurveEditor::setCurves (const std::array<Curve, Splish::NumCurves>& c)
{
    if (drag != Drag::None)
        return;   // don't fight the user mid-gesture
    curves = c;
    if (selection.size() != activeCurve().nodes.size())
        clearSelection();
    repaint();
}

void CurveEditor::setActive (Splish::CurveId id)
{
    if (id != active)
    {
        active = id;
        clearSelection();
        repaint();
    }
}

void CurveEditor::setOverlayOpacity (float o)
{
    overlayOpacity = o;
    repaint();
}

void CurveEditor::setGrid (int dx, int dy, bool snapOn)
{
    gridX = juce::jlimit (1, 64, dx);
    gridY = juce::jlimit (1, 64, dy);
    snap = snapOn;
    repaint();
}

void CurveEditor::setActiveSmooth (double v)
{
    auto& c = curves[(size_t) active];
    v = juce::jlimit (0.0, 1.0, v);
    if (c.smooth == v)
        return;
    c.smooth = v;
    commit();
}

juce::String CurveEditor::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();
    if (hitNode (p) >= 0)
        return "Drag to move (Alt: toggle snap). Double-click or Delete removes it. Ctrl-click adds to the selection";
    if (hitHandle (p) >= 0)
        return "Drag up or down to bend the segment";
    if (hitSegment (p) >= 0)
        return "Drag to move this segment (both its nodes). Alt: toggle snap";
    return "Double-click to add a node. Drag to select. Shift-drag draws steps, Alt-drag draws lines. Wheel zooms";
}

void CurveEditor::select (int i)
{
    selection.assign (activeCurve().nodes.size(), false);
    if (i >= 0 && i < (int) selection.size())
        selection[(size_t) i] = true;
    selected = i;
    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

void CurveEditor::clearSelection() { select (-1); }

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

double CurveEditor::snapX (double x) const
{
    return std::round (x * gridX) / gridX;
}

double CurveEditor::snapY (double y, bool toGrid) const
{
    if (toGrid && active != Splish::Pitch)
        y = std::round (y * gridY) / gridY;
    if (active == Splish::Pitch)
        return Splish::curveY (Splish::Pitch, std::round (Splish::curveValue (Splish::Pitch, y)));
    if (active == Splish::Velocity)
        return Splish::curveY (Splish::Velocity, std::round (Splish::curveValue (Splish::Velocity, y)));
    return y;
}

double CurveEditor::gridStepX() const
{
    return 1.0 / gridX;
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
    float bestD = kNodeRadius + 7.0f;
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
        if (p.getDistanceFrom (handlePos (i)) <= 9.5f)
            return i;
    }
    return -1;
}

int CurveEditor::hitSegment (juce::Point<float> p) const
{
    const auto a = plotArea();
    if (! a.expanded (2.0f).contains (p))
        return -1;
    const auto& n = activeCurve().nodes;
    if (n.size() < 2)
        return -1;
    const double x = screenToX (p.x);
    const float cy = yToScreen (activeCurve().smoothed().eval (x));
    if (std::abs (p.y - cy) > 6.0f)
        return -1;
    for (int i = 0; i + 1 < (int) n.size(); ++i)
        if (x >= n[(size_t) i].x && x <= n[(size_t) i + 1].x)
            return i;
    return -1;
}

void CurveEditor::setHoverSegment (int s)
{
    if (s == hoverSegment)
        return;
    hoverSegment = s;
    repaint();
}

//==============================================================================
void CurveEditor::paintCurve (juce::Graphics& g, const Curve& raw, juce::Colour col, float alpha, bool fill)
{
    const auto a = plotArea();
    const Curve c = raw.smoothed();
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

    // grid: gridX x gridY cells over the clip (pitch keeps octave lines)
    g.setColour (gridMinor);
    if (active == Splish::Pitch)
    {
        for (int p = 0; p <= 120; p += 12)
            g.drawHorizontalLine ((int) yToScreen (Splish::curveY (Splish::Pitch, p)), a.getX(), a.getRight());
    }
    else
        for (int i = 1; i < gridY; ++i)
            g.drawHorizontalLine ((int) yToScreen ((double) i / gridY), a.getX(), a.getRight());
    for (int i = 1; i < gridX; ++i)
    {
        const float x = xToScreen ((double) i / gridX);
        if (x >= a.getX() && x <= a.getRight())
            g.drawVerticalLine ((int) std::round (x), a.getY(), a.getBottom());
    }
    if (active == Splish::Distribution)
    {
        g.setColour (gridMajor);
        g.drawHorizontalLine ((int) yToScreen (0.5), a.getX(), a.getRight());   // even
    }
    {
        // clip start / end
        g.setColour (gridMajor);
        for (double x : { 0.0, 1.0 })
        {
            const float sx = xToScreen (x);
            if (sx >= a.getX() && sx <= a.getRight())
                g.drawVerticalLine ((int) std::round (sx), a.getY(), a.getBottom());
        }
    }

    if (active == Splish::Velocity)
        paintVelocities (g);

    // other curves behind
    if (overlayOpacity > 0.001f)
        for (int i = 0; i < Splish::NumCurves; ++i)
            if (i != active)
                paintCurve (g, curves[(size_t) i], curveColour (i), overlayOpacity, false);

    const auto col = curveColour (active);
    const auto& c = activeCurve();
    paintCurve (g, c, col, 1.0f, true);

    // the segment under the mouse (or being moved)
    if (hoverSegment >= 0 && hoverSegment + 1 < (int) c.nodes.size())
    {
        const Curve sm = c.smoothed();
        const float sx0 = juce::jmax (a.getX(), xToScreen (c.nodes[(size_t) hoverSegment].x));
        const float sx1 = juce::jmin (a.getRight(), xToScreen (c.nodes[(size_t) hoverSegment + 1].x));
        if (sx1 > sx0)
        {
            juce::Path seg;
            for (float x = sx0;; x = juce::jmin (sx1, x + 1.0f))
            {
                const float y = yToScreen (sm.eval (screenToX (x)));
                if (seg.isEmpty()) seg.startNewSubPath (x, y); else seg.lineTo (x, y);
                if (x >= sx1) break;
            }
            g.setColour (col.withAlpha (0.35f));
            g.strokePath (seg, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (white.withAlpha (0.9f));
            g.strokePath (seg, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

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
        const bool sel = i < (int) selection.size() && selection[(size_t) i];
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

    if (drag == Drag::Marquee)
    {
        g.setColour (col.withAlpha (0.12f));
        g.fillRect (marquee);
        g.setColour (col.withAlpha (0.8f));
        g.drawRect (marquee, 1.0f);
    }

    if (playhead >= 0.0)
    {
        const float x = xToScreen (playhead);
        if (x >= a.getX() && x <= a.getRight())
        {
            g.setColour (white.withAlpha (0.8f));
            g.drawVerticalLine ((int) std::round (x), a.getY(), a.getBottom());
        }
    }

    drawRecess (g, getLocalBounds().toFloat());
    g.setColour (line);
    g.drawRect (getLocalBounds());
}

void CurveEditor::paintVelocities (juce::Graphics& g)
{
    if (pattern == nullptr || pattern->notes.empty())
        return;
    const auto a = plotArea();
    const float maxH = a.getHeight();   // same scale as the velocity curve
    const int cols = juce::jmax (1, (int) a.getWidth());
    std::vector<std::uint8_t> colMax ((size_t) cols, 0);
    const double toX = 1.0 / pattern->clip.length;
    for (const auto& n : pattern->notes)
    {
        const float x = xToScreen (n.start * toX) - a.getX();
        if (x < 0.0f || x >= (float) cols) continue;
        auto& m = colMax[(size_t) x];
        m = std::max (m, n.velocity);
    }
    const bool sparse = pattern->notes.size() < (size_t) cols / 3;
    for (int x = 0; x < cols; ++x)
    {
        const auto v = colMax[(size_t) x];
        if (v == 0) continue;
        const float h = maxH * v / 127.0f;
        const float bx = a.getX() + (float) x;
        g.setColour (white.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float> (bx, a.getBottom() - h, sparse ? 2.0f : 1.0f, h));
        if (sparse)
        {
            g.setColour (white.withAlpha (0.55f));
            g.fillEllipse (bx - 1.5f, a.getBottom() - h - 2.5f, 5.0f, 5.0f);
        }
    }
}

//==============================================================================
void CurveEditor::mouseMove (const juce::MouseEvent& e)
{
    int seg = -1;
    if (hitNode (e.position) >= 0)
        setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);   // system cursor: follows the OS size
    else if (hitHandle (e.position) >= 0)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else if ((seg = hitSegment (e.position)) >= 0 && ! e.mods.isShiftDown() && ! e.mods.isAltDown())
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
    {
        seg = -1;
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    }
    setHoverSegment (seg);
}

void CurveEditor::mouseExit (const juce::MouseEvent&)
{
    if (drag == Drag::None)
        setHoverSegment (-1);
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    dragStart = e.position;
    const int node = hitNode (e.position);
    const bool additive = e.mods.isCommandDown() || e.mods.isCtrlDown();

    if (e.mods.isMiddleButtonDown())
    {
        drag = Drag::Pan;
        return;
    }

    if (e.mods.isPopupMenu())
    {
        if (node >= 0)
        {
            if (node >= (int) selection.size() || ! selection[(size_t) node])
                select (node);
            deleteSelection();
        }
        return;
    }

    if (node >= 0)
    {
        if (additive)
        {
            selection[(size_t) node] = ! selection[(size_t) node];
            selected = selection[(size_t) node] ? node : -1;
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            return;
        }
        if (! selection[(size_t) node])
            select (node);
        else
        {
            selected = node;
            if (onSelectionChanged) onSelectionChanged();
        }
        drag = Drag::Move;
        dragIndex = node;
        moveOrigin = activeCurve().nodes;
        moveOriginSel = selection;
        beginGesture();
        return;
    }
    if (const int h = hitHandle (e.position); h >= 0)
    {
        drag = Drag::Bend;
        dragIndex = h;
        bendStart = activeCurve().nodes[(size_t) h].bend;
        beginGesture();
        return;
    }

    if (const int sg = hitSegment (e.position); sg >= 0 && ! e.mods.isShiftDown() && ! e.mods.isAltDown() && ! additive)
    {
        // grab the segment: both its nodes move together, keeping its shape
        selection.assign (activeCurve().nodes.size(), false);
        selection[(size_t) sg] = selection[(size_t) sg + 1] = true;
        selected = sg;
        if (onSelectionChanged) onSelectionChanged();
        drag = Drag::Move;
        segmentDrag = true;
        dragIndex = sg;
        hoverSegment = sg;
        moveOrigin = activeCurve().nodes;
        moveOriginSel = selection;
        setMouseCursor (SplishCursors::grabbing());
        beginGesture();
        repaint();
        return;
    }

    if (e.mods.isShiftDown() || e.mods.isAltDown())
    {
        drag = Drag::Draw;
        drawSteps = e.mods.isShiftDown();
        lastDrawX = -1.0;
        beginGesture();
        drawAt (screenToX (e.position.x), snapY (screenToY (e.position.y), snap), drawSteps);
        return;
    }

    drag = Drag::Marquee;
    marquee = { e.position, e.position };
    if (! additive)
        clearSelection();
    marqueeBase = selection;
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto& c = curves[(size_t) active];
    switch (drag)
    {
        case Drag::Move:
        {
            const auto a = plotArea();
            const double dx = (e.position.x - dragStart.x) / a.getWidth() * (timeline.viewEnd - timeline.viewStart) / timeline.length;
            const double dy = (dragStart.y - e.position.y) / a.getHeight();
            const size_t n = moveOrigin.size();
            const bool snapping = snap != e.mods.isAltDown();

            if (segmentDrag)
            {
                // the segment keeps its shape: one offset for both nodes, by
                // whole grid steps while snapping, and never past its neighbours
                const size_t s0 = (size_t) dragIndex, s1 = s0 + 1;
                const auto& n0 = moveOrigin[s0];
                const auto& n1 = moveOrigin[s1];
                double ddy = dy, ddx = dx;
                if (snapping && active != Splish::Pitch && active != Splish::Velocity)
                    ddy = std::round (ddy * gridY) / gridY;
                ddy = juce::jlimit (-juce::jmin (n0.y, n1.y), 1.0 - juce::jmax (n0.y, n1.y), ddy);
                if (s0 == 0 || s1 + 1 == n)
                    ddx = 0.0;   // the clip's first and last node stay at its ends
                else
                {
                    if (snapping)
                        ddx = std::round (ddx * gridX) / gridX;
                    ddx = juce::jlimit (moveOrigin[s0 - 1].x - n0.x, moveOrigin[s1 + 1].x - n1.x, ddx);
                }
                c.nodes = moveOrigin;
                c.nodes[s0].x = n0.x + ddx;
                c.nodes[s1].x = n1.x + ddx;
                c.nodes[s0].y = juce::jlimit (0.0, 1.0, n0.y + ddy);
                c.nodes[s1].y = juce::jlimit (0.0, 1.0, n1.y + ddy);
                if (active == Splish::Pitch || active == Splish::Velocity)
                {
                    // whole notes / velocities, same step for both
                    const double y0 = snapY (c.nodes[s0].y, false);
                    const double shift = y0 - c.nodes[s0].y;
                    c.nodes[s0].y = y0;
                    c.nodes[s1].y = snapY (juce::jlimit (0.0, 1.0, c.nodes[s1].y + shift), false);
                }
                selection = moveOriginSel;
                selected = (int) s0;
                commit();
                if (onSelectionChanged) onSelectionChanged();
                break;
            }

            std::vector<std::pair<CurveNode, bool>> moved;
            moved.reserve (n);
            for (size_t i = 0; i < n; ++i)
            {
                auto node = moveOrigin[i];
                const bool s = moveOriginSel[i];
                if (s)
                {
                    node.y = snapY (juce::jlimit (0.0, 1.0, node.y + dy), snapping);
                    if (i != 0 && i + 1 != n)
                    {
                        double x = node.x + dx;
                        if (snapping)
                            x = snapX (x);
                        node.x = juce::jlimit (1e-9, 1.0 - 1e-9, x);
                    }
                }
                moved.push_back ({ node, s });
            }
            // keep the endpoints in place, sort the rest by x
            std::stable_sort (moved.begin() + 1, moved.end() - 1,
                              [] (const auto& p, const auto& q) { return p.first.x < q.first.x; });
            c.nodes.clear();
            selection.clear();
            for (auto& m : moved) { c.nodes.push_back (m.first); selection.push_back (m.second); }
            // primary: the moved copy of the node we grabbed
            {
                auto target = moveOrigin[(size_t) dragIndex];
                double bestD = 1e9;
                for (size_t i = 0; i < n; ++i)
                    if (selection[i])
                    {
                        const double d = std::abs (c.nodes[i].x - juce::jlimit (0.0, 1.0, target.x + dx));
                        if (d < bestD) { bestD = d; selected = (int) i; }
                    }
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
            drawAt (screenToX (e.position.x), snapY (screenToY (e.position.y), snap), drawSteps);
            break;
        case Drag::Marquee:
        {
            marquee = juce::Rectangle<float> (dragStart, e.position);
            selection = marqueeBase;
            selection.resize (c.nodes.size(), false);
            selected = -1;
            for (size_t i = 0; i < c.nodes.size(); ++i)
                if (marquee.contains (xToScreen (c.nodes[i].x), yToScreen (c.nodes[i].y)))
                {
                    selection[i] = true;
                    if (selected < 0) selected = (int) i;
                }
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            break;
        }
        case Drag::Pan:
        {
            const auto a = plotArea();
            const float dx = e.position.x - dragStart.x;
            dragStart = e.position;
            timeline.scrollBy (-dx * (timeline.viewEnd - timeline.viewStart) / a.getWidth());
            break;
        }
        case Drag::None:
            break;
    }
}

void CurveEditor::mouseUp (const juce::MouseEvent& e)
{
    const bool wasMarquee = drag == Drag::Marquee;
    if (segmentDrag)
    {
        segmentDrag = false;
        hoverSegment = -1;
        mouseMove (e);   // hover and cursor for wherever the mouse is now
        repaint();
    }
    drag = Drag::None;
    dragIndex = -1;
    gestureArmed = false;
    if (wasMarquee)
        repaint();
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto& n = curves[(size_t) active].nodes;
    const int node = hitNode (e.position);
    beginGesture();
    if (node > 0 && node + 1 < (int) n.size())
    {
        n.erase (n.begin() + node);
        clearSelection();
    }
    else if (node < 0)
    {
        const double x = snap ? juce::jlimit (1e-9, 1.0 - 1e-9, snapX (screenToX (e.position.x))) : screenToX (e.position.x);
        const CurveNode nn { x, snapY (screenToY (e.position.y), snap), 0.0 };
        auto it = std::upper_bound (n.begin(), n.end(), x, [] (double v, const CurveNode& k) { return v < k.x; });
        if (it == n.end()) --it;
        const int idx = (int) std::distance (n.begin(), n.insert (it, nn));
        select (idx);
    }
    else
        return;
    drag = Drag::None;
    commit();
}

bool CurveEditor::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        deleteSelection();
        return true;
    }
    if (cmd && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (k.getModifiers().isShiftDown()) redo(); else undo();
        return true;
    }
    if (cmd && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y'))
    {
        redo();
        return true;
    }
    if (cmd && (k.getKeyCode() == 'A' || k.getKeyCode() == 'a'))
    {
        selectAll();
        return true;
    }
    return false;
}

void CurveEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // same zoom / scroll as the piano roll
    const auto a = plotArea();
    const float dy = w.isReversed ? -w.deltaY : w.deltaY;
    const float dx = w.isReversed ? -w.deltaX : w.deltaX;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown() || (! w.isSmooth && ! e.mods.isShiftDown()))
        timeline.zoomAround (timeline.toU (e.position.x - a.getX(), a.getWidth()), std::exp (-dy * 1.5));
    else
        // trackpad: sideways swipes scroll; a mouse wheel scrolls with either axis
        timeline.scrollBy (-(w.isSmooth ? dx : (dx != 0.0f ? dx : dy)) * (timeline.viewEnd - timeline.viewStart) * 0.5);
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
        const double v = snapY (fromY + (y - fromY) * t, snap);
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
    if (selected >= 0 || std::find (selection.begin(), selection.end(), true) != selection.end())
        clearSelection();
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

void CurveEditor::beginGesture()
{
    gestureSnapshot = curves;
    gestureArmed = true;
}

void CurveEditor::commit()
{
    if (gestureArmed)
    {
        if (undoStack.empty() || undoStack.back() != gestureSnapshot)
        {
            undoStack.push_back (gestureSnapshot);
            if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
            redoStack.clear();
            if (onHistoryChanged) onHistoryChanged();
        }
        gestureArmed = false;
    }
    if (selection.size() != activeCurve().nodes.size())
        selection.resize (activeCurve().nodes.size(), false);
    repaint();
    if (onCurveChanged)
        onCurveChanged (active, curves[(size_t) active]);
}

void CurveEditor::notifyAll (const std::array<Curve, Splish::NumCurves>& before)
{
    clearSelection();
    repaint();
    if (onCurveChanged)
        for (int i = 0; i < Splish::NumCurves; ++i)
            if (curves[(size_t) i] != before[(size_t) i])
                onCurveChanged ((Splish::CurveId) i, curves[(size_t) i]);
    if (onHistoryChanged) onHistoryChanged();
}

void CurveEditor::undo()
{
    if (undoStack.empty()) return;
    const auto before = curves;
    redoStack.push_back (curves);
    curves = undoStack.back();
    undoStack.pop_back();
    notifyAll (before);
}

void CurveEditor::redo()
{
    if (redoStack.empty()) return;
    const auto before = curves;
    undoStack.push_back (curves);
    curves = redoStack.back();
    redoStack.pop_back();
    notifyAll (before);
}

void CurveEditor::resetActive()
{
    beginGesture();
    curves[(size_t) active] = Splish::SplishParams::defaultCurves()[(size_t) active];
    clearSelection();
    commit();
}

void CurveEditor::deleteSelection()
{
    auto& n = curves[(size_t) active].nodes;
    if (selection.size() != n.size()) return;
    std::vector<CurveNode> kept;
    bool any = false;
    for (size_t i = 0; i < n.size(); ++i)
    {
        const bool endpoint = i == 0 || i + 1 == n.size();
        if (selection[i] && ! endpoint) { any = true; continue; }
        kept.push_back (n[i]);
    }
    if (! any) return;
    beginGesture();
    n = std::move (kept);
    clearSelection();
    commit();
}

void CurveEditor::selectAll()
{
    selection.assign (activeCurve().nodes.size(), true);
    selected = 0;
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void CurveEditor::setPlayhead (double clipFraction)
{
    if (std::abs (clipFraction - playhead) > 1e-6)
    {
        playhead = clipFraction;
        repaint();
    }
}
