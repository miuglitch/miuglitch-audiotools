#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

//==============================================================================
// Big bright "DRAG MIDI" handle: press and drag it onto a track to drop the
// generated clip there.
//==============================================================================
class DragButton : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    std::function<void()> onDragOut;

    DragButton()
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setRepaintsOnMouseActivity (true);
        setTooltip ("Drag onto a MIDI track to drop the clip");
    }

    void paint (juce::Graphics& g) override
    {
        using namespace SplishTheme;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        juce::ColourGradient grad (pink, r.getX(), r.getY(), orange, r.getRight(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, 6.0f);
        if (isMouseOverOrDragging())
        {
            g.setColour (white.withAlpha (isMouseButtonDown() ? 0.25f : 0.12f));
            g.fillRoundedRectangle (r, 6.0f);
        }

        // grip dots
        g.setColour (black.withAlpha (0.55f));
        const float gx = r.getX() + 14.0f, cy = r.getCentreY();
        for (int i = -1; i <= 1; ++i)
            for (int j = 0; j < 2; ++j)
                g.fillEllipse (gx + j * 6.0f - 2.0f, cy + i * 6.0f - 2.0f, 4.0f, 4.0f);

        g.setColour (black);
        g.setFont (font (juce::jmin (20.0f, r.getHeight() * 0.5f), true));
        g.drawText ("DRAG MIDI", r.withTrimmedLeft (22.0f), juce::Justification::centred);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! fired && e.getDistanceFromDragStart() > 4)
        {
            fired = true;
            if (onDragOut) onDragOut();
        }
    }
    void mouseDown (const juce::MouseEvent&) override { fired = false; }

private:
    bool fired = false;
};
