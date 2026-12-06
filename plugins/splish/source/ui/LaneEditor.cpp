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
    if (painting || l == lane)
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

void LaneEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.mods.isMiddleButtonDown())
        return;
    if (e.position.x < plotArea().getX())
        return;   // the name column
    const int r = rowAt (e.position.y);
    if (r < 0 && ! e.mods.isPopupMenu())
        return;
    paintId = (e.mods.isPopupMenu() || e.mods.isAltDown()) ? -1 : rows[(size_t) r];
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
    if (! painting)
        return;
    const double x = screenToX (e.position.x);
    double lo = juce::jmin (anchorX, x), hi = juce::jmax (anchorX, x);
    const double cell = 1.0 / gridX;
    if (snap)
    {
        lo = std::floor (lo / cell + 1e-9) * cell;
        hi = (std::floor (hi / cell + 1e-9) + 1.0) * cell;
    }
    else if (hi - lo < 1e-6)
        hi = lo + cell;   // a plain click paints one grid cell
    paintRange (lo, juce::jmin (1.0, hi));
}

void LaneEditor::mouseUp (const juce::MouseEvent&)
{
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
    return "Experimental. Click or drag in a row to set it over time (Chords need CHORD on, Arp needs ARP on). Empty steps play single notes / no arp. Right-click or Alt-drag clears back to the main setting";
}
