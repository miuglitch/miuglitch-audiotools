#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace Splish;

namespace
{
    const juce::Identifier kCurvesTag ("Curves");
    const juce::Identifier kCurveTag ("Curve");
    const juce::Identifier kIdAttr ("id");
    const juce::Identifier kNodesAttr ("nodes");
    const juce::Identifier kOverlayProp ("overlayOpacity");
    const juce::Identifier kLaneOverlayProp ("laneOverlayOpacity");
    const juce::Identifier kGridProp ("grid");
    const juce::Identifier kCurveGridXProp ("curveGridX");
    const juce::Identifier kCurveGridYProp ("curveGridY");
    const juce::Identifier kCurveSnapProp ("curveSnap");
    const juce::Identifier kSmoothAttr ("smooth");
    const juce::Identifier kVersionProp ("stateVersion");
    constexpr int kStateVersion = 2;   // 2: note length curve 0..100%, velocity curve = velocity

    juce::String curveToString (const Curve& c)
    {
        juce::StringArray parts;
        for (const auto& n : c.nodes)
            parts.add (juce::String (n.x, 9) + "," + juce::String (n.y, 9) + "," + juce::String (n.bend, 6));
        return parts.joinIntoString (";");
    }

    Curve curveFromString (const juce::String& s, const Curve& fallback)
    {
        Curve c;
        for (const auto& part : juce::StringArray::fromTokens (s, ";", ""))
        {
            auto v = juce::StringArray::fromTokens (part, ",", "");
            if (v.size() >= 2)
                c.nodes.push_back ({ v[0].getDoubleValue(), v[1].getDoubleValue(), v.size() > 2 ? v[2].getDoubleValue() : 0.0 });
        }
        if (c.nodes.size() < 2)
            return fallback;
        c.sanitise();
        return c;
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SplishAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    auto choice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    {
        p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };
    auto integer = [&] (const juce::String& id, const juce::String& name, int lo, int hi, int def)
    {
        p.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def));
    };
    auto toggle = [&] (const juce::String& id, const juce::String& name, bool def)
    {
        p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };

    const SplishParams d;

    juce::StringArray lengths;
    for (const auto& l : syncLengths()) lengths.add (l.name);
    juce::StringArray scales;
    for (int i = 0; i < numScales(); ++i) scales.add (scaleName (i));
    juce::StringArray chords;
    for (int i = 0; i < numChords(); ++i) chords.add (chord (i).name);
    juce::StringArray arps;
    for (int i = 0; i < (int) ArpType::NumTypes; ++i) arps.add (arpTypeName ((ArpType) i));

    choice (SplishID::LengthMode, "Length Mode", { "Sync", "Time" }, 0);
    choice (SplishID::SyncLength, "Length", lengths, d.syncLengthIndex);

    juce::NormalisableRange<float> msRange (1.0f, 600000.0f);
    msRange.setSkewForCentre (2000.0f);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::TimeLength, 1 }, "Length (ms)",
                                                              msRange, (float) d.timeLengthMs,
                                                              juce::AudioParameterFloatAttributes().withLabel ("ms")));

    integer (SplishID::NoteCount, "Notes", 1, kMaxNotes, d.noteCount);
    integer (SplishID::MaxNotes, "Max Notes", 1, kMaxNotes, d.maxNotes);
    toggle (SplishID::Triplets, "Triplets", d.triplets);
    toggle (SplishID::Dotted, "Dotted", d.dotted);

    integer (SplishID::Root, "Root", 0, 127, d.rootNote);
    toggle (SplishID::ScaleOn, "Scale On", d.scaleEnabled);
    choice (SplishID::Scale, "Scale", scales, d.scaleIndex);

    choice (SplishID::ScatterDir, "Scatter Direction", { "Up", "Down", "Bipolar" }, (int) d.scatterDir);
    integer (SplishID::ScatterAmount, "Scatter Range", 0, 48, d.scatterAmount);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::ScatterChance, 1 }, "Scatter Amount",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                              (float) d.scatterChance * 100.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));

    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::Legato, 1 }, "Legato Extend",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                              (float) d.legatoExtend * 100.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));
    choice (SplishID::VelocityDir, "Velocity Scatter Direction", { "Up", "Down", "Bipolar" }, (int) d.velocityDir);
    integer (SplishID::VelocityAmount, "Velocity Scatter Amount", 0, 126, d.velocityAmount);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::VelocityChance, 1 }, "Velocity Scatter Chance",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                              (float) d.velocityChance * 100.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));

    toggle (SplishID::ArpOn, "Arp On", d.arpEnabled);
    toggle (SplishID::ChordsOn, "Chord On", d.chordsEnabled);
    toggle (SplishID::LockChords, "Lock Chords", d.lockChords);
    choice (SplishID::Chord, "Chord", chords, d.chordIndex);
    integer (SplishID::Octaves, "Octave Steps", 1, 4, d.octaveSteps);
    choice (SplishID::ArpType, "Arp Type", arps, (int) d.arpType);

    integer (SplishID::Seed, "Seed", 1, 999999, (int) d.seed);
    toggle (SplishID::SynthOn, "Preview Synth", true);
    choice (SplishID::SynthVoice, "Preview Synth Sound", synthVoiceNames(), 0);

    integer (SplishID::NoteMin, "Lowest Note", 0, 127, d.noteMin);
    integer (SplishID::NoteMax, "Highest Note", 0, 127, d.noteMax);

    // On follows the key by scale steps with a scale on, by semitones without
    choice (SplishID::KeyFollow, "Key Follow", { "Off", "On" }, 0);
    toggle (SplishID::Retrigger, "Retrigger", false);   // off = Latch
    toggle (SplishID::Hold, "Hold", false);
    toggle (SplishID::KeyVelocity, "Key Velocity", false);

    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::DistScatter, 1 }, "Distribution Scatter",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::Shuffle, 1 }, "Shuffle",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));
    choice (SplishID::ShuffleDiv, "Shuffle Resolution", { "1/2", "1/4", "1/8", "1/16", "1/32" }, 3);
    toggle (SplishID::LengthManual, "Manual Scan", false);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::Scan, 1 }, "Scan",
                                                              juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 0.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("%")));
    toggle (SplishID::RetrigOn, "Retrigger Pitch", false);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::RetrigPulse, 1 }, "Retrigger Hit Length",
                                                              juce::NormalisableRange<float> (0.1f, 50.0f, 0.01f, 0.4f), 1.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("ms")));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::RetrigMaxHz, 1 }, "Retrigger Max Rate",
                                                              juce::NormalisableRange<float> (50.0f, 8000.0f, 1.0f, 0.4f), 2000.0f,
                                                              juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    return { p.begin(), p.end() };
}

