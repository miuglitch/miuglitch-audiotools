#pragma once
#include <juce_graphics/juce_graphics.h>
#include <initializer_list>

//==============================================================================
// The Miu logo (assets/MiuLogo.svg, viewBox 0 0 1332 432) as a vector path,
// so it can be drawn in any colour at any size.
//==============================================================================
namespace MiuLogo
{
    inline constexpr float viewWidth = 1332.0f, viewHeight = 432.0f;

    inline juce::Path path()
    {
        static const std::initializer_list<std::initializer_list<float>> polys =
        {
        { 913.5f, 229.5f, 900.0f, 216.0f, 900.0f, 72.0f, 756.01f, 72.0f, 756.01f, 279.0f, 837.0f, 360.0f, 954.0f, 360.0f, 1066.5f, 247.5f, 1066.5f, 229.5f, 913.5f, 229.5f },
        { 1116.0f, 72.0f, 1116.0f, 216.0f, 1102.5f, 229.5f, 1095.75f, 236.25f, 990.0f, 342.0f, 990.0f, 360.0f, 1179.0f, 360.0f, 1260.0f, 279.0f, 1260.0f, 72.0f, 1116.0f, 72.0f },
        { 738.01f, 72.0f, 609.76f, 72.0f, 594.01f, 87.75f, 594.01f, 360.0f, 717.76f, 360.0f, 738.01f, 339.75f, 738.01f, 72.0f },
        { 576.01f, 180.0f, 576.01f, 72.0f, 432.01f, 72.0f, 324.01f, 180.0f, 216.01f, 72.0f, 72.01f, 72.0f, 72.01f, 180.0f, 252.01f, 360.0f, 396.01f, 360.0f, 576.01f, 180.0f },
        { 432.01f, 342.0f, 432.01f, 360.0f, 576.01f, 360.0f, 576.01f, 216.0f, 558.01f, 216.0f, 432.01f, 342.0f },
        { 90.01f, 216.0f, 72.01f, 216.0f, 72.01f, 360.0f, 216.01f, 360.0f, 216.01f, 342.0f, 90.01f, 216.0f },
        };
        juce::Path p;
        for (const auto& poly : polys)
        {
            const float* v = poly.begin();
            p.startNewSubPath (v[0], v[1]);
            for (size_t i = 2; i + 1 < poly.size(); i += 2)
                p.lineTo (v[i], v[i + 1]);
            p.closeSubPath();
        }
        return p;
    }

    // Draws the logo fitted into `area`, keeping its proportions; the
    // 72-unit margin of the SVG is cropped.
    inline void draw (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
    {
        auto p = path();
        p.applyTransform (p.getTransformToScaleToFit (area, true, juce::Justification::centredLeft));
        g.setColour (colour);
        g.fillPath (p);
    }
}
