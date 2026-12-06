#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

//==============================================================================
// Invisible holder for the fields that sit on top of the piano roll
// (note range, note count). The fields themselves are see-through.
class OverlayBox : public juce::Component
{
public:
    OverlayBox() { setInterceptsMouseClicks (false, true); }
};

//==============================================================================
// Dice icon button: rolls a new seed.
class DiceButton : public juce::Button
{
public:
    DiceButton() : juce::Button ("New seed") { setTooltip ("Roll a new seed (re-randomises scatter and random arp)"); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));
        const auto c = down ? orange.darker (0.3f) : (over ? orange.brighter (0.2f) : orange);
        g.setColour (c);
        g.drawRoundedRectangle (r, r.getWidth() * 0.2f, 1.8f);
        const float d = r.getWidth() * 0.15f;
        auto pip = [&] (float fx, float fy)
        {
            g.fillEllipse (r.getX() + r.getWidth() * fx - d * 0.5f, r.getY() + r.getHeight() * fy - d * 0.5f, d, d);
        };
        pip (0.28f, 0.28f); pip (0.72f, 0.28f); pip (0.5f, 0.5f); pip (0.28f, 0.72f); pip (0.72f, 0.72f);
    }
};

//==============================================================================
// Small enable light that sits inside a tab button: click to switch the
// whole tab's behaviour on or off.
class TabLight : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    std::function<void (bool)> onToggle;
    juce::Colour colour { SplishTheme::orange };

    void setOn (bool b) { if (b != on) { on = b; repaint(); } }
    bool isOn() const { return on; }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (8.0f, 8.0f);
        const bool selected = getParentComponent() != nullptr
                              && dynamic_cast<juce::Button*> (getParentComponent()) != nullptr
                              && static_cast<juce::Button*> (getParentComponent())->getToggleState();
        g.setColour (shadow.withAlpha (0.6f));
        g.fillEllipse (r.expanded (1.5f));
        if (on)
        {
            g.setColour (selected ? juce::Colours::white : colour);
            g.fillEllipse (r);
        }
        else
        {
            g.setColour (selected ? juce::Colours::black.withAlpha (0.5f) : textDim.withAlpha (0.5f));
            g.drawEllipse (r.reduced (0.5f), 1.2f);
        }
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        on = ! on;
        repaint();
        if (onToggle) onToggle (on);
    }

private:
    bool on = true;
};

//==============================================================================
// Orange-framed sketch of the current arp pattern: tones bottom to top, steps
// left to right, the way the pattern walks through them. Not interactive.
#include "seq/splish/splish.h"

class ArpPreview : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    void setPattern (Splish::ArpType t, int tones, bool enabled)
    {
        tones = juce::jlimit (1, 8, tones);
        if (t != type || tones != numTones || enabled != on)
        {
            type = t; numTones = tones; on = enabled;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto col = on ? orange : orange.withAlpha (0.35f);
        g.setColour (col);
        g.drawRoundedRectangle (r, 3.0f, 1.2f);
        draw (g, r.reduced (6.0f, 5.0f), type, numTones, col);
    }

    // The pattern sketch on its own (also used by the arp browser)
    static void draw (juce::Graphics& g, juce::Rectangle<float> a, Splish::ArpType type, int numTones, juce::Colour col)
    {
        numTones = juce::jlimit (1, 8, numTones);
        const int steps = juce::jlimit (4, 16, (int) (a.getWidth() / 7.0f));
        const float dx = a.getWidth() / (float) steps;
        const float dy = numTones > 1 ? (a.getHeight() - 4.0f) / (float) (numTones - 1) : 0.0f;
        auto pos = [&] (int step, int tone)
        {
            return juce::Point<float> (a.getX() + dx * (step + 0.5f),
                                       numTones > 1 ? a.getBottom() - 2.0f - tone * dy : a.getCentreY());
        };

        // faint rows
        g.setColour (col.withAlpha (0.15f));
        for (int t = 0; t < numTones; ++t)
            g.drawHorizontalLine ((int) pos (0, t).y, a.getX(), a.getRight());

        const float d = juce::jlimit (2.5f, 5.0f, juce::jmin (dx, dy > 0 ? dy : dx) * 0.6f);
        if (type == Splish::ArpType::Chord)
        {
            g.setColour (col);
            for (int s = 0; s < steps; ++s)
                for (int t = 0; t < numTones; ++t)
                    g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (pos (s, t)));
            return;
        }

        const auto idx = Splish::arpIndices (type, numTones, steps, 1);
        juce::Path walk;
        for (int s = 0; s < (int) idx.size(); ++s)
        {
            const auto p = pos (s, idx[(size_t) s]);
            if (s == 0) walk.startNewSubPath (p); else walk.lineTo (p);
        }
        g.setColour (col.withAlpha (0.45f));
        g.strokePath (walk, juce::PathStrokeType (1.0f));
        g.setColour (col);
        for (int s = 0; s < (int) idx.size(); ++s)
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (pos (s, idx[(size_t) s])));
    }

