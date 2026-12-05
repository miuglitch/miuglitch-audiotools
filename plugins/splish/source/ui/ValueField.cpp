#include "ValueField.h"
#include "Theme.h"

using namespace SplishTheme;

namespace
{
    std::vector<ValueField*>& allFields()
    {
        static std::vector<ValueField*> fields;
        return fields;
    }
}

//==============================================================================
// A scrolling list of options under the field. It never takes keyboard focus,
// so typing keeps going to the field's text editor.
class ValueField::OptionList : public juce::Component
{
public:
    OptionList (ValueField& f, std::vector<Option> o) : field (f), opts (std::move (o))
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setAlwaysOnTop (true);
        current = closestTo (field.getValue());
        highlight = current;
    }

    static constexpr int rowH = 22, maxRows = 12;

    int numVisible() const { return juce::jmin (maxRows, (int) opts.size()); }

    void scrollToShow (int i)
    {
        const int vis = numVisible();
        if (i < top) top = i;
        if (i >= top + vis) top = i - vis + 1;
        top = juce::jlimit (0, juce::jmax (0, (int) opts.size() - vis), top);
        repaint();
    }

    void centreOn (int i)
    {
        top = i - numVisible() / 2;
        scrollToShow (juce::jlimit (0, (int) opts.size() - 1, i));
    }

    void matchText (const juce::String& t)
    {
        const auto q = t.trim().toLowerCase();
        if (q.isEmpty()) return;
        for (int i = 0; i < (int) opts.size(); ++i)
            if (opts[(size_t) i].text.toLowerCase().startsWith (q))
            {
                highlight = i;
                scrollToShow (i);
                return;
            }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (panel);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (field.getAccent());
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setFont (font (14.0f, true));
        for (int v = 0; v < numVisible(); ++v)
        {
            const int i = top + v;
            if (i >= (int) opts.size()) break;
            auto row = juce::Rectangle<int> (1, 1 + v * rowH, getWidth() - 2, rowH);
            if (i == hover || i == highlight)
            {
                g.setColour (panelHi.brighter (i == hover ? 0.12f : 0.0f));
                g.fillRect (row);
            }
            g.setColour (i == current ? field.getAccent() : text);
            g.drawText (opts[(size_t) i].text, row.reduced (8, 0), juce::Justification::centredLeft);
        }
        if ((int) opts.size() > numVisible())
        {
            // scroll position
            const float h = (float) getHeight() * numVisible() / (float) opts.size();
            const float y = (float) (getHeight() - h) * top / (float) juce::jmax (1, (int) opts.size() - numVisible());
            g.setColour (textDim.withAlpha (0.5f));
            g.fillRoundedRectangle ((float) getWidth() - 4.0f, y + 2.0f, 2.0f, h - 4.0f, 1.0f);
        }
    }

    int rowAt (juce::Point<int> p) const
    {
        const int i = top + (p.y - 1) / rowH;
        return i >= 0 && i < (int) opts.size() && p.y >= 1 ? i : -1;
    }

    void mouseMove (const juce::MouseEvent& e) override { hover = rowAt (e.getPosition()); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.getPosition());
        if (i >= 0 && e.mouseWasClicked())
            field.pick (opts[(size_t) i].value);   // deletes this list
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        wheel += -w.deltaY * 8.0f;
        const int steps = (int) wheel;
        wheel -= (float) steps;
        top = juce::jlimit (0, juce::jmax (0, (int) opts.size() - numVisible()), top + steps);
        repaint();
    }

    int currentIndex() const { return current; }

    ValueField& field;

private:
    int closestTo (double v) const
    {
        int best = 0;
        for (int i = 1; i < (int) opts.size(); ++i)
            if (std::abs (opts[(size_t) i].value - v) < std::abs (opts[(size_t) best].value - v))
                best = i;
        return best;
    }

    std::vector<Option> opts;
    int top = 0, current = 0, highlight = -1, hover = -1;
    float wheel = 0.0f;
};

//==============================================================================
juce::Colour ValueField::getAccent() const { return customAccent ? accent : orange; }

ValueField::ValueField (juce::String l) : label (std::move (l)), accent (orange)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
    setWantsKeyboardFocus (true);
    allFields().push_back (this);
}

ValueField::~ValueField()
{
    auto& f = allFields();
    f.erase (std::remove (f.begin(), f.end(), this), f.end());
}

