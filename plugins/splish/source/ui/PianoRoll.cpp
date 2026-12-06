#include <limits>
#include "PianoRoll.h"
#include "Theme.h"

using namespace SplishTheme;

PianoRoll::PianoRoll (Timeline& t) : timeline (t)
{
    timeline.listeners.push_back ([this] { repaint(); });
}

PianoRoll::~PianoRoll() = default;

juce::Rectangle<int> PianoRoll::noteArea() const
{
    return getLocalBounds().withTrimmedLeft (keyboardWidth).withTrimmedTop (rulerHeight);
}

void PianoRoll::setPattern (std::shared_ptr<const Splish::Pattern> p)
{
    pattern = std::move (p);
    manualPitchView = false;   // every change re-fits the view to the notes
    fitPitch();
    repaint();
}

void PianoRoll::setScale (int root, std::uint16_t mask)
{
    if (root != scaleRoot || mask != scaleMask)
    {
        scaleRoot = root;
        scaleMask = mask;
        fitPitch();
        repaint();
    }
}

void PianoRoll::setPlayhead (double f)
{
    if (std::abs (f - playhead) > 1e-6)
    {
        playhead = f;
        repaint (noteArea().withTrimmedTop (-rulerHeight));
    }
}

void PianoRoll::setPitchView (double lo, double hi)
{
    const double span = juce::jlimit (6.0, 127.0, hi - lo);
    lo = juce::jlimit (0.0, 127.0 - span, lo);
    lowPitch = (int) std::round (lo);
    highPitch = juce::jmin (127, (int) std::round (lo + span));
    buildRows();
    repaint();
}

// Moves the pitch view by whole visible rows, keeping the number of rows, so
// panning never changes the row height (out-of-scale rows are hidden).
void PianoRoll::scrollRows (int n)
{
    if (n == 0 || rows.empty())
        return;
    std::vector<int> all;
    for (int p = 0; p < 128; ++p)
        if (scaleMask == 0 || Splish::inScale (p, scaleRoot, scaleMask))
            all.push_back (p);
    const int count = (int) rows.size();
    int lo = 0;
    while (lo < (int) all.size() && all[(size_t) lo] < rows.back()) ++lo;
    lo = juce::jlimit (0, juce::jmax (0, (int) all.size() - count), lo + n);
    manualPitchView = true;
    lowPitch = all[(size_t) lo];
    highPitch = all[(size_t) juce::jmin ((int) all.size() - 1, lo + count - 1)];
    buildRows();
    repaint();
}

void PianoRoll::zoomToFit()
{
    manualPitchView = false;
    fitPitch();
    timeline.fit();
    repaint();
}

void PianoRoll::fitPitch()
{
    if (manualPitchView)
    {
        buildRows();
        return;
    }
    int lo = 127, hi = 0;
    if (pattern != nullptr)
        for (const auto& n : pattern->notes)
        {
            lo = juce::jmin (lo, (int) n.pitch);
            hi = juce::jmax (hi, (int) n.pitch);
        }
    if (lo > hi) { lo = 60; hi = 60; }
    lo -= 2; hi += 2;
    while (hi - lo < 12) { --lo; ++hi; }
    lowPitch = juce::jlimit (0, 127, lo);
    highPitch = juce::jlimit (0, 127, hi);
    buildRows();
}

void PianoRoll::buildRows()
{
    rows.clear();
    rowOf.fill (-1);
    for (int p = highPitch; p >= lowPitch; --p)
        if (scaleMask == 0 || Splish::inScale (p, scaleRoot, scaleMask))
        {
            rowOf[(size_t) p] = (int) rows.size();
            rows.push_back (p);
        }
}

// The scale row just above / below the visible rows (-1 if none). They are
// only painted while a middle-drag holds the view between two rows.
int PianoRoll::pitchForRow (int r) const
{
    if (rows.empty()) return -1;
    if (r >= 0 && r < (int) rows.size()) return rows[(size_t) r];
    if (r == -1)
    {
        for (int p = rows.front() + 1; p < 128; ++p)
            if (scaleMask == 0 || Splish::inScale (p, scaleRoot, scaleMask)) return p;
        return -1;
    }
    if (r == (int) rows.size())
    {
        for (int p = rows.back() - 1; p >= 0; --p)
            if (scaleMask == 0 || Splish::inScale (p, scaleRoot, scaleMask)) return p;
        return -1;
    }
    return -1;
}

