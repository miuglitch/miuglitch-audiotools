#include "LaneEditor.h"
#include "Theme.h"

using namespace SplishTheme;
using Splish::StepLane;

LaneEditor::LaneEditor (Timeline& t) : timeline (t), accent (orange)
{
    timeline.listeners.push_back ([this] { repaint(); });
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LaneEditor::setLane (const StepLane& l)
{
    if (dragging() || l == lane)
        return;
    lane = l;
    repaint();
}

void LaneEditor::setRows (std::vector<int> ids, std::function<juce::String (int)> names, juce::Colour c)
{
    rows = std::move (ids);
    nameOf = std::move (names);
    accent = c;
    repaint();
}

void LaneEditor::setGrid (int dx, bool snapOn)
{
    gridX = juce::jlimit (1, 64, dx);
    snap = snapOn;
    repaint();
}

void LaneEditor::setOverlay (const StepLane& l, juce::Colour c, float opacity)
{
    if (l == overlayLane && c == overlayColour && opacity == overlayOpacity)
        return;
    overlayLane = l;
    overlayColour = c;
    overlayOpacity = juce::jlimit (0.0f, 1.0f, opacity);
    repaint();
}

juce::Rectangle<float> LaneEditor::plotArea() const
{
    return getLocalBounds().toFloat().reduced (0.0f, 4.0f).withTrimmedLeft (kLabelW);
}

juce::Rectangle<float> LaneEditor::labelArea() const
{
    return getLocalBounds().toFloat().reduced (0.0f, 4.0f).withWidth (kLabelW);
}

float LaneEditor::xToScreen (double x) const
{
    const auto a = plotArea();
    return a.getX() + (float) timeline.toX (x * timeline.length, a.getWidth());
}

double LaneEditor::screenToX (float sx) const
{
    const auto a = plotArea();
    return juce::jlimit (0.0, 1.0, timeline.toU (sx - a.getX(), a.getWidth()) / timeline.length);
}

int LaneEditor::rowAt (float y) const
{
    const auto a = plotArea();
    if (rows.empty()) return -1;
    const int r = (int) ((y - a.getY()) / (a.getHeight() / (float) rows.size()));
    return juce::jlimit (0, (int) rows.size() - 1, r);
}

void LaneEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto a = plotArea();
    const float rowH = rows.empty() ? a.getHeight() : a.getHeight() / (float) rows.size();

    // rows
    for (size_t r = 0; r < rows.size(); ++r)
    {
        const auto row = juce::Rectangle<float> (a.getX(), a.getY() + rowH * (float) r, a.getWidth(), rowH);
        g.setColour (r % 2 == 0 ? bg.interpolatedWith (panelHi, 0.35f) : bg);
        g.fillRect (row);
    }
    // vertical grid
    g.setColour (gridMinor);
    for (int i = 1; i < gridX; ++i)
    {
        const float x = xToScreen ((double) i / gridX);
        if (x >= a.getX() && x <= a.getRight())
            g.drawVerticalLine ((int) std::round (x), a.getY(), a.getBottom());
    }

    // the other lane's steps, full height, behind this lane's
    if (overlayOpacity > 0.0f)
    {
        for (size_t k = 0; k < overlayLane.steps.size(); ++k)
        {
            const auto& st = overlayLane.steps[k];
            if (st.id < 0) continue;
            const double x1 = k + 1 < overlayLane.steps.size() ? overlayLane.steps[k + 1].x : 1.0;
            const float sx0 = juce::jmax (a.getX(), xToScreen (st.x)), sx1 = juce::jmin (a.getRight(), xToScreen (x1));
            if (sx1 <= sx0) continue;
            const auto r = juce::Rectangle<float> (sx0, a.getY(), sx1 - sx0, a.getHeight()).reduced (0.5f, 0.0f);
            g.setColour (overlayColour.withAlpha (overlayOpacity * 0.8f));
            g.fillRect (r);
            g.setColour (overlayColour.withAlpha (juce::jmin (1.0f, overlayOpacity * 2.5f)));
            g.drawVerticalLine ((int) std::round (r.getX()), a.getY(), a.getBottom());
        }
    }

    // steps
    for (size_t k = 0; k < lane.steps.size(); ++k)
    {
        const auto& st = lane.steps[k];
        if (st.id < 0) continue;
        const double x1 = k + 1 < lane.steps.size() ? lane.steps[k + 1].x : 1.0;
        const float sx0 = juce::jmax (a.getX(), xToScreen (st.x)), sx1 = juce::jmin (a.getRight(), xToScreen (x1));
        if (sx1 <= sx0) continue;
        const auto it = std::find (rows.begin(), rows.end(), st.id);
        if (it == rows.end())
        {
            // programmed, but not in the list right now: shown faintly over all rows
            auto r = juce::Rectangle<float> (sx0, a.getY(), sx1 - sx0, a.getHeight());
            g.setColour (accent.withAlpha (0.10f));
            g.fillRect (r);
            g.setColour (textDim);
            g.setFont (font (11.0f, false));
            if (nameOf) g.drawFittedText (nameOf (st.id), r.reduced (4.0f, 2.0f).toNearestInt(), juce::Justification::topLeft, 1);
            continue;
        }
        const int r = (int) std::distance (rows.begin(), it);
        auto cell = juce::Rectangle<float> (sx0, a.getY() + rowH * (float) r, sx1 - sx0, rowH).reduced (0.5f, 1.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (cell, 2.0f);
        g.setColour (shadow.withAlpha (0.4f));
        g.drawRoundedRectangle (cell, 2.0f, 1.0f);
    }

    // row names in their own column on the left, never over the steps
    {
        const auto la = labelArea();
        g.setColour (panel);
        g.fillRect (la);
        g.setColour (shadow.withAlpha (0.6f * shadowAlpha));
        g.drawVerticalLine ((int) la.getRight() - 1, la.getY(), la.getBottom());
        g.setColour (line);
        g.drawVerticalLine ((int) la.getRight(), la.getY(), la.getBottom());
        g.setFont (font (juce::jlimit (10.0f, 14.0f, rowH * 0.6f), true));
        for (size_t r = 0; r < rows.size(); ++r)
        {
            const auto row = juce::Rectangle<float> (la.getX() + 8.0f, la.getY() + rowH * (float) r, la.getWidth() - 12.0f, rowH);
            if (r % 2 == 0)
            {
                g.setColour (panelHi.withAlpha (0.35f));
                g.fillRect (row.withX (la.getX()).withWidth (la.getWidth() - 1.0f));
            }
            g.setColour (text);
            g.drawFittedText (nameOf ? nameOf (rows[r]) : juce::String (rows[r]), row.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        }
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
    if (rows.empty())
    {
        g.setColour (textDim);
        g.setFont (font (14.0f, false));
        g.drawText ("Pick chords with the browser button above", getLocalBounds().toFloat(), juce::Justification::centred);
    }

    drawRecess (g, getLocalBounds().toFloat());
    g.setColour (line);
    g.drawRect (getLocalBounds());
}

void LaneEditor::pushUndo()
{
    undoStack.push_back (lane);
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
    if (onHistoryChanged) onHistoryChanged();
}

void LaneEditor::paintRange (double x0, double x1)
{
    lane = before;
    lane.paint (x0, x1, paintId);
    repaint();
    if (onChange) onChange (lane);
}

LaneEditor::StepHit LaneEditor::hitStep (juce::Point<float> pos) const
{
    StepHit h;
    const auto a = plotArea();
    if (rows.empty() || pos.x < a.getX() || ! a.contains (pos))
        return h;
    const int id = rows[(size_t) rowAt (pos.y)];
    for (size_t k = 0; k < lane.steps.size(); ++k)
    {
        if (lane.steps[k].id != id) continue;
        const double x0 = lane.steps[k].x, x1 = k + 1 < lane.steps.size() ? lane.steps[k + 1].x : 1.0;
        const float s0 = xToScreen (x0), s1 = xToScreen (x1);
        if (pos.x < s0 - 4.0f || pos.x > s1 + 4.0f) continue;
        const float edge = juce::jmin (6.0f, (s1 - s0) * 0.3f);
        h.x0 = x0; h.x1 = x1; h.id = id;
        if (std::abs (pos.x - s0) <= edge && (s1 - s0) > 10.0f)      h.part = StepHit::Left;
        else if (std::abs (pos.x - s1) <= edge && (s1 - s0) > 10.0f) h.part = StepHit::Right;
        else if (pos.x >= s0 && pos.x <= s1)                          h.part = StepHit::Body;
        else continue;
        return h;
    }
    return {};
}

double LaneEditor::snapX (double x, bool snapNow) const
{
    return snapNow ? std::round (x * gridX) / gridX : x;
}

// the lane as it was when the drag began, with the grabbed step replaced by [x0, x1) = id
void LaneEditor::setLaneFromBefore (double x0, double x1, int id)
{
    lane = before;
    lane.paint (grabbed.x0, grabbed.x1, -1);
    if (id >= 0 && x1 > x0)
        lane.paint (juce::jlimit (0.0, 1.0, x0), juce::jlimit (0.0, 1.0, x1), id);
    repaint();
    if (onChange) onChange (lane);
}

void LaneEditor::mouseMove (const juce::MouseEvent& e)
{
    switch (hitStep (e.position).part)
    {
        case StepHit::Left:  setMouseCursor (trimLeftCursor); break;
        case StepHit::Right: setMouseCursor (trimRightCursor); break;
        case StepHit::Body:  setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
        case StepHit::None:  setMouseCursor (juce::MouseCursor::PointingHandCursor); break;
    }
}

void LaneEditor::mouseExit (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LaneEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.mods.isMiddleButtonDown())
        return;
    if (e.position.x < plotArea().getX())
        return;   // the name column
    if (! e.mods.isPopupMenu())
        if (const auto h = hitStep (e.position); h.part != StepHit::None)
        {
            // grab a drawn step: move, trim, or (click without moving) delete it
            grabbed = h;
            grabX = screenToX (e.position.x);
            grabMoved = false;
            before = lane;
            pushUndo();
            if (h.part == StepHit::Body)
                setMouseCursor (grabCursor);
            return;
        }
    const int r = rowAt (e.position.y);
    if (r < 0 && ! e.mods.isPopupMenu())
        return;
    paintId = e.mods.isPopupMenu() ? -1 : rows[(size_t) r];
    before = lane;
    pushUndo();
    painting = true;
    anchorX = screenToX (e.position.x);
    mouseDrag (e);
}

void LaneEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown())
    {
        const auto d = e.getOffsetFromDragStart();
        (void) d;
        return;
    }
    if (grabbed.part != StepHit::None)
    {
        if (e.getDistanceFromDragStart() > 3)
            grabMoved = true;
        if (! grabMoved)
            return;
        const double x = screenToX (e.position.x);
        const bool sn = snap != e.mods.isAltDown();   // Alt: snap off for this drag (or on, if Snap is off)
        const double minLen = sn ? 1.0 / gridX : 0.005;
        if (grabbed.part == StepHit::Body)
        {
            const double len = grabbed.x1 - grabbed.x0;
            const double nx0 = juce::jlimit (0.0, juce::jmax (0.0, 1.0 - len), snapX (grabbed.x0 + (x - grabX), sn));
            const int r = rowAt (e.position.y);
            setLaneFromBefore (nx0, nx0 + len, r >= 0 ? rows[(size_t) r] : grabbed.id);
        }
        else if (grabbed.part == StepHit::Left)
            setLaneFromBefore (juce::jlimit (0.0, grabbed.x1 - minLen, snapX (x, sn)), grabbed.x1, grabbed.id);
        else
            setLaneFromBefore (grabbed.x0, juce::jlimit (grabbed.x0 + minLen, 1.0, snapX (x, sn)), grabbed.id);
        return;
    }
    if (! painting)
        return;
    const double x = screenToX (e.position.x);
    double lo = juce::jmin (anchorX, x), hi = juce::jmax (anchorX, x);
    const double cell = 1.0 / gridX;
    if (snap != e.mods.isAltDown())   // Alt: the other way round for this drag
    {
        lo = std::floor (lo / cell + 1e-9) * cell;
        hi = (std::floor (hi / cell + 1e-9) + 1.0) * cell;
    }
    else if (hi - lo < 1e-6)
        hi = lo + cell;   // a plain click paints one grid cell
    paintRange (lo, juce::jmin (1.0, hi));
}

