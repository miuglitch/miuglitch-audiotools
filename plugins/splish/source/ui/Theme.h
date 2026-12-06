#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// Splish colours: dark grey with orange highlights, blue as the complement,
// teal / purple / pink as extras. Everything is drawn as vectors.
//==============================================================================
namespace SplishTheme
{
    // The palette is switchable at runtime (Settings > Visual style), so these
    // are plain globals. applyStyle() sets them; then repaint everything.
    inline juce::Colour bg        { 0xff1c1d20 };
    inline juce::Colour panel     { 0xff181d20 };   // top bar + bottom panels: darker, hint of teal
    inline juce::Colour panelHi   { 0xff252b2f };
    inline juce::Colour line      { 0xff3a3d43 };
    inline juce::Colour gridMajor { 0xff44474e };
    inline juce::Colour gridMinor { 0xff2f3237 };
    inline juce::Colour text      { 0xfff2f4f5 };
    inline juce::Colour textDim   { 0xffb4b9be };
    inline juce::Colour fieldBg   { 0xff000000 };   // text being typed

    inline juce::Colour orange    { 0xffff8a1f };   // main accent
    inline juce::Colour blue      { 0xff3da5ff };
    inline juce::Colour teal      { 0xff2ec4b6 };
    inline juce::Colour purple    { 0xff9b5de5 };
    inline juce::Colour pink      { 0xfff15bb5 };
    inline juce::Colour white     { 0xffffffff };   // strongest contrast (dark ink on light styles)
    inline juce::Colour black     { 0xff000000 };   // text on lit buttons
    inline const juce::Colour red { 0xffff3434 };   // Retrigger Pitch, the same in every style
    inline juce::Colour shadow    { 0xff000000 };   // cast shadows (warm brown on Sand)
    inline float shadowAlpha = 1.0f;                // light styles use softer shadows

    inline juce::StringArray styleNames() { return { "Default", "Sand", "Airwolf", "Cave Diver Trauma" }; }

    inline void applyStyle (int style)
    {
        struct P { juce::uint32 bg, panel, panelHi, line, gridMajor, gridMinor, text, textDim, fieldBg,
                   orange, blue, teal, purple, pink, white, black; float shadow; };
        static const P styles[] =
        {
            // Default: dark grey, orange
            { 0xff1c1d20, 0xff181d20, 0xff252b2f, 0xff3a3d43, 0xff44474e, 0xff2f3237, 0xfff2f4f5, 0xffb4b9be, 0xff000000,
              0xffff8a1f, 0xff3da5ff, 0xff2ec4b6, 0xff9b5de5, 0xfff15bb5, 0xffffffff, 0xff000000, 1.0f },
            // Sand: light brown, burnt orange, dark ink
            { 0xffd8c7a8, 0xffc9b48f, 0xffe7d9bf, 0xffa58f6b, 0xffae9a77, 0xffc6b392, 0xff2a2017, 0xff6a5843, 0xfff3ead9,
              0xffc4561c, 0xff2d6d9c, 0xff23877a, 0xff76509a, 0xffb84469, 0xff21180f, 0xfff7efe0, 0.8f },
            // Airwolf: pure greyscale, laser red and cyan (hot pink as the extra)
            { 0xff0d0d0d, 0xff080808, 0xff1a1a1a, 0xff2e2e2e, 0xff353535, 0xff1c1c1c, 0xfff4f4f4, 0xffb0b0b0, 0xff030303,
              0xffff1a1a, 0xff00d9ff, 0xff36f5c4, 0xffb468ff, 0xffff2e88, 0xffffffff, 0xff0a0a0a, 1.0f },
            // Cave Diver Trauma: dark marine, bioluminescent green-cyan
            { 0xff071519, 0xff041014, 0xff0e252e, 0xff1d3c47, 0xff234552, 0xff102a33, 0xffe1f4f4, 0xff8cb1b6, 0xff020a0c,
              0xff2ff0c0, 0xff2f80ff, 0xff19a6b0, 0xff7462ff, 0xffff6f61, 0xffeafffb, 0xff031013, 1.0f },
        };
        const auto& p = styles[juce::jlimit (0, 3, style)];
        bg = juce::Colour (p.bg); panel = juce::Colour (p.panel); panelHi = juce::Colour (p.panelHi);
        line = juce::Colour (p.line); gridMajor = juce::Colour (p.gridMajor); gridMinor = juce::Colour (p.gridMinor);
        text = juce::Colour (p.text); textDim = juce::Colour (p.textDim); fieldBg = juce::Colour (p.fieldBg);
        orange = juce::Colour (p.orange); blue = juce::Colour (p.blue); teal = juce::Colour (p.teal);
        purple = juce::Colour (p.purple); pink = juce::Colour (p.pink); white = juce::Colour (p.white);
        black = juce::Colour (p.black); shadowAlpha = p.shadow;
        shadow = style == 1 ? juce::Colour (0xff3b2a14) : juce::Colour (0xff000000);
    }

    // Light comes from slightly left of centre, tilted 5 degrees: shadows fall
    // down and a little to the right.
    inline juce::Point<float> shadowDir() { return { 0.087f, 0.996f }; }

