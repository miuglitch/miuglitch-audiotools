#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>

#include "seq/splish/splish.h"
#include "Timeline.h"

//==============================================================================
// Serum-LFO-style curve editor for one Splish curve at a time, with the other
// curves drawn behind it at an adjustable opacity. It shares the piano roll's
// Timeline, so zoom and grid are the same in both.
//
//   drag empty space        box-select nodes (Ctrl/Cmd adds to the selection)
//   click / Ctrl-click      select a node / toggle it in the selection
//   drag a node             move it, or the whole selection
//   drag a segment handle   bend the segment
//   shift + drag            draw steps on the grid
//   alt + drag              draw lines through grid points
//   double-click            add a node / delete a node
//   right-click, Delete     delete the node / the selection
//   Ctrl+Z / Ctrl+Shift+Z   undo / redo (also buttons in the editor)
//==============================================================================
class CurveEditor : public juce::Component
{
public:
    explicit CurveEditor (Timeline&);
    ~CurveEditor() override;

    void setCurves (const std::array<Splish::Curve, Splish::NumCurves>&);
    void setActive (Splish::CurveId);
    Splish::CurveId getActive() const { return active; }
    void setOverlayOpacity (float);
    // Notes to show behind the velocity curve (lower 60% of the panel).
    void setPattern (std::shared_ptr<const Splish::Pattern> p) { pattern = std::move (p); repaint(); }

    const Splish::Curve& activeCurve() const { return curves[(size_t) active]; }

    // The primary selected node (the one the node fields edit), or -1.
    int getSelectedNode() const { return selected; }
    void setSelectedNodeX (double x);   // 0..1 of the clip
    void setSelectedNodeY (double y);   // 0..1 curve value

    // Editing commands (also bound to keys)
    void beginGesture();                // call before an edit from outside, e.g. a node field
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void resetActive();
    void deleteSelection();
    void selectAll();

    std::function<void (Splish::CurveId, const Splish::Curve&)> onCurveChanged;
    std::function<void()> onSelectionChanged;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onHistoryChanged;

private:
    juce::Rectangle<float> plotArea() const;
    float xToScreen (double x) const;
    double screenToX (float sx) const;
    float yToScreen (double y) const;
    double screenToY (float sy) const;
    double snapY (double y) const;
    double gridStepX() const;

    int hitNode (juce::Point<float>) const;
    int hitHandle (juce::Point<float>) const;
    juce::Point<float> handlePos (int segment) const;

    void paintCurve (juce::Graphics&, const Splish::Curve&, juce::Colour, float alpha, bool fill);
    void drawAt (double x, double y, bool steps);
    void commit();
    void select (int);
    void clearSelection();
    void notifyAll (const std::array<Splish::Curve, Splish::NumCurves>& before);

    void paintVelocities (juce::Graphics&);

    Timeline& timeline;
    std::shared_ptr<const Splish::Pattern> pattern;
    std::array<Splish::Curve, Splish::NumCurves> curves;
    Splish::CurveId active = Splish::Distribution;
    float overlayOpacity = 0.35f;

    int selected = -1;
    std::vector<bool> selection;        // parallel to activeCurve().nodes
    enum class Drag { None, Move, Bend, Draw, Marquee, Pan } drag = Drag::None;
    int dragIndex = -1;
    bool drawSteps = false;
    juce::Point<float> dragStart;
    juce::Rectangle<float> marquee;
    std::vector<Splish::CurveNode> moveOrigin;
    std::vector<bool> moveOriginSel;
    std::vector<bool> marqueeBase;

    std::vector<std::array<Splish::Curve, Splish::NumCurves>> undoStack, redoStack;
    std::array<Splish::Curve, Splish::NumCurves> gestureSnapshot;
    bool gestureArmed = false;
    double bendStart = 0.0;
    double lastDrawX = -1.0, lastDrawY = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};
