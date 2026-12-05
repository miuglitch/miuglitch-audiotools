#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

//==============================================================================
// Semi-transparent black box that sits on top of the piano roll and holds
// a few fields (note range, note count).
class OverlayBox : public juce::Component
{
public:
    void paint (juce::Graphics& g) override
    {
        g.setColour (SplishTheme::black.withAlpha (0.5f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
    }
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
