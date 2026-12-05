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

//==============================================================================
// Orange-framed sketch of the current arp pattern: tones bottom to top, steps
// left to right, the way the pattern walks through them. Not interactive.
#include "seq/splish/splish.h"

class ArpPreview : public juce::Component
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

        auto a = r.reduced (6.0f, 5.0f);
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