SplishAudioProcessor::SplishAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Splish generator"),
      apvts (*this, nullptr, "SplishState", createParameterLayout())
{
    auto get = [this] (const juce::String& id)
    {
        apvts.addParameterListener (id, this);
        return apvts.getRawParameterValue (id);
    };
    raw = { get (SplishID::LengthMode), get (SplishID::SyncLength), get (SplishID::TimeLength),
            get (SplishID::NoteCount), get (SplishID::Triplets), get (SplishID::Dotted),
            get (SplishID::MaxNotes), get (SplishID::Root), get (SplishID::ScaleOn),
            get (SplishID::Scale), get (SplishID::ScatterDir), get (SplishID::ScatterAmount),
            get (SplishID::ScatterChance), get (SplishID::ArpOn), get (SplishID::Chord),
            get (SplishID::Octaves), get (SplishID::ArpType), get (SplishID::Seed),
            get (SplishID::Legato), get (SplishID::VelocityDir), get (SplishID::VelocityAmount),
            get (SplishID::VelocityChance), get (SplishID::SynthOn), get (SplishID::SynthVoice),
            get (SplishID::NoteMin), get (SplishID::NoteMax), get (SplishID::KeyFollow),
            get (SplishID::Retrigger), get (SplishID::Hold), get (SplishID::KeyVelocity),
            get (SplishID::DistScatter), get (SplishID::RetrigOn), get (SplishID::RetrigPulse), get (SplishID::RetrigMaxHz),
            get (SplishID::Shuffle), get (SplishID::ShuffleDiv), get (SplishID::ChordsOn), get (SplishID::LockChords),
            get (SplishID::LengthManual), get (SplishID::Scan) };
    retrigVoices.reserve (512);
    hits.reserve (1100);

    noteEnd.fill (-1);
    getStateInformation (factoryState);
    if (defaultPresetFile().existsAsFile())
        loadPreset (defaultPresetFile());
    startThread (juce::Thread::Priority::low);
}

SplishAudioProcessor::~SplishAudioProcessor()
{
    stopThread (2000);
}

bool SplishAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
SplishParams SplishAudioProcessor::snapshotParams() const
{
    SplishParams p;
    p.lengthMode      = raw.lengthMode->load() > 0.5f ? LengthMode::Time : LengthMode::Sync;
    p.syncLengthIndex = (int) raw.syncLength->load();
    p.timeLengthMs    = raw.timeLength->load();
    p.noteCount       = (int) raw.noteCount->load();
    p.triplets        = raw.triplets->load() > 0.5f;
    p.dotted          = raw.dotted->load() > 0.5f;
    p.maxNotes        = (int) raw.maxNotes->load();
    p.rootNote        = (int) raw.root->load();
    p.scaleEnabled    = raw.scaleOn->load() > 0.5f;
    p.scaleIndex      = (int) raw.scale->load();
    p.scatterDir      = (ScatterDir) (int) raw.scatterDir->load();
    p.scatterAmount   = (int) raw.scatterAmount->load();
    p.scatterChance   = raw.scatterChance->load() / 100.0;
    p.arpEnabled      = raw.arpOn->load() > 0.5f;
    p.chordsEnabled   = raw.chordsOn->load() > 0.5f;
    p.lockChords      = raw.lockChords->load() > 0.5f;
    p.chordIndex      = (int) raw.chord->load();
    p.octaveSteps     = (int) raw.octaves->load();
    p.arpType         = (ArpType) (int) raw.arpType->load();
    p.seed            = (std::uint32_t) raw.seed->load();
    p.legatoExtend    = raw.legato->load() / 100.0;
    p.velocityDir     = (ScatterDir) (int) raw.velocityDir->load();
    p.velocityAmount  = (int) raw.velocityAmount->load();
    p.velocityChance  = raw.velocityChance->load() / 100.0;
    p.noteMin         = (int) raw.noteMin->load();
    p.noteMax         = juce::jmax (p.noteMin, (int) raw.noteMax->load());
    p.distributionScatter = raw.distScatter->load() / 100.0;
    p.shuffle = raw.shuffle->load() / 100.0;
    p.shuffleDivision = (int) raw.shuffleDiv->load();
    {
        const juce::ScopedLock sl (curveLock);
        p.curves = curves;
        p.chordLane = chordLane;
        p.arpLane = arpLane;
        for (int i = 0; i < NumCurves; ++i) p.curveOn[(size_t) i] = tabOn[(size_t) i];
        p.chordLaneOn = tabOn[(size_t) kChordTab];
        p.arpLaneOn = tabOn[(size_t) kArpTab];
    }
    return p;
}

