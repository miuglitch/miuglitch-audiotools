#include "ValueField.h"
#include "Theme.h"

using namespace SplishTheme;

ValueField::ValueField (juce::String l) : label (std::move (l)), accent (orange)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
    setWantsKeyboardFocus (true);
}

ValueField::~ValueField() = default;

void ValueField::setRange (double mn, double mx, bool isInt)
{
    minV = mn; maxV = mx; integer = isInt;
    value = clampValue (value);
    repaint();
}

double ValueField::clampValue (double v) const
{
    v = juce::jlimit (minV, maxV, v);
    return integer ? std::round (v) : v;
}

void ValueField::setValue (double v)
{
    v = clampValue (v);
    if (v != value)
    {
        value = v;
        repaint();
    }
}

void ValueField::userSet (double v)
{
    v = clampValue (v);
    if (v == value)
        return;
    value = v;
    repaint();
    if (onChange)
        onChange (value);
}

void ValueField::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour ((isMouseOverOrDragging() ? panelHi.brighter (0.06f) : panelHi).withMultipliedAlpha (bgAlpha));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (dragging || hasKeyboardFocus (false) ? accent : line);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    auto inner = getLocalBounds().reduced (6, 2);
    const bool twoLine = label.isNotEmpty() && getHeight() >= 34;
    if (twoLine)
    {
        g.setColour (textDim);
        g.setFont (font (11.5f, true));
        g.drawText (label.toUpperCase(), inner.removeFromTop (inner.getHeight() * 2 / 5), juce::Justification::bottomLeft);
    }
    g.setColour (dragging ? accent : text);
    g.setFont (font (juce::jmin (16.0f, inner.getHeight() * 0.8f), true));
    const auto txt = toText ? toText (value) : juce::String (value, integer ? 0 : 2);
    g.drawFittedText (twoLine || label.isEmpty() ? txt : label + "  " + txt, inner, juce::Justification::centredLeft, 1);
}

void ValueField::mouseDown (const juce::MouseEvent&)
{
    grabKeyboardFocus();
    dragStartValue = value;
    dragging = false;
}

void ValueField::mouseDrag (const juce::MouseEvent& e)
{
    const int dy = -e.getDistanceFromDragStartY();
    if (! dragging)
    {
        if (std::abs (dy) < 3)
            return;
        dragging = true;
        if (onGestureBegin) onGestureBegin();
        e.source.enableUnboundedMouseMovement (true);
    }
    const bool fine = e.mods.isShiftDown();
    double v;
    if (stepper)
        v = stepper (dragStartValue, dy / (fine ? 24 : 6));
    else if (mode == Mode::Log)
    {
        const double k = std::log (juce::jmax (2.0, maxV / juce::jmax (1.0, minV))) / (fine ? 4000.0 : 900.0);
        v = juce::jmax (1.0, dragStartValue) * std::exp (k * dy) + dy * (fine ? 0.02 : 0.1);
        if (dragStartValue < 1.0) v -= 1.0 - dragStartValue;
    }
    else
        v = dragStartValue + dy * (maxV - minV) / (linearPixels * (fine ? 10.0 : 1.0));
    userSet (v);
}

void ValueField::mouseUp (const juce::MouseEvent& e)
{
    if (dragging)
    {
        dragging = false;
        e.source.enableUnboundedMouseMovement (false);
        if (onGestureEnd) onGestureEnd();
        repaint();
        return;
    }
    if (e.mouseWasClicked() && e.mods.isLeftButtonDown())
        showEditor (toText ? toText (value) : juce::String (value), true);
}

void ValueField::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelAccum += (w.isReversed ? -w.deltaY : w.deltaY);
    const int notches = (int) (wheelAccum / 0.1f);
    if (notches == 0)
        return;
    wheelAccum -= notches * 0.1f;

    stepBy (notches, e.mods.isShiftDown());
}

void ValueField::stepBy (int notches, bool fine)
{
    double v;
    if (stepper)
        v = stepper (value, notches);
    else if (mode == Mode::Log)
    {
        v = value * std::pow (fine ? 1.01 : 1.1, notches);
        if (integer && (int) std::round (v) == (int) value)
            v = value + notches;
    }
    else
    {
        const double step = integer ? 1.0 : (maxV - minV) / (fine ? 1000.0 : 100.0);
        v = value + notches * step;
    }
    if (onGestureBegin) onGestureBegin();
    userSet (v);
    if (onGestureEnd) onGestureEnd();
}

// Keyboard: type to enter a value, Enter to edit, arrows to step.
bool ValueField::keyPressed (const juce::KeyPress& k)
{
    if (editor != nullptr)
        return false;
    const bool fine = k.getModifiers().isShiftDown();
    if (k == juce::KeyPress::upKey)   { stepBy (1, fine);  return true; }
    if (k == juce::KeyPress::downKey) { stepBy (-1, fine); return true; }
    if (k == juce::KeyPress::returnKey)
    {
        showEditor (toText ? toText (value) : juce::String (value), true);
        return true;
    }
    const auto c = k.getTextCharacter();
    if (c > ' ' && ! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown())
    {
        showEditor (juce::String::charToString (c), false);
        return true;
    }
    return false;
}

void ValueField::showEditor (const juce::String& initialText, bool selectAllText)
{
    editor = std::make_unique<juce::TextEditor>();
    addAndMakeVisible (*editor);
    editor->setBounds (getLocalBounds().reduced (2));
    editor->setFont (font (15.0f, true));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setText (initialText, false);
    if (selectAllText) editor->selectAll();
    else editor->moveCaretToEnd();
    editor->onReturnKey = [this] { commitEditor(); };
    editor->onEscapeKey = [this, safeThis = juce::Component::SafePointer<ValueField> (this)]
    {
        editor->onFocusLost = nullptr;
        juce::MessageManager::callAsync ([sp = safeThis] { if (sp) sp->editor.reset(); });
    };
    editor->onFocusLost = [this] { commitEditor(); };
    editor->grabKeyboardFocus();
}

void ValueField::commitEditor()
{
    if (editor == nullptr)
        return;
    editor->onFocusLost = nullptr;
    const auto t = editor->getText().trim();
    std::optional<double> parsed;
    if (fromText)
        parsed = fromText (t);
    else if (t.containsAnyOf ("0123456789"))
        parsed = t.getDoubleValue();

    if (parsed)
    {
        if (onGestureBegin) onGestureBegin();
        userSet (*parsed);
        if (onGestureEnd) onGestureEnd();
    }
    // delete after the callback that triggered this has returned
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ValueField> (this)] { if (sp) sp->editor.reset(); });
}

//==============================================================================
FieldAttachment::FieldAttachment (juce::RangedAudioParameter& p, ValueField& f)
    : attachment (p, [&f] (float v) { f.setValue (v); })
{
    const auto& r = p.getNormalisableRange();
    f.setRange (r.start, r.end, r.interval >= 1.0f);
    f.onChange = [this] (double v) { attachment.setValueAsPartOfGesture ((float) v); };
    f.onGestureBegin = [this] { attachment.beginGesture(); };
    f.onGestureEnd = [this] { attachment.endGesture(); };
    attachment.sendInitialUpdate();
}
