#include "Theme.h"
#include <BinaryData.h>

namespace SplishTheme
{
    juce::Typeface::Ptr uiTypeface (bool bold)
    {
        static auto regular = juce::Typeface::createSystemTypefaceFor (SplishAssets::BarlowSemiCondensedRegular_ttf,
                                                                       SplishAssets::BarlowSemiCondensedRegular_ttfSize);
        static auto semibold = juce::Typeface::createSystemTypefaceFor (SplishAssets::BarlowSemiCondensedSemiBold_ttf,
                                                                        SplishAssets::BarlowSemiCondensedSemiBold_ttfSize);
        return bold ? semibold : regular;
    }

    juce::Typeface::Ptr titleTypeface()
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (SplishAssets::RubikBubblesRegular_ttf,
                                                                 SplishAssets::RubikBubblesRegular_ttfSize);
        return t;
    }
}