void ValueField::dismissAllFor (juce::Component* clicked)
{
    for (auto* f : std::vector<ValueField*> (allFields()))
    {
        const bool inside = clicked != nullptr
                            && (clicked == f || f->isParentOf (clicked)
                                || (f->optionList != nullptr && (clicked == f->optionList.get() || f->optionList->isParentOf (clicked))));
        if (inside)
            continue;
        if (f->editor != nullptr)
            f->closeEditor (true);
        else if (f->hasKeyboardFocus (true))
            f->giveAwayKeyboardFocus();
    }
}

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
    g.setColour (dragging || hasKeyboardFocus (false) ? getAccent() : line);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    // slightly sunk in: the top inner edge is in shadow
    g.setColour (shadow.withAlpha (0.28f * shadowAlpha * bgAlpha));
    g.drawHorizontalLine (1, r.getX() + 2.0f, r.getRight() - 2.0f);

    auto inner = getLocalBounds().reduced (6, 2);
    const bool twoLine = label.isNotEmpty() && getHeight() >= 34;
    if (twoLine)
    {
        g.setColour (textDim);
        g.setFont (font (11.5f, true));
        g.drawText (label.toUpperCase(), inner.removeFromTop (inner.getHeight() * 2 / 5), juce::Justification::bottomLeft);
    }
    g.setColour (dragging ? getAccent() : text);
    g.setFont (font (juce::jmin (16.0f, inner.getHeight() * 0.8f), true));
    const auto txt = toText ? toText (value) : juce::String (value, integer ? 0 : 2);
    g.drawFittedText (twoLine || label.isEmpty() ? txt : label + "  " + txt, inner, juce::Justification::centredLeft, 1);
}

void ValueField::mouseDown (const juce::MouseEvent&)
{
    if (editor == nullptr)
        grabKeyboardFocus();    // (the open text editor keeps the focus while typing)
    dragStartValue = value;
    dragging = false;
}

void ValueField::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! hasDefault)
        return;
    closeEditor (false);
    if (onGestureBegin) onGestureBegin();
    userSet (defaultValue);
    if (onGestureEnd) onGestureEnd();
}

void ValueField::mouseDrag (const juce::MouseEvent& e)
{
    const int dy = -e.getDistanceFromDragStartY();
    if (! dragging)
    {
        if (std::abs (dy) < 3)
            return;
        dragging = true;
        closeEditor (false);    // dragging wins over half-typed text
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
    if (e.mouseWasClicked() && e.mods.isLeftButtonDown() && editor == nullptr && e.getNumberOfClicks() == 1)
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
    editor->setInterceptsMouseClicks (false, false);   // drags and double-clicks reach the field
    addAndMakeVisible (*editor);
    editor->setBounds (getLocalBounds().reduced (2));
    editor->setFont (font (15.0f, true));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setText (initialText, false);
    editorStartText = initialText;
    if (selectAllText) editor->selectAll();
    else editor->moveCaretToEnd();
    editor->onReturnKey = [this] { commitEditor(); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    editor->onFocusLost = [this] { commitEditor(); };
    editor->onTextChange = [this] { if (optionList != nullptr && editor != nullptr) optionList->matchText (editor->getText()); };
    editor->grabKeyboardFocus();
    showOptions();
}

void ValueField::showOptions()
{
    optionList.reset();
    if (! options)
        return;
    auto opts = options();
    auto* top = getTopLevelComponent();
    if (opts.empty() || top == nullptr || top == this)
        return;

    optionList = std::make_unique<OptionList> (*this, std::move (opts));
    const int h = optionList->numVisible() * OptionList::rowH + 2;
    const auto fieldInTop = top->getLocalArea (this, getLocalBounds());
    auto r = juce::Rectangle<int> (fieldInTop.getX(), fieldInTop.getBottom() + 2, juce::jmax (getWidth(), 120), h);
    if (r.getBottom() > top->getHeight())
        r.setY (fieldInTop.getY() - 2 - h);   // no room below: open upwards
    r.setX (juce::jlimit (0, juce::jmax (0, top->getWidth() - r.getWidth()), r.getX()));
    optionList->setBounds (r);
    top->addAndMakeVisible (*optionList);
    optionList->centreOn (optionList->currentIndex());
}

void ValueField::pick (double v)
{
    closeEditor (false);
    if (onGestureBegin) onGestureBegin();
    userSet (v);
    if (onGestureEnd) onGestureEnd();
}

void ValueField::closeEditor (bool commit)
{
    if (commit && editor != nullptr)
    {
        commitEditor();
        return;
    }
    if (editor != nullptr)
        editor->onFocusLost = nullptr;
    // delete after the callback that triggered this has returned
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ValueField> (this)]
    {
        if (sp == nullptr) return;
        sp->editor.reset();
        sp->optionList.reset();
    });
    if (editor != nullptr)
        editor->setVisible (false);
    if (optionList != nullptr)
        optionList->setVisible (false);
}

void ValueField::commitEditor()
{
    if (editor == nullptr)
        return;
    editor->onFocusLost = nullptr;
    const auto t = editor->getText().trim();
    if (t == editorStartText.trim())
    {
        closeEditor (false);   // nothing typed
        return;
    }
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
    closeEditor (false);
}

//==============================================================================
FieldAttachment::FieldAttachment (juce::RangedAudioParameter& p, ValueField& f)
    : attachment (p, [&f] (float v) { f.setValue (v); })
{
    const auto& r = p.getNormalisableRange();
    f.setRange (r.start, r.end, r.interval >= 1.0f);
    f.setDefault (p.convertFrom0to1 (p.getDefaultValue()));
    f.onChange = [this] (double v) { attachment.setValueAsPartOfGesture ((float) v); };
    f.onGestureBegin = [this] { attachment.beginGesture(); };
    f.onGestureEnd = [this] { attachment.endGesture(); };
    attachment.sendInitialUpdate();
}