HostInfo SplishAudioProcessor::getHostInfo() const
{
    return { hostBpm.load(), hostBeatsPerBar.load() };
}

Curve SplishAudioProcessor::getCurve (CurveId id) const
{
    const juce::ScopedLock sl (curveLock);
    return curves[(size_t) id];
}

void SplishAudioProcessor::setCurve (CurveId id, const Curve& c)
{
    {
        const juce::ScopedLock sl (curveLock);
        if (curves[(size_t) id] == c)
            return;
        curves[(size_t) id] = c;
    }
    markDirty();
}

StepLane SplishAudioProcessor::getLane (bool arp) const
{
    const juce::ScopedLock sl (curveLock);
    return arp ? arpLane : chordLane;
}

void SplishAudioProcessor::setLane (bool arp, const StepLane& l)
{
    {
        const juce::ScopedLock sl (curveLock);
        auto& lane = arp ? arpLane : chordLane;
        if (lane == l) return;
        lane = l;
    }
    markDirty();
}

bool SplishAudioProcessor::getTabOn (int tab) const
{
    const juce::ScopedLock sl (curveLock);
    return tab >= 0 && tab < kNumTabs && tabOn[(size_t) tab];
}

void SplishAudioProcessor::setTabOn (int tab, bool on)
{
    if (tab < 0 || tab >= kNumTabs) return;
    {
        const juce::ScopedLock sl (curveLock);
        if (tabOn[(size_t) tab] == on) return;
        tabOn[(size_t) tab] = on;
    }
    markDirty();
}

std::vector<int> SplishAudioProcessor::getPalette (bool arp) const
{
    std::vector<int> v;
    for (const auto& t : juce::StringArray::fromTokens (apvts.state.getProperty (arp ? "arpPalette" : "chordPalette").toString(), ",", ""))
        if (t.isNotEmpty()) v.push_back (t.getIntValue());
    if (v.empty())
        v = arp ? std::vector<int> { 0, 1, 2, 3 } : std::vector<int> { 6, 7, 16, 18 };   // Up..DownUp / Major, Minor, Maj7, Min7
    return v;
}

void SplishAudioProcessor::setPalette (bool arp, const std::vector<int>& v)
{
    juce::StringArray t;
    for (int i : v) t.add (juce::String (i));
    apvts.state.setProperty (arp ? "arpPalette" : "chordPalette", t.joinIntoString (","), nullptr);
}

std::shared_ptr<const Pattern> SplishAudioProcessor::getLatestPattern() const
{
    const juce::ScopedLock sl (latestLock);
    return latest;
}

void SplishAudioProcessor::randomiseSeed()
{
    if (auto* p = apvts.getParameter (SplishID::Seed))
    {
        const int seed = juce::Random::getSystemRandom().nextInt ({ 1, 1000000 });
        p->setValueNotifyingHost (p->convertTo0to1 ((float) seed));
    }
}

float SplishAudioProcessor::getOverlayOpacity() const
{
    return (float) apvts.state.getProperty (kOverlayProp, 0.35f);
}

void SplishAudioProcessor::setOverlayOpacity (float v)
{
    apvts.state.setProperty (kOverlayProp, juce::jlimit (0.0f, 1.0f, v), nullptr);
}

float SplishAudioProcessor::getLaneOverlayOpacity() const
{
    return (float) apvts.state.getProperty (kLaneOverlayProp, 0.15f);
}

void SplishAudioProcessor::setLaneOverlayOpacity (float v)
{
    apvts.state.setProperty (kLaneOverlayProp, juce::jlimit (0.0f, 1.0f, v), nullptr);
}

juce::File SplishAudioProcessor::splishFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("MIUGLITCH").getChildFile ("Splish");
}

juce::File SplishAudioProcessor::presetFolder()
{
    const auto chosen = getGlobalString ("presetFolder");
    if (chosen.isNotEmpty() && juce::File::isAbsolutePath (chosen) && juce::File (chosen).isDirectory())
        return juce::File (chosen);
    return splishFolder().getChildFile ("Presets");
}

void SplishAudioProcessor::setPresetFolder (const juce::File& f)
{
    setGlobalString ("presetFolder", f.getFullPathName());
}

void SplishAudioProcessor::loadDefaultPreset()
{
    if (defaultPresetFile().existsAsFile() && loadPreset (defaultPresetFile()))
        return;
    setStateInformation (factoryState.getData(), (int) factoryState.getSize());
}

void SplishAudioProcessor::resetDefaultToFactory()
{
    setStateInformation (factoryState.getData(), (int) factoryState.getSize());
    if (defaultPresetFile().existsAsFile())
        defaultPresetFile().copyFileTo (defaultPresetFile().withFileExtension ("splish.bak"));   // one undo, just in case
    savePreset (defaultPresetFile());
}