void LaneEditor::mouseUp (const juce::MouseEvent& e)
{
    if (grabbed.part != StepHit::None)
    {
        if (! grabMoved)
            setLaneFromBefore (0.0, 0.0, -1);   // a click on a step deletes it
        grabbed = {};
        if (undoStack.size() > 0 && undoStack.back() == lane)
        {
            undoStack.pop_back();
            if (onHistoryChanged) onHistoryChanged();
        }
        mouseMove (e);
        return;
    }
    if (painting && undoStack.size() > 0 && undoStack.back() == lane)
    {
        undoStack.pop_back();   // nothing changed
        if (onHistoryChanged) onHistoryChanged();
    }
    painting = false;
}

void LaneEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto a = plotArea();
    const float dy = w.isReversed ? -w.deltaY : w.deltaY;
    const float dx = w.isReversed ? -w.deltaX : w.deltaX;
    if (e.mods.isCommandDown() || e.mods.isCtrlDown() || (! w.isSmooth && ! e.mods.isShiftDown()))
        timeline.zoomAround (timeline.toU (e.position.x - a.getX(), a.getWidth()), std::exp (-dy * 1.5));
    else
        timeline.scrollBy (-(w.isSmooth ? dx : (dx != 0.0f ? dx : dy)) * (timeline.viewEnd - timeline.viewStart) * 0.5);
}

