#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// Splish colours: dark grey with orange highlights, blue as the complement,
// teal / purple / pink as extras. Everything is drawn as vectors.
//==============================================================================
namespace SplishTheme
{
    inline const juce::Colour bg        { 0xff1c1d20 };
    inline const juce::Colour panel     { 0xff181d20 };   // top bar + bottom panels: darker, hint of teal
    inline const juce::Colour panelHi   { 0xff252b2f };
    inline const juce::Colour line      { 0xff3a3d43 };
    inline const juce::Colour gridMajor { 0xff44474e };
    inline const juce::Colour gridMinor { 0xff2f3237 };
    inline const juce::Colour text      { 0xfff2f4f5 };
    inline const juce::Colour textDim   { 0xffb4b9be };

    inline const juce::Colour orange    { 0xffff8a1f };
    inline const juce::Colour blue      { 0xff3da5ff };
    inline const juce::Colour teal      { 0xff2ec4b6 };
    inline const juce::Colour purple    { 0xff9b5de5 };
    inline const juce::Colour pink      { 0xfff15bb5 };
    inline const juce::Colour white     { 0xffffffff };
    inline const juce::Colour black     { 0xff000000 };

    // one colour per curve tab, in Splish::CurveId order
    inline juce::Colour curveColour (int id)
    {
        switch (id)
        {
            case 0:  return orange;   // distribution
            case 1:  return blue;     // note length
            case 2:  return teal;     // pitch
            case 3:  return purple;   // scatter
            case 4:  return pink;     // arp amount
            default: return white;    // velocity
        }
    }

    // Interface: Barlow Semi Condensed (readable at small sizes, compact).
    // Title: Rubik Bubbles. Both embedded, SIL Open Font License.
    juce::Typeface::Ptr uiTypeface (bool bold);
    juce::Typeface::Ptr titleTypeface();

    inline juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (uiTypeface (bold)).withHeight (h * 1.08f));
    }

    inline juce::Font titleFont (float h)
    {
        return juce::Font (juce::FontOptions (titleTypeface()).withHeight (h));
    }

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            return uiTypeface (f.isBold());
        }

        LookAndFeel()
        {
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, orange);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, orange.withAlpha (0.25f));
            setColour (juce::PopupMenu::highlightedTextColourId, white);
            setColour (juce::TextEditor::backgroundColourId, black);
            setColour (juce::TextEditor::textColourId, white);
            setColour (juce::TextEditor::highlightColourId, orange.withAlpha (0.4f));
            setColour (juce::TextEditor::outlineColourId, orange);
            setColour (juce::TextEditor::focusedOutlineColourId, orange);
            setColour (juce::CaretComponent::caretColourId, orange);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
            g.setColour (on ? accent : (over ? panelHi.brighter (0.08f) : panelHi));
            if (down) g.setColour (accent.withAlpha (0.6f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (on ? accent : line);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (font (juce::jmin (14.0f, b.getHeight() * 0.55f), true));
            g.setColour (b.getToggleState() ? black : text);
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (2), juce::Justification::centred, 1);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (panelHi.withMultipliedAlpha (box.findColour (juce::ComboBox::backgroundColourId).getFloatAlpha()));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (box.hasKeyboardFocus (false) ? orange : line);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            juce::Path arrow;
            const float cx = (float) w - 12.0f, cy = h * 0.5f;
            arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
            g.setColour (orange);
            g.fillPath (arrow);
        }

        juce::Font getComboBoxFont (juce::ComboBox& b) override { return font (juce::jmin (14.0f, b.getHeight() * 0.55f)); }
        juce::Font getPopupMenuFont() override { return font (14.0f); }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }
    };
}
