#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>
#include "Theme.h"

//==============================================================================
// Pop-up browser for chords and arp types: a scrolling 3-column grid, three
// rows visible. Each cell has the name on the left and a thumbnail on the
// right with a caption under it. Clicking a cell picks it and closes.
//==============================================================================
class BrowserPopup : public juce::Component
{
public:
    struct Item
    {
        juce::String name, caption;
        std::function<void (juce::Graphics&, juce::Rectangle<float>, juce::Colour)> thumbnail;
    };

    BrowserPopup (juce::String title, std::vector<Item> items, int selected, std::function<void (int)> onPick)
        : heading (std::move (title)), grid (*this, std::move (items), selected), pick (std::move (onPick))
    {
        setWantsKeyboardFocus (false);
        setAlwaysOnTop (true);
        view.setViewedComponent (&grid, false);
        view.setScrollBarsShown (true, false);
        view.setScrollBarThickness (6);
        addAndMakeVisible (view);
    }

    static constexpr int columns = 3, visibleRows = 3, headingH = 30;

    // Multi-select mode: clicks toggle a highlight instead of picking and closing.
    void setMultiSelect (std::vector<bool> marked, std::function<void (int, bool)> onToggle)
    {
        grid.multi = true;
        grid.marked = std::move (marked);
        grid.marked.resize (grid.items.size(), false);
        toggle = std::move (onToggle);
        grid.selected = -1;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat();
        // drop shadow down and slightly right (light from above, a bit left of centre)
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
        g.drawText (heading.toUpperCase(), r.removeFromTop ((float) headingH).reduced (12.0f, 0.0f), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6).withTrimmedTop (headingH).reduced (6, 0).withTrimmedBottom (6);
        view.setBounds (r);
        const int cellH = r.getHeight() / visibleRows;
        const int rows = ((int) grid.items.size() + columns - 1) / columns;
        grid.setBounds (0, 0, r.getWidth() - view.getScrollBarThickness() - 2, rows * cellH);
        grid.cellH = cellH;
        // start with the selected item in view
        if (grid.selected >= 0)
            view.setViewPosition (0, juce::jmax (0, (grid.selected / columns - 1) * cellH));
    }

private:
    struct Grid : public juce::Component
    {
        Grid (BrowserPopup& o, std::vector<Item> i, int sel) : owner (o), items (std::move (i)), selected (sel) {}

        juce::Rectangle<int> cell (int i) const
        {
            const int w = getWidth() / columns;
            return { (i % columns) * w, (i / columns) * cellH, w, cellH };
        }

        int indexAt (juce::Point<int> p) const
        {
            if (cellH <= 0) return -1;
            const int i = (p.y / cellH) * columns + p.x / juce::jmax (1, getWidth() / columns);
            return i >= 0 && i < (int) items.size() ? i : -1;
        }

        void paint (juce::Graphics& g) override
        {
            using namespace SplishTheme;
            for (int i = 0; i < (int) items.size(); ++i)
            {
                auto c = cell (i).toFloat().reduced (3.0f);
                const bool sel = i == selected || (multi && marked[(size_t) i]), over = i == hover;
                g.setColour (sel ? orange.withAlpha (0.16f) : (over ? panelHi.brighter (0.05f) : panelHi));
                g.fillRoundedRectangle (c, 3.0f);
                g.setColour (sel ? orange : line);
                g.drawRoundedRectangle (c.reduced (0.5f), 3.0f, 1.0f);

                auto inner = c.reduced (8.0f, 6.0f);
                auto thumbArea = inner.removeFromRight (inner.getWidth() * 0.56f);
                g.setColour (sel ? orange : text);
                g.setFont (font (14.0f, true));
                g.drawFittedText (items[(size_t) i].name, inner.toNearestInt(), juce::Justification::centredLeft, 2);

                auto captionArea = thumbArea.removeFromBottom (16.0f);
                if (items[(size_t) i].thumbnail)
                    items[(size_t) i].thumbnail (g, thumbArea.reduced (2.0f), sel || over ? orange : orange.withAlpha (0.75f));
                g.setColour (text.withAlpha (0.85f));
                g.setFont (font (11.5f, false));
                g.drawFittedText (items[(size_t) i].caption, captionArea.toNearestInt(), juce::Justification::centred, 1);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { hover = indexAt (e.getPosition()); repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.getPosition());
            if (i < 0 || ! e.mouseWasClicked())
                return;
            if (multi)
            {
                marked[(size_t) i] = ! marked[(size_t) i];
                if (owner.toggle) owner.toggle (i, marked[(size_t) i]);
                repaint();
                return;
            }
            if (owner.pick)
                owner.pick (i);   // the owner closes the browser
        }

        BrowserPopup& owner;
        std::vector<Item> items;
        int selected = -1, hover = -1, cellH = 60;
        bool multi = false;
        std::vector<bool> marked;
    };

    juce::String heading;
    juce::Viewport view;
    Grid grid;
    std::function<void (int)> pick;
    std::function<void (int, bool)> toggle;
};

//==============================================================================
// Combo-box look-alike that opens a BrowserPopup over the window.
class BrowserButton : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    std::function<std::vector<BrowserPopup::Item>()> makeItems;
    std::function<void (int)> onPick;
    juce::String title;
    // multi-select: highlight several, the browser stays open
    std::function<std::vector<bool>()> getMarked;
    std::function<void (int, bool)> onToggle;
    juce::Point<int> popupSize { 620, 330 };

    void setSelected (int index, const juce::String& shownText) { selected = index; shown = shownText; repaint(); }
    int getSelected() const { return selected; }

    bool isOpen() const { return popup != nullptr; }
    bool popupContains (juce::Component* c) const { return popup != nullptr && c != nullptr && (c == popup.get() || popup->isParentOf (c)); }

    void close()
    {
        if (popup == nullptr) return;
        popup->setVisible (false);
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<BrowserButton> (this)]
        {
            if (sp != nullptr) { sp->popup.reset(); sp->repaint(); }
        });
    }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOver() ? panelHi.brighter (0.06f) : panelHi);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (popup != nullptr ? orange : line);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (text);
        g.setFont (font (juce::jmin (14.0f, getHeight() * 0.55f), false));
        g.drawFittedText (shown, getLocalBounds().reduced (6, 1).withTrimmedRight (14), juce::Justification::centredLeft, 1);
        // grid icon: this opens a browser, not a list
        const float s = 2.2f, cx = (float) getWidth() - 13.0f, cy = getHeight() * 0.5f;
        g.setColour (orange);
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
                g.fillRect (cx + x * (s + 1.4f) - s * 0.5f, cy + y * (s + 1.4f) - s * 0.5f, s, s);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (popup != nullptr) { close(); return; }
        auto* top = getTopLevelComponent();
        if (top == nullptr || top == this || ! makeItems) return;
        popup = std::make_unique<BrowserPopup> (title, makeItems(), selected, [this] (int i)
        {
            if (onPick) onPick (i);
            close();
        });
        if (getMarked)
            popup->setMultiSelect (getMarked(), onToggle);
        const auto me = top->getLocalArea (this, getLocalBounds());
        auto r = juce::Rectangle<int> (popupSize.x, popupSize.y).withCentre (me.getCentre());
        r.setY (me.getY() - popupSize.y - 2);
        if (r.getY() < 0) r.setY (me.getBottom() + 2);
        r = r.constrainedWithin (top->getLocalBounds());
        popup->setBounds (r);
        top->addAndMakeVisible (*popup);
        repaint();
    }

private:
    int selected = 0;
    juce::String shown;
    std::unique_ptr<BrowserPopup> popup;
};