    // A soft shadow cast by a rounded rectangle onto what is behind it.
    inline void dropShadow (juce::Graphics& g, juce::Rectangle<float> r, float corner, float depth)
    {
        const int steps = juce::jmax (1, (int) depth);
        for (int i = 1; i <= steps; ++i)
        {
            const float t = (float) i;
            g.setColour (shadow.withAlpha (0.16f * shadowAlpha / (float) steps * (float) (steps - i + 1)));
            g.fillRoundedRectangle (r.translated (shadowDir().x * t, shadowDir().y * t).expanded (t * 0.35f), corner + t * 0.35f);
        }
    }

    // Makes an area look sunk into the panel: the top edge (and a little of
    // the left, the light is slightly left of centre) is in shadow, the
    // bottom edge catches a thin highlight.
    inline void drawRecess (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const float top = 12.0f, left = 5.0f;
        g.setGradientFill (juce::ColourGradient (shadow.withAlpha (0.42f * shadowAlpha), 0.0f, r.getY(),
                                                 shadow.withAlpha (0.0f), 0.0f, r.getY() + top, false));
        g.fillRect (r.withHeight (top));
        g.setGradientFill (juce::ColourGradient (shadow.withAlpha (0.22f * shadowAlpha), r.getX(), 0.0f,
                                                 shadow.withAlpha (0.0f), r.getX() + left, 0.0f, false));
        g.fillRect (r.withWidth (left));
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX(), r.getRight());
    }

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
            case 5:  return white;    // velocity
            case 6:  return blue.interpolatedWith (teal, 0.5f).brighter (0.3f);   // mod wheel
            default: return purple.interpolatedWith (pink, 0.5f).brighter (0.35f);   // pitch bend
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

        LookAndFeel() { refresh(); }

        // call after applyStyle()
        void refresh()
        {
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, orange);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, orange.withAlpha (0.25f));
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::TextEditor::backgroundColourId, fieldBg);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, orange.withAlpha (0.4f));
            setColour (juce::TextEditor::highlightedTextColourId, text);
            setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::ScrollBar::thumbColourId, textDim.withAlpha (0.5f));
            setColour (juce::TextEditor::outlineColourId, orange);
            setColour (juce::TextEditor::focusedOutlineColourId, orange);
            setColour (juce::CaretComponent::caretColourId, orange);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            // body leaves 1.5 px below for a faint cast shadow (down, slightly right)
            auto r = b.getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.5f).withTrimmedRight (0.5f);
            const bool on = b.getToggleState();
            const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
            if (! down)
            {
                g.setColour (shadow.withAlpha (0.35f * shadowAlpha));
                g.fillRoundedRectangle (r.translated (shadowDir().x * 1.6f, shadowDir().y * 1.6f), 3.0f);
            }
            else
                r = r.translated (0.3f, 1.0f);   // pressed: sits down into its shadow
            g.setColour (on ? accent : (over ? panelHi.brighter (0.08f) : panelHi));
            if (down) g.setColour (accent.withAlpha (0.6f));
            g.fillRoundedRectangle (r, 3.0f);
            // buttons with the "frame" property show their colour as a frame when off
            g.setColour (on || b.getProperties().contains ("frame") ? accent : line);
            g.drawRoundedRectangle (r, 3.0f, b.getProperties().contains ("frame") ? 1.4f : 1.0f);
            // top highlight: lit from above
            g.setColour (juce::Colours::white.withAlpha (on ? 0.22f : 0.05f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3.0f, r.getRight() - 3.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (font (juce::jmin (14.0f, b.getHeight() * 0.55f), true));
            g.setColour (b.getToggleState() ? (b.getProperties().contains ("darkText") ? juce::Colours::black : black) : text);
            // tabs with an enable light keep their text clear of it
            const int lightPad = (int) b.getProperties().getWithDefault ("lightPad", 0);
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedBottom (2).reduced (2).withTrimmedLeft (lightPad), juce::Justification::centred, 1, 0.75f);
        }

        // Knobs (Scan): recessed track, value arc in the slider's accent, pointer
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float a0, float a1, juce::Slider& s) override
        {
            const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
            r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));
            const auto c = r.getCentre();
            const float rad = r.getWidth() * 0.5f, ang = a0 + pos * (a1 - a0);
            g.setColour (shadow.withAlpha (0.5f * shadowAlpha));
            g.fillEllipse (r.translated (shadowDir().x, shadowDir().y));
            g.setColour (panelHi);
            g.fillEllipse (r.reduced (4.0f));
            juce::Path track, value;
            track.addCentredArc (c.x, c.y, rad - 1.5f, rad - 1.5f, 0.0f, a0, a1, true);
            value.addCentredArc (c.x, c.y, rad - 1.5f, rad - 1.5f, 0.0f, a0, ang, true);
            const juce::PathStrokeType st (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            g.setColour (fieldBg);
            g.strokePath (track, st);
            g.setColour (accent);
            g.strokePath (value, st);
            const juce::Point<float> tip (c.x + std::sin (ang) * (rad - 7.0f), c.y - std::cos (ang) * (rad - 7.0f));
            g.setColour (text);
            g.drawLine ({ c, tip }, 2.0f);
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
        juce::Font getPopupMenuFont() override { return font (14.5f, true); }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }
    };
}
