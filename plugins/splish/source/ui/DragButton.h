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
        if (isMouseOverOrDragging())
        {
            g.setColour (orange.withAlpha (isMouseButtonDown() ? 0.25f : 0.12f));
            g.fillRoundedRectangle (r, 5.0f);
        }
        g.setColour (orange);
        g.drawRoundedRectangle (r, 5.0f, 1.6f);

        // grip dots
        const float gx = r.getX() + 12.0f, cy = r.getCentreY();
        for (int i = -1; i <= 1; ++i)
            for (int j = 0; j < 2; ++j)
                g.fillEllipse (gx + j * 5.0f - 1.5f, cy + i * 5.0f - 1.5f, 3.0f, 3.0f);

        g.setFont (font (juce::jmin (17.0f, r.getHeight() * 0.5f), true));
        g.drawText ("DRAG MIDI", r.withTrimmedLeft (18.0f), juce::Justification::centred);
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