bool SplishAudioProcessor::savePreset (const juce::File& file)
{
    juce::MemoryBlock mb;
    getStateInformation (mb);
    auto xml = getXmlFromBinary (mb.getData(), (int) mb.getSize());
    if (xml == nullptr)
        return false;
    file.getParentDirectory().createDirectory();
    return xml->writeTo (file);
}

bool SplishAudioProcessor::loadPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return false;
    juce::MemoryBlock mb;
    copyXmlToBinary (*xml, mb);
    setStateInformation (mb.getData(), (int) mb.getSize());
    return true;
}

// Settings shared by every Splish instance (visual style), next to the presets.
static juce::PropertiesFile& globalSettings()
{
    static juce::PropertiesFile file (SplishAudioProcessor::splishFolder().getChildFile ("Settings.xml"),
                                      [] { juce::PropertiesFile::Options o; o.storageFormat = juce::PropertiesFile::storeAsXML; o.millisecondsBeforeSaving = 0; return o; }());
    return file;
}

int SplishAudioProcessor::getGlobalSetting (const juce::String& key, int fallback)
{
    return globalSettings().getIntValue (key, fallback);
}

void SplishAudioProcessor::setGlobalSetting (const juce::String& key, int value)
{
    auto& f = globalSettings();
    f.getFile().getParentDirectory().createDirectory();
    f.setValue (key, value);
    f.saveIfNeeded();
}

juce::String SplishAudioProcessor::getGlobalString (const juce::String& key)
{
    return globalSettings().getValue (key);
}

void SplishAudioProcessor::setGlobalString (const juce::String& key, const juce::String& value)
{
    auto& f = globalSettings();
    f.getFile().getParentDirectory().createDirectory();
    f.setValue (key, value);
    f.saveIfNeeded();
}

// fixed place, outside the (user-selectable) preset folder
juce::File SplishAudioProcessor::defaultPresetFile()
{
    return splishFolder().getChildFile ("Default.splish");
}

int SplishAudioProcessor::getCurveGrid (bool vertical) const
{
    return juce::jlimit (1, 64, (int) apvts.state.getProperty (vertical ? kCurveGridYProp : kCurveGridXProp, 8));
}

void SplishAudioProcessor::setCurveGrid (bool vertical, int divisions)
{
    apvts.state.setProperty (vertical ? kCurveGridYProp : kCurveGridXProp, juce::jlimit (1, 64, divisions), nullptr);
}

bool SplishAudioProcessor::getCurveSnap (int tab) const
{
    const bool def = ! (tab == Distribution || tab == NoteLength);
    return (bool) apvts.state.getProperty (juce::Identifier (kCurveSnapProp.toString() + juce::String (tab)), def);
}

void SplishAudioProcessor::setCurveSnap (int tab, bool on)
{
    apvts.state.setProperty (juce::Identifier (kCurveSnapProp.toString() + juce::String (tab)), on, nullptr);
}

int SplishAudioProcessor::getGridChoice() const
{
    return (int) apvts.state.getProperty (kGridProp, 0);
}

void SplishAudioProcessor::setGridChoice (int g)
{
    apvts.state.setProperty (kGridProp, g, nullptr);
}

//==============================================================================
// Generator thread: rebuilds the pattern whenever parameters, curves or the
// host tempo / time signature change.
void SplishAudioProcessor::run()
{
    int built = 0;
    while (! threadShouldExit())
    {
        const int want = paramsVersion.load();
        if (want != built)
        {
            const auto params = snapshotParams();
            const auto host = getHostInfo();
            auto pattern = std::make_shared<const Pattern> (generate (params, resolveClip (params, host)));
            built = want;

            {
                const juce::ScopedLock sl (latestLock);
                latest = pattern;
            }
            {
                const juce::SpinLock::ScopedLockType sl (handoverLock);
                fresh = std::move (pattern);   // may release the previously playing pattern, here and not on the audio thread
                freshIsNew = true;
            }
            ++patternVersion;
            continue;
        }
        wait (200);
    }
}

//==============================================================================
void SplishAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    sampleClock = 0;
    noteEnd.fill (-1);
    wasPlaying = false;
    wasRunning = false;
    gateOpen = false;
    numHeld = 0;
    currentKey = -1;
    sustain = false;
    voices = {};
    inputMidi.ensureSize (2048);
}

juce::StringArray SplishAudioProcessor::synthVoiceNames()
{
    return { "Triangle", "Sine", "Triangle Pluck", "Saw Pluck", "Bass Drum" };
}