// Velocity -> note colour: dark ember at 1, full orange around 100, toward white at 127.
static juce::Colour velocityColour (float vel01)
{
    vel01 = juce::jlimit (0.0f, 1.0f, vel01);
    auto c = orange.withMultipliedBrightness (0.22f + 0.78f * std::min (1.0f, vel01 / 0.8f));
    if (vel01 > 0.8f)
        c = c.interpolatedWith (juce::Colour (0xffffe2c4), (vel01 - 0.8f) / 0.2f * 0.75f);
    return c;
}

static bool isBlack (int p)
{
    const int pc = p % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto area = noteArea();
    const float w = (float) area.getWidth();
    const float rowH = rowHeight (area);
    const float yOff = panAccum * rowH;   // smooth middle-drag between rows

    // rows (with a scale on, only the notes of the scale are shown)
    for (int r = yOff > 0.0f ? -1 : 0; r < (int) rows.size() + (yOff < 0.0f ? 1 : 0); ++r)
    {
        const int p = pitchForRow (r);
        if (p < 0) continue;
        const auto row = juce::Rectangle<float> ((float) area.getX(), area.getY() + (float) r * rowH + yOff, w, rowH);
        g.setColour (isBlack (p) ? bg.darker (0.12f) : bg.interpolatedWith (panelHi, 0.45f));
        g.fillRect (row);
        if (p % 12 == 0 || (scaleMask != 0 && ((p - scaleRoot) % 12 + 12) % 12 == 0))
        {
            g.setColour (gridMinor);
            g.drawHorizontalLine ((int) row.getBottom(), (float) area.getX(), (float) area.getRight());
        }

        // keyboard
        auto key = juce::Rectangle<float> (0.0f, row.getY(), (float) keyboardWidth, rowH);
        g.setColour (isBlack (p) ? juce::Colour (0xff111214) : juce::Colour (0xffc9cacd));
        g.fillRect (key.reduced (0.0f, rowH > 6 ? 0.5f : 0.0f));
        if (scaleMask != 0 && ((p - scaleRoot) % 12 + 12) % 12 == 0)
        {
            g.setColour (orange);
            g.fillRect (key.withWidth (3.0f));
        }
        if ((p % 12 == 0 && rowH >= 7.0f) || rowH >= 13.0f)
        {
            g.setColour (isBlack (p) ? juce::Colour (0xffb4b9be) : juce::Colour (0xff111214));
            g.setFont (font (juce::jmin (11.0f, rowH * 0.9f)));
            g.drawText (Splish::noteName (p), key.reduced (4.0f, 0.0f), juce::Justification::centredRight);
        }
    }

    // area outside the generated span (dotted counts don't fill the clip)
    if (pattern != nullptr && pattern->clip.span < pattern->clip.length)
    {
        const float x0 = area.getX() + (float) timeline.toX (pattern->clip.span, w);
        g.setColour (shadow.withAlpha (0.35f * shadowAlpha));
        g.fillRect (juce::Rectangle<float> (juce::jmax ((float) area.getX(), x0), (float) area.getY(),
                                            juce::jmax (0.0f, area.getRight() - x0), (float) area.getHeight()));
    }

    // grid
    const auto grid = timeline.grid (w);
    auto drawGrid = [&] (double step, juce::Colour c)
    {
        if (step / (timeline.viewEnd - timeline.viewStart) * w < 3.0)
            return;
        g.setColour (c);
        const double first = std::ceil (timeline.viewStart / step - 1e-9) * step;
        for (double u = first; u <= timeline.viewEnd + 1e-9; u += step)
            g.drawVerticalLine (area.getX() + (int) std::round (timeline.toX (u, w)), (float) area.getY(), (float) area.getBottom());
    };
    drawGrid (grid.minor, gridMinor);
    // Trip / Dots add their own (fainter, tinted) lines on top of the straight grid
    if (timeline.beats && timeline.fixedStep() <= 0.0)
    {
        if (timeline.triplets) drawGrid (grid.minor * 4.0 / 3.0, blue.withAlpha (0.18f));
        if (timeline.dotted)   drawGrid (grid.minor * 3.0, teal.withAlpha (0.18f));
    }
    drawGrid (grid.major, gridMajor);

    g.saveState();
    g.reduceClipRegion (area);
    drawNotes (g, area);
    g.restoreState();

    // ruler
    auto ruler = getLocalBounds().removeFromTop (rulerHeight);
    g.setColour (panel);
    g.fillRect (ruler);
    g.setColour (line);
    g.drawHorizontalLine (ruler.getBottom() - 1, 0.0f, (float) getWidth());
    g.setFont (font (11.0f));
    {
        const double step = grid.major;
        const double first = std::ceil (timeline.viewStart / step - 1e-9) * step;
        for (double u = first; u <= timeline.viewEnd + 1e-9; u += step)
        {
            const int x = area.getX() + (int) std::round (timeline.toX (u, w));
            g.setColour (gridMajor);
            g.drawVerticalLine (x, (float) ruler.getBottom() - 7.0f, (float) ruler.getBottom());
            g.setColour (textDim);
            g.drawText (timeline.label (u), x + 3, ruler.getY(), 70, ruler.getHeight() - 4, juce::Justification::bottomLeft);
        }
    }
    g.setColour (panel);
    g.fillRect (0, 0, keyboardWidth, rulerHeight);

    // playhead
    if (playhead >= 0.0 && pattern != nullptr)
    {
        const float x = area.getX() + (float) timeline.toX (playhead * pattern->clip.length, w);
        if (x >= area.getX() && x <= area.getRight())
        {
            g.setColour (white.withAlpha (0.8f));
            g.drawLine (x, 0.0f, x, (float) getHeight(), 1.0f);
        }
    }

    g.setColour (line);
    g.drawRect (getLocalBounds());

    drawRecess (g, getLocalBounds().toFloat());
}

