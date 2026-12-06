#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include <vector>

#include "seq/splish/splish.h"
#include "Timeline.h"

//==============================================================================
// Read-only piano roll of a generated Splish pattern.
//  - Fits itself to the content (pitch range, and the clip length when it changes)
//  - Ruler: drag up/down to zoom around the mouse, left/right to scroll,
//    double-click to fit (like Ableton Live). Ctrl/Cmd + wheel zooms, wheel scrolls.
//  - Drag from the note area: drags the clip out as a MIDI file.
// Reusable in Splaesh: it only needs a Pattern and a Timeline.
//==============================================================================
class PianoRoll : public juce::Component,
                  public juce::SettableTooltipClient
{
public:
    explicit PianoRoll (Timeline&);
    ~PianoRoll() override;

    void setPattern (std::shared_ptr<const Splish::Pattern>);
    void setScale (int root, std::uint16_t mask);   // mask 0 = no scale shading
    void setPlayhead (double fraction);             // 0..1 of the clip, < 0 hides it
    void zoomToFit();                               // whole clip, all notes

    std::function<void()> onDragOut;

    static constexpr int keyboardWidth = 52;
    static constexpr int rulerHeight = 24;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;   // context hint for the hint bar

private:
    juce::Rectangle<int> noteArea() const;
    void fitPitch();
    void buildRows();
    float rowHeight (juce::Rectangle<int> area) const { return (float) area.getHeight() / (float) juce::jmax ((size_t) 1, rows.size()); }
    void drawNotes (juce::Graphics&, juce::Rectangle<int> area);

    Timeline& timeline;
    std::shared_ptr<const Splish::Pattern> pattern;
    int lowPitch = 48, highPitch = 72;
    std::vector<int> rows;              // visible pitches, top to bottom (out-of-scale rows hidden)
    std::array<int, 128> rowOf {};      // row index per pitch, -1 when hidden
    int scaleRoot = 60;
    std::uint16_t scaleMask = 0;
    double playhead = -1.0;

    void setPitchView (double lo, double hi);
    void scrollRows (int n);
    int pitchForRow (int r) const;

    enum class Drag { None, Ruler, Out, Keys, Pan } drag = Drag::None;
    bool manualPitchView = false;     // the user zoomed vertically: stop auto-fitting
    double keysAnchor = 60.0;
    float panAccum = 0.0f;
    float pitchScroll = 0.0f;
    juce::Point<float> lastDrag;
    double dragAnchor = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};