void SplishAudioProcessor::renderSynth (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const bool enabled = raw.synthOn->load() > 0.5f;
    const int sound = juce::jlimit (0, 4, (int) raw.synthVoice->load());
    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0)
        return;
    const float sr = (float) sampleRate;
    // gate: ~2 ms attack, ~40 ms release (plucks and drum: 1 ms / 25 ms)
    auto onePole = [sr] (float seconds) { return 1.0f - std::exp (-1.0f / (seconds * sr)); };
    const float attack = onePole (0.002f), release = onePole (0.040f);
    const float fastAttack = onePole (0.001f), fastRelease = onePole (0.025f);
    auto* out = buffer.getWritePointer (0);

    // PolyBLEP: rounds off the saw's jump so high notes don't alias
    auto blep = [] (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    };

    auto renderSpan = [&] (int from, int to)
    {
        for (auto& v : voices)
        {
            if (! v.on && v.level < 1e-5f) { v.level = 0.0f; continue; }
            const bool percussive = v.type >= 2;
            const float target = v.on || v.type == 4 ? v.gain : 0.0f;   // the drum rings out
            const float k = target > v.level ? (percussive ? fastAttack : attack)
                                             : (percussive ? fastRelease : release);
            for (int i = from; i < to; ++i)
            {
                v.level += (target - v.level) * k;
                const double ph = v.phase;
                float s = 0.0f;
                double inc = v.inc;
                switch (v.type)
                {
                    case 0: s = (float) (4.0 * std::abs (ph - std::floor (ph + 0.5)) - 1.0); break;
                    case 1: s = (float) std::sin (juce::MathConstants<double>::twoPi * ph); break;
                    case 2:
                        s = (float) (4.0 * std::abs (ph - std::floor (ph + 0.5)) - 1.0) * v.env;
                        v.env *= v.envMul;
                        break;
                    case 3:
                    {
                        const float saw = (float) (2.0 * ph - 1.0 - blep (ph, inc));
                        // the filter closes with the envelope: bright pluck, soft tail
                        const float cutoff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                                              * juce::jlimit (60.0f, 0.45f * sr, 300.0f + 7000.0f * v.env * v.env) / sr);
                        v.lp += (saw - v.lp) * cutoff;
                        s = v.lp * v.env;
                        v.env *= v.envMul;
                        break;
                    }
                    case 4:
                    {
                        // pitch drops fast from ~4x to the note, plus a short click
                        const float t = (float) v.age / sr;
                        inc *= 1.0 + 3.0 * std::exp (-t / 0.035f);
                        s = (float) std::sin (juce::MathConstants<double>::twoPi * ph) * v.env
                          + (t < 0.004f ? 0.35f * (1.0f - t / 0.004f) : 0.0f);
                        v.env *= v.envMul;
                        break;
                    }
                    default: break;
                }
                out[i] += s * v.level;
                v.phase += inc;
                if (v.phase >= 1.0) v.phase -= std::floor (v.phase);
                ++v.age;
            }
            if (v.type >= 2 && v.env < 1e-4f) { v.on = false; v.level = 0.0f; }
        }
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        if (t > pos) { renderSpan (pos, t); pos = t; }
        const auto m = meta.getMessage();
        if (m.isNoteOn() && enabled)
        {
            auto& v = voices[(size_t) m.getNoteNumber()];
            const float vel = m.getVelocity() / 127.0f;
            double hz = juce::MidiMessage::getMidiNoteInHertz (m.getNoteNumber());
            static constexpr float kGain[] = { 0.12f, 0.13f, 0.18f, 0.16f, 0.45f };
            static constexpr float kDecay[] = { 0.0f, 0.0f, 0.28f, 0.35f, 0.32f };   // seconds to -60 dB
            if (sound == 4)
                while (hz > 90.0) hz *= 0.5;     // a kick, whatever the note: octaves down into 45-90 Hz
            v.on = true;
            v.type = sound;
            v.gain = kGain[sound] * vel;
            v.inc = hz / sampleRate;
            v.age = 0;
            if (sound >= 2)
            {
                v.env = 1.0f;
                v.envMul = std::pow (0.001f, 1.0f / (kDecay[sound] * sr));
                v.phase = sound == 4 ? 0.0 : v.phase;
                v.lp = 0.0f;
                v.level = 0.0f;
            }
        }
        else if (m.isNoteOff() || m.isNoteOn())
            voices[(size_t) m.getNoteNumber()].on = false;
    }
    if (pos < n) renderSpan (pos, n);

    if (! enabled)
        for (auto& v : voices) v.on = false;

    // soft clip, copy to the other channels
    for (int i = 0; i < n; ++i)
        out[i] = std::tanh (out[i]);
    for (int c = 1; c < chans; ++c)
        buffer.copyFrom (c, 0, out, n);
}

void SplishAudioProcessor::stopAllNotes (juce::MidiBuffer& midi, int offset)
{
    retrigVoices.clear();
    for (int p = 0; p < 128; ++p)
        if (noteEnd[(size_t) p] >= 0)
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, p), offset);
            noteEnd[(size_t) p] = -1;
        }
}