private:
    Splish::ArpType type = Splish::ArpType::Up;
    int numTones = 3;
    bool on = false;
};

//==============================================================================
// Undo / redo icon: a curved arrow, mirrored for redo.
class ArrowButton : public juce::Button
{
public:
    ArrowButton (bool isRedo, const juce::String& hint) : juce::Button (isRedo ? "Redo" : "Undo"), redo (isRedo)
    {
        setTooltip (hint);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (4.0f);
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        const auto c = ! isEnabled() ? textDim.withAlpha (0.35f)
                                     : (down ? orange.darker (0.3f) : (over ? orange.brighter (0.25f) : SplishTheme::text));

        // arc from the right, over the top, ending in an arrow head on the left
        juce::Path arc;
        const auto centre = r.getCentre().translated (0.0f, s * 0.12f);
        const float rad = s * 0.34f;
        arc.addCentredArc (centre.x, centre.y, rad, rad, 0.0f,
                           juce::MathConstants<float>::pi * 0.55f, -juce::MathConstants<float>::pi * 0.5f, true);
        const auto tip = juce::Point<float> (centre.x - rad, centre.y);
        juce::Path head;
        head.addTriangle (tip.translated (-s * 0.17f, -s * 0.02f), tip.translated (s * 0.17f, -s * 0.02f), tip.translated (0.0f, s * 0.2f));

        if (redo)
        {
            const auto flip = juce::AffineTransform::scale (-1.0f, 1.0f, r.getCentreX(), r.getCentreY());
            arc.applyTransform (flip);
            head.applyTransform (flip);
        }
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillPath (head);
    }

private:
    bool redo;
};

//==============================================================================
// Hint bar: one line of help for whatever is under the mouse.
class HintBar : public juce::Component
{
public:
    void setHint (const juce::String& h)
    {
        if (h != hint) { hint = h; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        if (hint.isEmpty()) return;
        g.setColour (text.withAlpha (0.92f));
        g.setFont (font (13.5f, false));
        g.drawFittedText (hint, getLocalBounds().reduced (4, 0), juce::Justification::centredRight, 1);
    }

private:
    juce::String hint;
};

//==============================================================================
// Preset picker: a button showing the preset name. Clicking it opens a list
// that scrolls: "Default preset" first, then the presets (white), then an
// orange divider and two orange text actions: "Set current as default" and
// "Select preset folder...".
class PresetPicker : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    PresetPicker() { setTooltip ("Pick a preset. \"Default preset\" is what new instances start with"); }

    static juce::String defaultName() { return "Default preset"; }

    std::function<juce::StringArray()> getNames;
    std::function<void (const juce::String&)> onPick;   // defaultName() for the default
    std::function<void()> onSetDefault;
    std::function<void()> onSelectFolder;