void PianoRoll::drawNotes (juce::Graphics& g, juce::Rectangle<int> area)
{
    if (pattern == nullptr || pattern->notes.empty())
        return;
    const auto& notes = pattern->notes;
    const float w = (float) area.getWidth();
    const float rowH = rowHeight (area);
    const float yOff = panAccum * rowH;
    const int above = yOff > 0.0f ? pitchForRow (-1) : -1;
    const int below = yOff < 0.0f ? pitchForRow ((int) rows.size()) : -1;
    const int numRows = (int) rows.size();
    // visible row of a pitch, -1 / numRows for the extra rows, or INT_MIN when hidden
    auto rowIndex = [&] (int pitch)
    {
        const int r = rowOf[(size_t) pitch];
        if (r >= 0) return r;
        if (pitch == above) return -1;
        if (pitch == below) return numRows;
        return std::numeric_limits<int>::min();
    };

    auto first = std::lower_bound (notes.begin(), notes.end(), timeline.viewStart - timeline.length,
                                   [] (const Splish::NoteEvent& e, double v) { return e.start < v; });
    auto last = std::lower_bound (notes.begin(), notes.end(), timeline.viewEnd,
                                  [] (const Splish::NoteEvent& e, double v) { return e.start < v; });
    const auto visible = std::distance (first, last);

    if (visible > 3000)
    {
        // Dense: rasterise into one cell per (pixel column, pitch row), then
        // draw horizontal runs. Cost depends on pixels, not on note count.
        const int cols = area.getWidth();
        std::vector<std::uint8_t> cells ((size_t) cols * (size_t) (numRows + 2), 0);
        for (auto it = first; it != last; ++it)
        {
            const int r = rowIndex (it->pitch);
            if (r == std::numeric_limits<int>::min()) continue;
            const double e = it->start + it->length;
            if (e < timeline.viewStart) continue;
            const int x0 = juce::jlimit (0, cols - 1, (int) timeline.toX (it->start, w));
            const int x1 = juce::jlimit (0, cols - 1, (int) timeline.toX (e, w));
            auto* row = cells.data() + (size_t) (r + 1) * (size_t) cols;
            const auto v = (std::uint8_t) juce::jmax (1, (int) it->velocity);
            for (int x = x0; x <= x1; ++x) row[x] = std::max (row[x], v);
        }
        for (int r = -1; r <= numRows; ++r)
        {
            const auto* row = cells.data() + (size_t) (r + 1) * (size_t) cols;
            const float y = area.getY() + (float) r * rowH + yOff;
            for (int x = 0; x < cols;)
            {
                if (! row[x]) { ++x; continue; }
                const int level = row[x] / 8;   // 16 brightness levels per run
                int x1 = x;
                while (x1 < cols && row[x1] && row[x1] / 8 == level) ++x1;
                g.setColour (velocityColour ((level * 8 + 4) / 127.0f));
                g.fillRect (juce::Rectangle<float> ((float) (area.getX() + x), y + 0.5f, (float) (x1 - x), juce::jmax (1.0f, rowH - 1.0f)));
                x = x1;
            }
        }
        return;
    }

    for (auto it = first; it != last; ++it)
    {
        const int r = rowIndex (it->pitch);
        if (r == std::numeric_limits<int>::min()) continue;
        const double e = it->start + it->length;
        if (e < timeline.viewStart) continue;
        const float x0 = area.getX() + (float) timeline.toX (it->start, w);
        const float x1 = area.getX() + (float) timeline.toX (e, w);
        auto rect = juce::Rectangle<float> (x0, area.getY() + (float) r * rowH + yOff, juce::jmax (1.5f, x1 - x0), rowH).reduced (0.0f, rowH > 5 ? 0.5f : 0.0f);
        const float vel = it->velocity / 127.0f;
        g.setColour (velocityColour (vel));
        g.fillRoundedRectangle (rect, juce::jmin (2.0f, rowH * 0.25f));
        if (rect.getWidth() > 4 && rowH > 5)
        {
            g.setColour (shadow.withAlpha (0.5f));
            g.drawRoundedRectangle (rect, juce::jmin (2.0f, rowH * 0.25f), 1.0f);
        }
    }
}