// Retrigger Pitch output: every voice fires short hits on the root key at its
// note's frequency until the note ends. To stay safe at high pitches and with
// many notes, a block holds at most kMaxHits hits; above that the hits are
// thinned evenly (every 2nd, 3rd ...) rather than dropping whole notes.
void SplishAudioProcessor::renderRetrigger (juce::MidiBuffer& midi, int numSamples)
{
    const int key = (int) raw.root->load();
    const std::int64_t blockEnd = sampleClock + numSamples;
    auto offAt = [&] (std::int64_t when)
    {
        if (retrigKey >= 0)
            midi.addEvent (juce::MidiMessage::noteOff (1, retrigKey), (int) juce::jlimit ((std::int64_t) 0, (std::int64_t) numSamples - 1, when - sampleClock));
        retrigKey = -1;
        retrigOffAt = -1;
    };

    if (! retrigVoices.empty())
    {
        constexpr int kMaxHits = 1024;
        long total = 0;
        for (const auto& v : retrigVoices)
        {
            const double stop = (double) juce::jmin (v.end, blockEnd);
            if (stop > v.next)
                total += (long) std::ceil ((stop - v.next) / v.periodSamples);
        }
        const long thin = juce::jmax (1L, (total + kMaxHits - 1) / kMaxHits);

        hits.clear();
        long counter = 0;
        for (auto& v : retrigVoices)
        {
            const double stop = (double) juce::jmin (v.end, blockEnd);
            for (; v.next < stop; v.next += v.periodSamples)
                if (counter++ % thin == 0 && hits.size() < hits.capacity())
                    hits.push_back ({ (int) ((std::int64_t) v.next - sampleClock), v.velocity, v.periodSamples,
                                      v.end - (std::int64_t) v.next });
        }
        std::sort (hits.begin(), hits.end(), [] (const Hit& x, const Hit& y) { return x.offset < y.offset; });

        const double pulse = raw.retrigPulse->load() * 0.001 * sampleRate;
        for (const auto& h : hits)
        {
            const int at = juce::jlimit (0, numSamples - 1, h.offset);
            if (retrigKey >= 0)
                offAt (juce::jmin (retrigOffAt, sampleClock + at));   // end the previous hit first
            midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) juce::jlimit (1, 127, h.velocity)), at);
            retrigKey = key;
            // a hit never outlasts its own cycle, nor the note it belongs to
            retrigOffAt = sampleClock + at + juce::jlimit ((std::int64_t) 1, juce::jmax ((std::int64_t) 1, h.untilEnd),
                                                           (std::int64_t) juce::jmin (pulse, h.period * 0.9));
        }
        retrigVoices.erase (std::remove_if (retrigVoices.begin(), retrigVoices.end(),
                                            [] (const RetrigVoice& v) { return v.next >= (double) v.end; }),
                            retrigVoices.end());
    }

    if (retrigKey >= 0 && (retrigOffAt < blockEnd || ! wasRunning))
        offAt (juce::jmin (retrigOffAt, blockEnd - 1));
}

void SplishAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    inputMidi.swapWith (midi);   // keep the input for key follow, output starts empty
    midi.clear();

    // pick up a new pattern without ever blocking
    {
        const juce::SpinLock::ScopedTryLockType tl (handoverLock);
        if (tl.isLocked() && freshIsNew)
        {
            std::swap (playing, fresh);
            freshIsNew = false;
        }
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> pos;
    if (auto* ph = getPlayHead())
        pos = ph->getPosition();

    double bpm = 120.0;
    if (pos)
    {
        if (auto b = pos->getBpm()) bpm = juce::jmax (1.0, *b);
        double bpb = 4.0;
        if (auto ts = pos->getTimeSignature()) bpb = ts->numerator * 4.0 / juce::jmax (1, ts->denominator);
        if (bpm != hostBpm.load() || bpb != hostBeatsPerBar.load())
        {
            hostBpm = bpm;
            hostBeatsPerBar = bpb;
            markDirty();
        }
    }

    const bool isPlaying = pos && pos->getIsPlaying();
    const int follow = (int) raw.keyFollow->load();     // 0 off, 1 on
    const bool hostStopped = wasPlaying && ! isPlaying;
    if (! wasPlaying && isPlaying)
        timeModeStart = sampleClock;
    wasPlaying = isPlaying;

    // ---- MIDI input: key follow, hold, sustain
    if (follow == 0)
    {
        gateOpen = false;
        numHeld = 0;
        currentKey = -1;
    }
    else
    {
        const bool hold = raw.hold->load() > 0.5f;
        const bool retrigger = raw.retrigger->load() > 0.5f;
        for (const auto meta : inputMidi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn())
            {
                const int k = m.getNoteNumber();
                if ((hold || sustain) && numHeld == 0 && gateOpen && k == currentKey)
                {
                    gateOpen = false;   // tap the same key again to stop a held pattern
                    currentKey = -1;
                    continue;
                }
                if (numHeld < (int) held.size())
                    held[(size_t) numHeld++] = k;
                const bool restart = retrigger || ! gateOpen;
                currentKey = k;
                currentKeyVelocity = m.getVelocity();
                if (restart)
                {
                    gateStart = sampleClock + meta.samplePosition;
                    stopAllNotes (midi, juce::jlimit (0, numSamples - 1, meta.samplePosition));
                }
                gateOpen = true;
            }
            else if (m.isNoteOff())
            {
                const int k = m.getNoteNumber();
                for (int i = 0; i < numHeld; ++i)
                    if (held[(size_t) i] == k)
                    {
                        for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
                        --numHeld;
                        break;
                    }
                if (numHeld > 0)
                    currentKey = held[(size_t) numHeld - 1];   // last pressed key still down wins
                else if (! hold && ! sustain)
                    gateOpen = false;
            }
            else if (m.isSustainPedalOn())
                sustain = true;
            else if (m.isSustainPedalOff())
            {
                sustain = false;
                if (numHeld == 0 && ! hold)
                    gateOpen = false;
            }
        }
        // Hold switched off, or the host stopped: release a held pattern
        if (numHeld == 0 && ! sustain && (! hold || hostStopped))
            gateOpen = false;
    }

    const bool manual = raw.lengthManual->load() > 0.5f;
    const bool run = follow == 0 ? (isPlaying || manual) : gateOpen;
    if (! run)
    {
        if (wasRunning)
            stopAllNotes (midi, 0);
        wasRunning = false;
        lastModWheel = -1;
        lastPitchBend = -1;
        lastScanU = -1.0;
        retrigVoices.clear();
        playhead = -1.0;
    }
    else if (playing != nullptr && ! playing->notes.empty())
    {
        wasRunning = true;
        const auto& clip = playing->clip;
        const auto& notes = playing->notes;
        const double L = juce::jmax (clip.length, 1e-9);
        const double samplesPerUnit = clip.beats ? 60.0 / bpm * sampleRate : sampleRate;

        // where in the clip this block starts
        double startU;
        const bool ownClock = follow != 0 && (raw.retrigger->load() > 0.5f || ! isPlaying);
        if (ownClock)
            startU = (double) (sampleClock - gateStart) / samplesPerUnit;
        else if (clip.beats)
            startU = pos->getPpqPosition().orFallback ((double) (sampleClock - timeModeStart) / samplesPerUnit);
        else
            startU = (double) (sampleClock - timeModeStart) / sampleRate;

        // key follow transposition
        const bool scaleOn = raw.scaleOn->load() > 0.5f;
        const int root = (int) raw.root->load();
        const std::uint16_t mask = scaleOn ? Splish::scaleMask ((int) raw.scale->load()) : (std::uint16_t) 0;
        const int lo = (int) raw.noteMin->load(), hi = (int) raw.noteMax->load();
        int steps = 0;
        if (follow != 0 && currentKey >= 0)
            steps = scaleOn ? Splish::scaleDistance (root, currentKey, root, mask) : currentKey - root;
        const bool diatonic = scaleOn;   // key follow: scale steps with a scale, semitones without
        const bool keyVel = follow != 0 && raw.keyVelocity->load() > 0.5f;
        auto outPitch = [&] (int p)
        {
            if (steps == 0) return p;
            p = diatonic ? Splish::scaleStep (p, steps, root, mask) : p + steps;
            if (scaleOn)
                p = Splish::snapToScale (p, root, mask);   // the key is absolute: chromatic follow stays in it
            return Splish::foldIntoRange (p, lo, hi);
        };

        double a = std::fmod (startU, L);
        if (a < 0.0) a += L;
        if (manual)
            a = juce::jlimit (0.0, 1.0, (double) raw.scan->load() / 100.0) * L;
        const bool retrigOn = raw.retrigOn->load() > 0.5f;
        const double maxHz = juce::jmax (1.0f, raw.retrigMaxHz->load());

        // mod wheel curve: CC1 whenever its value changes (once per block)
        if (const int mw = playing->modWheelAt (a / L); mw >= 0 && mw != lastModWheel)
        {
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, mw), 0);
            lastModWheel = mw;
        }
        if (const int pb = playing->pitchBendAt (a / L); pb >= 0 && pb != lastPitchBend)
        {
            midi.addEvent (juce::MidiMessage::pitchWheel (1, pb), 0);
            lastPitchBend = pb;
        }
        double remaining = numSamples / samplesPerUnit;
        double offsetU = 0.0;
        int emitted = 0;
        constexpr int kMaxEventsPerBlock = 4096;
        std::int64_t stackAt = -1;   // Retrigger Pitch: chord tones that start together
        int stackIndex = 0;

        auto emit = [&] (const NoteEvent& e, int off)
        {
            const int pitch = outPitch (e.pitch);
            int vel = e.velocity;
            if (keyVel)
                vel = juce::jmax (1, vel * currentKeyVelocity / 127);
            if (retrigOn)
            {
                // Retrigger Pitch: the note becomes a train of hits at its frequency
                double hz = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
                while (hz > maxHz && hz > 1.0)
                    hz *= 0.5;   // above the cap: fold down by octaves
                if (retrigVoices.size() < retrigVoices.capacity())
                {
                    RetrigVoice v;
                    v.periodSamples = sampleRate / hz;
                    // tones of a chord each keep their own rate; their first hits are
                    // spread over the cycle (golden ratio) so they take turns like an
                    // arp instead of all landing on the same sample
                    const std::int64_t startAt = sampleClock + off;
                    stackIndex = startAt == stackAt ? stackIndex + 1 : 0;
                    stackAt = startAt;
                    const double phase = std::fmod (stackIndex * 0.6180339887, 1.0);
                    v.next = (double) startAt + phase * v.periodSamples;
                    v.end = sampleClock + off + juce::jmax ((std::int64_t) 1, (std::int64_t) (e.length * samplesPerUnit));
                    v.velocity = vel;
                    retrigVoices.push_back (v);
                }
                return;
            }
            auto& end = noteEnd[(size_t) pitch];
            if (end >= 0)
                midi.addEvent (juce::MidiMessage::noteOff (1, pitch),
                               juce::jlimit (0, off, (int) (end - sampleClock)));
            midi.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) vel), off);
            end = sampleClock + off + juce::jmax ((std::int64_t) 1, (std::int64_t) (e.length * samplesPerUnit));
        };

        if (manual)
        {
            // Manual: the Scan knob is the playhead. Notes play as it crosses
            // them, either way; the host transport doesn't move it.
            const double target = juce::jlimit (0.0, 1.0, (double) raw.scan->load() / 100.0) * L;
            const double from = lastScanU < 0.0 ? target : lastScanU;
            lastScanU = target;
            if (target != from)
            {
                const double scanLo = juce::jmin (from, target), scanHi = juce::jmax (from, target);
                auto it = std::lower_bound (notes.begin(), notes.end(), scanLo,
                                            [] (const NoteEvent& e, double v) { return e.start < v; });
                for (; it != notes.end() && it->start <= scanHi && emitted < kMaxEventsPerBlock; ++it, ++emitted)
                {
                    if (it->start == from) continue;   // already played when we got here
                    const double f = (it->start - from) / (target - from);
                    emit (*it, juce::jlimit (0, numSamples - 1, (int) (f * numSamples)));
                }
            }
            a = target;
        }
        else
        {
            lastScanU = -1.0;
            for (int wraps = 0; remaining > 1e-12 && wraps < 64; ++wraps)
            {
                const double segEnd = juce::jmin (a + remaining, L);
                auto it = std::lower_bound (notes.begin(), notes.end(), a,
                                            [] (const NoteEvent& e, double v) { return e.start < v; });
                for (; it != notes.end() && it->start < segEnd && emitted < kMaxEventsPerBlock; ++it, ++emitted)
                    emit (*it, juce::jlimit (0, numSamples - 1, (int) ((offsetU + it->start - a) * samplesPerUnit)));
                const double used = segEnd - a;
                offsetU += used;
                remaining -= used;
                a = segEnd >= L ? 0.0 : segEnd;
            }
        }
        playhead = a / L;
    }

    renderRetrigger (midi, numSamples);

    // note-offs due in this block
    for (int p = 0; p < 128; ++p)
    {
        auto& end = noteEnd[(size_t) p];
        if (end >= 0 && end < sampleClock + numSamples)
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, p), (int) juce::jmax ((std::int64_t) 0, end - sampleClock));
            end = -1;
        }
    }

    sampleClock += numSamples;
    renderSynth (buffer, midi);
}