    void setText (const juce::String& t) { name = t; repaint(); }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOver() ? panelHi.brighter (0.06f) : panelHi);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (popup != nullptr ? orange : line);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (name.isEmpty() ? textDim : text);
        g.setFont (font (15.0f, true));
        g.drawFittedText (name.isEmpty() ? juce::String ("Presets") : name, getLocalBounds().reduced (8, 0).withTrimmedRight (14),
                          juce::Justification::centredLeft, 1);
        juce::Path tri;
        const float cx = (float) getWidth() - 12.0f, cy = (float) getHeight() * 0.5f;
        tri.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (textDim);
        g.fillPath (tri);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (popup != nullptr) { close(); return; }
        open();
    }

    bool isOpen() const { return popup != nullptr; }
    bool popupContains (juce::Component* c) const
    {
        return popup != nullptr && c != nullptr && (c == popup.get() || popup->isParentOf (c));
    }

    void close()
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PresetPicker> (this)]
        {
            if (sp != nullptr) { sp->popup.reset(); sp->repaint(); }
        });
        if (popup != nullptr) popup->setVisible (false);
    }

private:
    // orange text that acts like a button, no frame
    class TextAction : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit TextAction (juce::String t) : label (std::move (t)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void()> onClick;
        void paint (juce::Graphics& g) override
        {
            using namespace SplishTheme;
            if (isMouseOver()) { g.setColour (orange.withAlpha (0.12f)); g.fillRect (getLocalBounds()); }
            g.setColour (isMouseOver() ? orange.brighter (0.2f) : orange);
            g.setFont (font (14.0f, true));
            g.drawText (label, getLocalBounds().withTrimmedLeft (10), juce::Justification::centredLeft);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }
    private:
        juce::String label;
    };

    class Popup : public juce::Component, private juce::ListBoxModel
    {
    public:
        Popup (PresetPicker& o, juce::StringArray n) : owner (o), names (std::move (n))
        {
            names.insert (0, defaultName());
            setWantsKeyboardFocus (false);
            list.setModel (this);
            list.setRowHeight (24);
            list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
            list.setOutlineThickness (0);
            addAndMakeVisible (list);
            for (auto* a : { &setDefault, &selectFolder })
                addAndMakeVisible (*a);
            setDefault.onClick = [this] { if (owner.onSetDefault) owner.onSetDefault(); owner.close(); };
            setDefault.setTooltip ("Save the current settings as the Default preset, which new instances start with");
            selectFolder.onClick = [this] { owner.close(); if (owner.onSelectFolder) owner.onSelectFolder(); };
            selectFolder.setTooltip ("Choose the folder your presets are saved in and loaded from");
            setAlwaysOnTop (true);
        }

        int getNumRows() override { return names.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            using namespace SplishTheme;
            if (selected) { g.setColour (panelHi.brighter (0.1f)); g.fillRect (0, 0, w, h); }
            g.setFont (font (14.0f, true));
            g.setColour (names[row] == owner.name ? orange : text);
            g.drawText (names[row], 10, 0, w - 14, h, juce::Justification::centredLeft);
            if (row == 0 && names.size() > 1)
            {
                g.setColour (line);
                g.drawHorizontalLine (h - 1, 6.0f, (float) w - 6.0f);
            }
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            const auto n = names[row];
            owner.name = n;
            if (owner.onPick) owner.onPick (n);
            owner.close();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace SplishTheme;
            auto r = getLocalBounds().toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (orange.withAlpha (0.8f));
            g.drawHorizontalLine (footerTop(), 6.0f, (float) getWidth() - 6.0f);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        }

        static constexpr int kFooter = 2 * 26 + 6;
        int footerTop() const { return getHeight() - kFooter; }
        void resized() override
        {
            auto r = getLocalBounds().reduced (1);
            auto f = r.removeFromBottom (kFooter - 1).withTrimmedTop (3);
            setDefault.setBounds (f.removeFromTop (26));
            selectFolder.setBounds (f.removeFromTop (26));
            list.setBounds (r.withTrimmedBottom (1));
        }

    private:
        PresetPicker& owner;
        juce::StringArray names;
        juce::ListBox list;
        TextAction setDefault { "Set current as default" }, selectFolder { "Select preset folder..." };
    };

    void open()
    {
        auto* top = getTopLevelComponent();
        if (top == nullptr || top == this) return;
        const auto names = getNames ? getNames() : juce::StringArray();
        popup = std::make_unique<Popup> (*this, names);
        const int rows = juce::jlimit (1, 12, names.size() + 1);
        const auto me = top->getLocalArea (this, getLocalBounds());
        popup->setBounds (me.getX(), me.getBottom() + 2, juce::jmax (getWidth(), 240), rows * 24 + 2 + Popup::kFooter);
        top->addAndMakeVisible (*popup);
        repaint();
    }

    juce::String name;
    std::unique_ptr<Popup> popup;
};