bool LaneEditor::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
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
    return false;
}

void LaneEditor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (lane);
    lane = undoStack.back();
    undoStack.pop_back();
    repaint();
    if (onChange) onChange (lane);
    if (onHistoryChanged) onHistoryChanged();
}

void LaneEditor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (lane);
    lane = redoStack.back();
    redoStack.pop_back();
    repaint();
    if (onChange) onChange (lane);
    if (onHistoryChanged) onHistoryChanged();
}

void LaneEditor::clear()
{
    if (lane.steps.empty()) return;
    pushUndo();
    lane = {};
    repaint();
    if (onChange) onChange (lane);
}

void LaneEditor::randomise()
{
    if (rows.empty()) return;
    pushUndo();
    lane = {};
    juce::Random r;
    for (int c = 0; c < gridX; ++c)
        if (r.nextFloat() >= 0.25f)   // about one step in four stays empty
            lane.paint ((double) c / gridX, (double) (c + 1) / gridX, rows[(size_t) r.nextInt ((int) rows.size())]);
    repaint();
    if (onChange) onChange (lane);
}

juce::String LaneEditor::getTooltip()
{
    return "Experimental. Click or drag in a row to set it over time. With the tab light on the lane decides every step: empty steps play single notes / no arp. Drag a step to move it, click it to delete it, drag its ends to resize. Alt: snap off. Right-click erases to the grid";
}

void LaneEditor::setPlayhead (double clipFraction)
{
    if (std::abs (clipFraction - playhead) > 1e-6)
    {
        playhead = clipFraction;
        repaint();
    }
}
