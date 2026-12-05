#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <optional>

//==============================================================================
// A number field that is set three ways: drag up/down, mouse wheel, or click
// to type. Shift while dragging or scrolling is fine adjustment.
//
// Value stepping is configurable:
//   - Linear:  the full range over `linearPixels` of drag
//   - Log:     multiplicative, for huge ranges like 1..500,000 notes
//   - stepper: walks a list (e.g. musical note counts), one step per few pixels
//==============================================================================
class ValueField : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    enum class Mode { Linear, Log };

    ValueField (juce::String label = {});
    ~ValueField() override;

    void setRange (double min, double max, bool integer);
    void setMode (Mode m) { mode = m; }
    void setLinearPixels (double px) { linearPixels = px; }
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void setLabel (const juce::String& l) { label = l; repaint(); }
    void setBackgroundAlpha (float a) { bgAlpha = a; repaint(); }

    void setValue (double v);   // no callback
    double getValue() const { return value; }

    std::function<juce::String (double)> toText;
    std::function<std::optional<double> (const juce::String&)> fromText;
    std::function<double (double value, int steps)> stepper;
    std::function<void (double)> onChange;
    std::function<void()> onGestureBegin, onGestureEnd;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

private:
    void stepBy (int steps, bool fine);
    void showEditor (const juce::String& initialText, bool selectAll);
    double clampValue (double v) const;
    void userSet (double v);
    void commitEditor();

    juce::String label;
    juce::Colour accent;
    double value = 0.0, minV = 0.0, maxV = 1.0;
    bool integer = false;
    float bgAlpha = 1.0f;
    Mode mode = Mode::Linear;
    double linearPixels = 300.0;

    double dragStartValue = 0.0;
    bool dragging = false;
    float wheelAccum = 0.0f;
    std::unique_ptr<juce::TextEditor> editor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueField)
};

//==============================================================================
// Binds a ValueField to a host parameter (value, gestures, automation).
class FieldAttachment
{
public:
    FieldAttachment (juce::RangedAudioParameter&, ValueField&);
private:
    juce::ParameterAttachment attachment;
};
