#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

#include "seq/splish/splish.h"
#include "Timeline.h"

//==============================================================================
// Serum-LFO-style curve editor for one Splish curve at a time, with the other
// curves drawn behind it at an adjustable opacity. It shares the piano roll's
// Timeline, so zoom and grid are the same in both.
//
//   drag a node             move it (endpoints only move vertically)
//   drag a segment handle   bend the segment
//   drag empty space        draw: sets points on the grid (diagonal lines)
//   shift + drag            draw steps on the grid
//   double-click            add a node / delete a node
//   right-click a node      delete it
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

    const Splish::Curve& activeCurve() const { return curves[(size_t) active]; }

    int getSelectedNode() const { return selected; }
    void setSelectedNodeX (double x);   // 0..1 of the clip
    void setSelectedNodeY (double y);   // 0..1 curve value

    std::function<void (Splish::CurveId, const Splish::Curve&)> onCurveChanged;
    std::function<void()> onSelectionChanged;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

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

    Timeline& timeline;
    std::array<Splish::Curve, Splish::NumCurves> curves;
    Splish::CurveId active = Splish::Distribution;
    float overlayOpacity = 0.35f;

    int selected = -1;
    enum class Drag { None, Node, Bend, Draw } drag = Drag::None;
    int dragIndex = -1;
    double bendStart = 0.0;
    double lastDrawX = -1.0, lastDrawY = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};