//==============================================================================
juce::AudioProcessorEditor* SplishAudioProcessor::createEditor()
{
    return new SplishAudioProcessorEditor (*this);
}

void SplishAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName (kCurvesTag), nullptr);
    juce::ValueTree cs (kCurvesTag);
    {
        const juce::ScopedLock sl (curveLock);
        for (int i = 0; i < NumCurves; ++i)
        {
            juce::ValueTree c (kCurveTag);
            c.setProperty (kIdAttr, i, nullptr);
            c.setProperty (kNodesAttr, curveToString (curves[(size_t) i]), nullptr);
            c.setProperty (kSmoothAttr, curves[(size_t) i].smooth, nullptr);
            cs.appendChild (c, nullptr);
        }
    }
    {
        const juce::ScopedLock sl (curveLock);
        auto laneText = [] (const StepLane& l)
        {
            juce::StringArray parts;
            for (const auto& st : l.steps) parts.add (juce::String (st.x, 9) + "," + juce::String (st.id));
            return parts.joinIntoString (";");
        };
        state.setProperty ("chordLane", laneText (chordLane), nullptr);
        state.setProperty ("arpLane", laneText (arpLane), nullptr);
        juce::String bits;
        for (bool b : tabOn) bits << (b ? "1" : "0");
        state.setProperty ("tabsOn", bits, nullptr);
    }
    state.appendChild (cs, nullptr);
    state.setProperty (kVersionProp, kStateVersion, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void SplishAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    auto cs = state.getChildWithName (kCurvesTag);
    {
        const juce::ScopedLock sl (curveLock);
        curves = SplishParams::defaultCurves();
        for (const auto& c : cs)
        {
            const int id = c.getProperty (kIdAttr, -1);
            if (id >= 0 && id < NumCurves)
            {
                auto& curve = curves[(size_t) id];
                curve = curveFromString (c.getProperty (kNodesAttr).toString(), curve);
                curve.smooth = juce::jlimit (0.0, 1.0, (double) c.getProperty (kSmoothAttr, 0.0));
            }
        }
        // older states: note length was 0..200% and the velocity curve scaled the scatter
        if ((int) state.getProperty (kVersionProp, 1) < 2)
        {
            for (auto& n : curves[(size_t) NoteLength].nodes)
                n.y = juce::jmin (1.0, n.y * 2.0);
            curves[(size_t) Velocity] = SplishParams::defaultCurves()[(size_t) Velocity];
        }
    }
    {
        auto parseLane = [] (const juce::String& text)
        {
            StepLane l;
            for (const auto& part : juce::StringArray::fromTokens (text, ";", ""))
            {
                auto v = juce::StringArray::fromTokens (part, ",", "");
                if (v.size() == 2) l.steps.push_back ({ juce::jlimit (0.0, 1.0, v[0].getDoubleValue()), v[1].getIntValue() });
            }
            return l;
        };
        const juce::ScopedLock sl (curveLock);
        chordLane = parseLane (state.getProperty ("chordLane").toString());
        arpLane = parseLane (state.getProperty ("arpLane").toString());
        // tab lights; older states: curves on, a lane on when it holds steps
        tabOn = defaultTabsOn();
        tabOn[(size_t) kChordTab] = ! chordLane.steps.empty();
        tabOn[(size_t) kArpTab] = ! arpLane.steps.empty();
        // stored as one bit per curve, then the two lanes (older states had fewer curves)
        const auto bits = state.getProperty ("tabsOn").toString();
        if (bits.length() >= 3)
        {
            const int storedCurves = bits.length() - 2;
            for (int i = 0; i < juce::jmin (storedCurves, (int) NumCurves); ++i)
                tabOn[(size_t) i] = bits[i] == '1';
            tabOn[(size_t) kChordTab] = bits[storedCurves] == '1';
            tabOn[(size_t) kArpTab] = bits[storedCurves + 1] == '1';
        }
        state.removeProperty ("tabsOn", nullptr);
    }
    state.removeChild (cs, nullptr);
    apvts.replaceState (state);
    markDirty();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SplishAudioProcessor();
}