//==============================================================================
// Settings cog.
class CogButton : public juce::Button
{
public:
    CogButton() : juce::Button ("Settings") { setTooltip ("Settings: visual style, max notes, key velocity, hints"); }
    void setFixedColour (juce::Colour c) { fixed = c; hasFixed = true; repaint(); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (5.0f);
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        const auto c = r.getCentre();
        const float outer = s * 0.5f, inner = s * 0.36f, hole = s * 0.15f;
        juce::Path gear;
        constexpr int teeth = 8;
        for (int i = 0; i < teeth * 4; ++i)
        {
            // tooth top, tooth top, root, root
            const float a = juce::MathConstants<float>::twoPi * (i - 1.5f) / (teeth * 4.0f);
            const float rad = (i % 4 < 2) ? outer : inner;
            const juce::Point<float> p (c.x + rad * std::sin (a), c.y - rad * std::cos (a));
            if (i == 0) gear.startNewSubPath (p); else gear.lineTo (p);
        }
        gear.closeSubPath();
        gear.addEllipse (c.x - hole, c.y - hole, hole * 2.0f, hole * 2.0f);
        gear.setUsingNonZeroWinding (false);
        if (hasFixed)
            g.setColour (down ? fixed.darker (0.3f) : (over || getToggleState() ? fixed.brighter (0.25f) : fixed));
        else
            g.setColour (getToggleState() || down ? orange : (over ? orange.brighter (0.2f) : SplishTheme::text));
        g.fillPath (gear);
    }

private:
    juce::Colour fixed;
    bool hasFixed = false;
};

//==============================================================================
// The settings panel: a floating panel under the cog, holding its own controls.
class SettingsPanel : public juce::Component
{
public:
    SettingsPanel() { setAlwaysOnTop (true); }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat();
        for (int i = 6; i > 0; --i)
        {
            g.setColour (shadow.withAlpha (0.05f * shadowAlpha));
            g.fillRoundedRectangle (r.reduced (6.0f).translated (shadowDir().x * (float) i, shadowDir().y * (float) i), 5.0f);
        }
        r = r.reduced (6.0f);
        g.setColour (panel);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (orange.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (text);
        g.setFont (font (14.0f, true));
        g.drawText (title, r.removeFromTop (30.0f).reduced (12.0f, 0.0f), juce::Justification::centredLeft);
        g.setColour (text.withAlpha (0.92f));
        g.setFont (font (13.5f, true));
        for (const auto& l : labels)
            g.drawText (l.first, l.second, juce::Justification::centredLeft);
    }

    std::vector<std::pair<juce::String, juce::Rectangle<int>>> labels;
    juce::String title { "SETTINGS" };
};

//==============================================================================
// Zoom-to-fit: orange frame with a diagonal double arrow.
class FitButton : public juce::Button
{
public:
    FitButton() : juce::Button ("Zoom to fit") { setTooltip ("Zoom out to show the whole clip and all notes"); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (panelHi.withAlpha (0.75f));
        g.fillRoundedRectangle (r, 3.0f);
        const auto c = down ? orange.darker (0.3f) : (over ? orange.brighter (0.25f) : orange);
        g.setColour (c);
        g.drawRoundedRectangle (r, 3.0f, 1.2f);
        auto a = r.reduced (r.getWidth() * 0.27f);
        juce::Path p;
        p.addArrow ({ a.getCentre(), a.getTopRight() }, 1.4f, 5.0f, 4.0f);
        p.addArrow ({ a.getCentre(), a.getBottomLeft() }, 1.4f, 5.0f, 4.0f);
        g.fillPath (p);
    }
};
