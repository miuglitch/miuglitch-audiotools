#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

//==============================================================================
// The horizontal view shared by the piano roll and the curve editor: which
// part of the clip is visible, and the adaptive grid for that zoom. Both
// editors read the same Timeline so their grids always match.
// Units are beats when synced and seconds when free.
//==============================================================================
struct Timeline
{
    double length = 16.0;
    bool beats = true;
    double beatsPerBar = 4.0;
    bool triplets = false;
    double bpm = 120.0;

    // Grid choice: 0 = adaptive, else a fixed division (see gridChoices()).
    int gridChoice = 0;

    static const juce::StringArray& gridChoices()
    {
        static const juce::StringArray c { "Grid: Auto", "1 Bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128",
                                           "1/2T", "1/4T", "1/8T", "1/16T", "1/32T" };
        return c;
    }

    // Fixed grid step in units, or 0 for adaptive.
    double fixedStep() const
    {
        if (gridChoice <= 0 || gridChoice >= gridChoices().size())
            return 0.0;
        const auto name = gridChoices()[gridChoice];
        double b;
        if (name == "1 Bar")
            b = beatsPerBar;
        else
            b = 4.0 / name.fromFirstOccurrenceOf ("/", false, false).getIntValue();
        if (name.endsWithChar ('T'))
            b *= 2.0 / 3.0;
        return beats ? b : b * 60.0 / std::max (1.0, bpm);
    }

    double viewStart = 0.0, viewEnd = 16.0;

    std::vector<std::function<void()>> listeners;
    void changed() { for (auto& l : listeners) l(); }

    // Returns true when the clip length changed (and the view was refitted).
    bool setClip (double newLength, bool isBeats, double bpb, bool trip)
    {
        const bool lengthChanged = std::abs (newLength - length) > 1e-12 || isBeats != beats;
        length = std::max (newLength, 1e-9);
        beats = isBeats;
        beatsPerBar = bpb;
        triplets = trip;
        if (lengthChanged)
            fit();
        else
            changed();
        return lengthChanged;
    }

    void fit() { setView (0.0, length); }

    double minWidth() const { return length * 1e-5; }

    void setView (double s, double e)
    {
        double w = std::clamp (e - s, minWidth(), length);
        s = std::clamp (s, 0.0, length - w);
        viewStart = s;
        viewEnd = s + w;
        changed();
    }

    void zoomAround (double anchor, double factor)
    {
        const double w = viewEnd - viewStart;
        const double nw = std::clamp (w * factor, minWidth(), length);
        const double f = w > 0 ? (anchor - viewStart) / w : 0.0;
        setView (anchor - f * nw, anchor - f * nw + nw);
    }

    void scrollBy (double units) { setView (viewStart + units, viewEnd + units); }

    double toX (double u, float width) const { return (u - viewStart) / (viewEnd - viewStart) * width; }
    double toU (float x, float width) const { return viewStart + x / width * (viewEnd - viewStart); }

    //==========================================================================
    struct Grid { double minor, major; };

    Grid grid (float widthPx, float minPx = 9.0f) const
    {
        if (const double f = fixedStep(); f > 0.0)
        {
            double major = beats ? std::max (beatsPerBar, f) : f * 4.0;
            const double unitsPerPx = (viewEnd - viewStart) / std::max (1.0f, widthPx);
            while (major / unitsPerPx < minPx * 4)
                major *= 2.0;
            return { f, major };
        }
        std::vector<double> steps;
        if (beats)
        {
            const double f = triplets ? 2.0 / 3.0 : 1.0;
            for (int k = 10; k >= 0; --k)
                steps.push_back (std::ldexp (1.0, -k) * f);         // 1/1024 beat .. 1 beat
            if (f != 1.0)
                steps.push_back (1.0);
            for (int b : { 1, 2, 4, 8, 16, 32, 64, 128 })
                steps.push_back (b * beatsPerBar);
        }
        else
        {
            for (int e = -5; e <= 3; ++e)
                for (double m : { 1.0, 2.0, 5.0 })
                    steps.push_back (m * std::pow (10.0, e));
        }
        std::sort (steps.begin(), steps.end());

        const double unitsPerPx = (viewEnd - viewStart) / std::max (1.0f, widthPx);
        double minor = steps.back();
        for (double s : steps)
            if (s / unitsPerPx >= minPx) { minor = s; break; }

        double major = minor * 4.0;
        for (double s : steps)
            if (s >= minor * 3.99 && s / unitsPerPx >= minPx * 5) { major = s; break; }
        if (beats && minor < beatsPerBar && major > beatsPerBar && beatsPerBar / unitsPerPx >= minPx * 4)
            major = beatsPerBar;
        return { minor, major };
    }

    juce::String label (double u) const
    {
        if (beats)
        {
            const int bar = (int) std::floor (u / beatsPerBar + 1e-9);
            const double inBar = u - bar * beatsPerBar;
            if (inBar < 1e-9)
                return juce::String (bar + 1);
            const int beat = (int) std::floor (inBar + 1e-9);
            const double sub = inBar - beat;
            juce::String s = juce::String (bar + 1) + "." + juce::String (beat + 1);
            if (sub > 1e-9)
                s << "." << juce::String ((int) std::round (sub * 16.0) + 1);
            return s;
        }
        auto trim = [] (double v)
        {
            auto t = juce::String (v, 3);
            while (t.contains (".") && (t.endsWithChar ('0') || t.endsWithChar ('.')))
                t = t.dropLastCharacters (1);
            return t;
        };
        if (std::abs (u) < 1e-9)
            return "0";
        if (u >= 1.0 - 1e-9)
            return trim (u) + "s";
        return trim (u * 1000.0) + "ms";
    }
};