//==============================================================================
void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    if (e.x < keyboardWidth && e.y >= rulerHeight)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else if (e.y < rulerHeight && e.x >= keyboardWidth)
        setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);
    else if (noteArea().contains (e.getPosition()))
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    lastDrag = e.position;
    if (e.mods.isMiddleButtonDown())
        drag = Drag::Pan;
    else if (e.x < keyboardWidth && e.y >= rulerHeight)
    {
        drag = Drag::Keys;
        const auto a = noteArea();
        const double f = juce::jlimit (0.0, 1.0, (double) (e.position.y - a.getY()) / a.getHeight());
        keysAnchor = highPitch - f * (highPitch - lowPitch);
    }
    else if (e.y < rulerHeight && e.x >= keyboardWidth)
    {
        drag = Drag::Ruler;
        dragAnchor = timeline.toU (e.position.x - keyboardWidth, (float) noteArea().getWidth());
    }
    else if (noteArea().contains (e.getPosition()))
        drag = Drag::Out;
    else
        drag = Drag::None;
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::Ruler)
    {
        const auto d = e.position - lastDrag;
        lastDrag = e.position;
        const float w = (float) noteArea().getWidth();
        // dragging down zooms in, like Live
        if (std::abs (d.y) > 0.0f)
            timeline.zoomAround (dragAnchor, std::exp (-d.y * 0.012));
        if (std::abs (d.x) > 0.0f)
        {
            const double unitsPerPx = (timeline.viewEnd - timeline.viewStart) / w;
            timeline.scrollBy (-d.x * unitsPerPx);
            dragAnchor = timeline.toU (e.position.x - keyboardWidth, w);
        }
    }
    else if (drag == Drag::Keys)
    {
        // drag up/down on the keys zooms vertically around the mouse
        const float dy = e.position.y - lastDrag.y;
        lastDrag = e.position;
        const double span = highPitch - lowPitch;
        const double ns = juce::jlimit (6.0, 127.0, span * std::exp (dy * 0.01));
        const double f = span > 0 ? (keysAnchor - lowPitch) / span : 0.5;
        manualPitchView = true;
        setPitchView (keysAnchor - f * ns, keysAnchor - f * ns + ns);
    }
    else if (drag == Drag::Pan)
    {
        const auto d = e.position - lastDrag;
        lastDrag = e.position;
        const auto a = noteArea();
        timeline.scrollBy (-d.x * (timeline.viewEnd - timeline.viewStart) / a.getWidth());
        if (std::abs (d.y) > 0.0f)
        {
            // the notes follow the mouse smoothly; whole rows are scrolled as they
            // pass and the rest is painted as an offset until the button is let go
            panAccum += d.y / juce::jmax (1.0f, rowHeight (a));
            const int st = (int) panAccum;
            if (st != 0)
            {
                panAccum -= (float) st;
                scrollRows (st);
            }
            // nothing more to show past the ends of the MIDI range
            if ((panAccum > 0.0f && pitchForRow (-1) < 0) || (panAccum < 0.0f && pitchForRow ((int) rows.size()) < 0))
                panAccum = 0.0f;
            repaint();
        }
    }
    else if (drag == Drag::Out && e.getDistanceFromDragStart() > 6)
    {
        drag = Drag::None;
        if (onDragOut)
            onDragOut();
    }
}

