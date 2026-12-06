#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// Drawn mouse cursors for the step editor: a closed (grabbing) hand and the
// two trim brackets (make them once, e.g. as members). Drawn at 2x so they stay sharp on high-DPI screens; the
// open hand is the system's own DraggingHandCursor.
//==============================================================================
namespace SplishCursors
{
    inline juce::MouseCursor make (std::function<void (juce::Graphics&)> draw, juce::Point<int> hotSpot)
    {
        juce::Image img (juce::Image::ARGB, 64, 64, true);
        {
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            draw (g);
        }
        return juce::MouseCursor (juce::ScaledImage (img, 2.0), hotSpot);
    }

    inline void outlineFill (juce::Graphics& g, const juce::Path& p)
    {
        g.setColour (juce::Colours::black);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white);
        g.fillPath (p);
    }

    // a fist seen from the back: palm with four knuckles on top
    inline juce::MouseCursor grabbing()
    {
        return make ([] (juce::Graphics& g)
        {
            juce::Path p;
            p.addRoundedRectangle (8.0f, 12.0f, 16.0f, 13.0f, 4.0f);
            for (int i = 0; i < 4; ++i)
                p.addRoundedRectangle (8.0f + i * 4.0f, 9.0f, 4.0f, 7.0f, 2.0f);
            p.addRoundedRectangle (5.0f, 14.0f, 5.0f, 7.0f, 2.5f);   // thumb
            outlineFill (g, p);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            for (int i = 1; i < 4; ++i)
                g.drawLine (8.0f + i * 4.0f, 10.5f, 8.0f + i * 4.0f, 15.0f, 0.8f);
        }, { 16, 16 });
    }

    // trim bracket: "[" (left end) or "]" (right end) with an outward arrow
    inline juce::MouseCursor bracket (bool left)
    {
        return make ([left] (juce::Graphics& g)
        {
            juce::Path p;
            const float x = left ? 15.0f : 13.0f, dir = left ? 1.0f : -1.0f;
            // the bracket
            p.addRectangle (juce::jmin (x, x + dir * 6.0f), 6.0f, 6.0f, 3.0f);
            p.addRectangle (left ? x : x - 3.0f, 6.0f, 3.0f, 20.0f);
            p.addRectangle (juce::jmin (x, x + dir * 6.0f), 23.0f, 6.0f, 3.0f);
            // arrow pointing out of the step
            const float ax = left ? x - 2.0f : x + 2.0f, tip = ax - dir * 9.0f;
            p.addRectangle (juce::jmin (ax, tip + dir * 4.0f), 14.5f, std::abs (ax - (tip + dir * 4.0f)), 3.0f);
            p.addTriangle (tip, 16.0f, tip + dir * 5.0f, 11.5f, tip + dir * 5.0f, 20.5f);
            outlineFill (g, p);
        }, { left ? 15 : 13, 16 });
    }
}
