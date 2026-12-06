#include "MidiExport.h"

namespace SplishMidi
{

juce::MidiFile toMidiFile (const Splish::Pattern& p, double bpm, double beatsPerBar)
{
    constexpr int ppq = 960;
    const double toBeats = p.clip.beats ? 1.0 : bpm / 60.0;
    auto ticks = [&] (double units) { return std::round (units * toBeats * ppq); };

    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jmax (1.0, bpm))), 0.0);
    const int num = juce::jlimit (1, 32, (int) std::round (beatsPerBar));
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (num, 4), 0.0);

    for (const auto& n : p.notes)
    {
        const double on = ticks (n.start);
        const double off = juce::jmax (on + 1.0, ticks (n.start + n.length));
        seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.velocity), on);
        seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), off);
    }
    // mod wheel curve as CC1, written where the value changes
    int last = -1;
    for (int i = 0; i < (int) p.modWheel.size(); ++i)
        if (const int v = p.modWheel[(size_t) i]; v != last)
        {
            seq.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), ticks (p.clip.length * i / (double) p.modWheel.size()));
            last = v;
        }

    // pitch bend curve, written where the value changes
    last = -1;
    for (int i = 0; i < (int) p.pitchBend.size(); ++i)
        if (const int v = p.pitchBend[(size_t) i]; v != last)
        {
            seq.addEvent (juce::MidiMessage::pitchWheel (1, v), ticks (p.clip.length * i / (double) p.pitchBend.size()));
            last = v;
        }

    seq.addEvent (juce::MidiMessage::endOfTrack(), ticks (p.clip.length));
    seq.sort();
    seq.updateMatchedPairs();

    juce::MidiFile f;
    f.setTicksPerQuarterNote (ppq);
    f.addTrack (seq);
    return f;
}

juce::File writeTempFile (const Splish::Pattern& p, double bpm, double beatsPerBar)
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Splish");
    dir.createDirectory();
    // keep the folder from growing forever
    for (const auto& old : dir.findChildFiles (juce::File::findFiles, false, "*.mid"))
        if (old.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::days (1))
            old.deleteFile();

    auto file = dir.getNonexistentChildFile ("Splish " + juce::Time::getCurrentTime().formatted ("%H%M%S"), ".mid", false);
    juce::FileOutputStream out (file);
    if (! out.openedOk())
        return {};
    toMidiFile (p, bpm, beatsPerBar).writeTo (out);
    out.flush();
    return file;
}

}