void PianoRoll::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::Pan)
    {
        // snap to the nearest whole row again
        const int st = (int) std::round (panAccum);
        panAccum = 0.0f;
        scrollRows (st);
        repaint();
    }
    drag = Drag::None;
}

void PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y < rulerHeight)
        timeline.fit();
    else if (e.x < keyboardWidth)
    {
        manualPitchView = false;    // double-click the keys: fit to the notes again
        fitPitch();
        repaint();
    }
}

juce::String PianoRoll::getTooltip()
{
    const auto p = getMouseXYRelative();
    if (p.y < rulerHeight)
        return "Drag up/down to zoom, left/right to scroll. Double-click to fit the clip";
    if (p.x < keyboardWidth)
        return "Drag up/down or use the wheel to zoom the pitch range. Double-click to fit the notes";
    return "Drag onto a MIDI track to get the clip. Wheel zooms, middle-drag moves around, Shift+wheel scrolls";
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wh)
{
    const float w = (float) noteArea().getWidth();
    const float dy = wh.isReversed ? -wh.deltaY : wh.deltaY;
    const float dx = wh.isReversed ? -wh.deltaX : wh.deltaX;

    auto scrollPitch = [this] (float rowsToMove)
    {
        // accumulate, so small trackpad deltas add up instead of jumping
        pitchScroll += rowsToMove;
        const int st = (int) pitchScroll;
        if (st == 0)
            return;
        pitchScroll -= (float) st;
        scrollRows (st);
    };

    if (e.mods.isCommandDown() || e.mods.isCtrlDown() || (! wh.isSmooth && ! e.mods.isShiftDown()))
    {
        if (e.x < keyboardWidth && ! wh.isSmooth)
        {
            // wheel over the keys zooms the pitch range around the mouse
            const auto a = noteArea();
            const double f = juce::jlimit (0.0, 1.0, (double) (e.position.y - a.getY()) / a.getHeight());
            const double anchor = highPitch - f * (highPitch - lowPitch);
            const double span = highPitch - lowPitch;
            const double ns = juce::jlimit (6.0, 127.0, span * std::exp (-dy * 1.5));
            const double fr = span > 0 ? (anchor - lowPitch) / span : 0.5;
            manualPitchView = true;
            setPitchView (anchor - fr * ns, anchor - fr * ns + ns);
            return;
        }
        // mouse wheel (and Ctrl + trackpad) zooms time around the mouse
        timeline.zoomAround (timeline.toU (e.position.x - keyboardWidth, w), std::exp (-dy * 1.5));
        return;
    }
    if (wh.isSmooth)
    {
        // trackpad: each axis does one thing, so diagonal swipes don't jump
        if (dx != 0.0f)
            timeline.scrollBy (-dx * (timeline.viewEnd - timeline.viewStart) * 0.5);
        if (dy != 0.0f)
            scrollPitch (dy * (float) rows.size() * 0.5f);
        return;
    }
    // Shift + wheel scrolls sideways
    const float d = dx != 0.0f ? dx : dy;
    timeline.scrollBy (-d * (timeline.viewEnd - timeline.viewStart) * 0.5);
}
