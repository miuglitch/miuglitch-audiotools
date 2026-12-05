#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "seq/splish/splish.h"

namespace SplishMidi
{
    // Builds a one-track MIDI file of the pattern. Free-time patterns are
    // converted to beats at `bpm`. The file ends at the clip length so a DAW
    // makes a clip of the right size.
    juce::MidiFile toMidiFile (const Splish::Pattern&, double bpm, double beatsPerBar);

    // Writes the pattern to a fresh .mid file in the temp folder for dragging.
    juce::File writeTempFile (const Splish::Pattern&, double bpm, double beatsPerBar);
}
