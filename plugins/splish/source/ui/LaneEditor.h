#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

#include "seq/splish/splish.h"
#include "Timeline.h"
#include "Cursors.h"

//==============================================================================
// Step editor for the experimental Chords / Arp lanes. Rows are the chords
// (or arp types) picked in the browser; the horizontal grid is the curve
// grid (Grid X) with Snap. Each step stores a fixed chord / arp id, so
// changing which rows are shown never changes what is programmed.
//
//   click / drag in a row    paint that chord over the cells
//   drag a step              move it (in time, or to another row)
//   click a step             delete it
//   drag a step's end        lengthen / shorten it (it wins over its neighbours)
//   right-click              clear to the grid
//   Alt (while dragging)     snap off (or on, if Snap is off)
//==============================================================================
class LaneEditor : public juce::Component,
                   public juce::TooltipClient
{
public:
    explicit LaneEditor (Timeline&);

    void setLane (const Splish::StepLane&);
    const Splish::StepLane& getLane() const { return lane; }
    void setRows (std::vector<int> ids, std::function<juce::String (int)> nameOf, juce::Colour accent);
    void setGrid (int divisionsX, bool snapOn);
    void setPlayhead (double clipFraction);   // < 0: none
    // the other lane's steps, shown faintly behind (opacity 0 = hidden)
    void setOverlay (const Splish::StepLane&, juce::Colour, float opacity);

    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void clear();
    void randomise();   // one random highlighted row per grid step

    std::function<void (const Splish::StepLane&)> onChange;
    std::function<void()> onHistoryChanged;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;

    bool dragging() const { return painting || grabbed.part != StepHit::None; }

private:
    static constexpr float kLabelW = 130.0f;
    juce::Rectangle<float> plotArea() const;
    juce::Rectangle<float> labelArea() const;
    float xToScreen (double x) const;
    double screenToX (float sx) const;
    int rowAt (float y) const;
    void paintRange (double x0, double x1);
    void pushUndo();

    // a drawn step under the mouse, and which part of it
    struct StepHit { enum Part { None, Body, Left, Right } part = None; double x0 = 0.0, x1 = 0.0; int id = -1; };
    StepHit hitStep (juce::Point<float>) const;
    double snapX (double x, bool snapNow) const;
    void setLaneFromBefore (double x0, double x1, int id);

    Timeline& timeline;
    Splish::StepLane lane, before;
    std::vector<int> rows;
    std::function<juce::String (int)> nameOf;
    juce::Colour accent;
    int gridX = 8;
    double playhead = -1.0;
    Splish::StepLane overlayLane;
    juce::Colour overlayColour;
    float overlayOpacity = 0.15f;
    bool snap = true;

    bool painting = false;
    StepHit grabbed;            // the step being moved / trimmed
    double grabX = 0.0;
    bool grabMoved = false;
    juce::MouseCursor grabCursor { SplishCursors::grabbing() },
                      trimLeftCursor { SplishCursors::bracket (true) },
                      trimRightCursor { SplishCursors::bracket (false) };
    int paintId = -1;
    double anchorX = 0.0;
    std::vector<Splish::StepLane> undoStack, redoStack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LaneEditor)
};
