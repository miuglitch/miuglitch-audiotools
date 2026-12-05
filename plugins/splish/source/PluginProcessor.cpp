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
    integer (SplishID::ScatterAmount, "Scatter Amount", 0, 48, d.scatterAmount);
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { SplishID::ScatterChance, 1 }, "Scatter Chance",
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
    choice (SplishID::Chord, "Chord", chords, d.chordIndex);
    integer (SplishID::Octaves, "Octave Steps", 1, 4, d.octaveSteps);
    choice (SplishID::ArpType, "Arp Type", arps, (int) d.arpType);

    integer (SplishID::Seed, "Seed", 1, 999999, (int) d.seed);
    toggle (SplishID::SynthOn, "Preview Synth", true);

    integer (SplishID::NoteMin, "Lowest Note", 0, 127, d.noteMin);
    integer (SplishID::NoteMax, "Highest Note", 0, 127, d.noteMax);

    choice (SplishID::KeyFollow, "Key Follow", { "Off", "Diatonic", "Chromatic" }, 0);
    toggle (SplishID::Retrigger, "Retrigger", false);   // off = Latch
    toggle (SplishID::Hold, "Hold", false);
    toggle (SplishID::KeyVelocity, "Key Velocity", false);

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
            get (SplishID::VelocityChance), get (SplishID::SynthOn),
            get (SplishID::NoteMin), get (SplishID::NoteMax), get (SplishID::KeyFollow),
            get (SplishID::Retrigger), get (SplishID::Hold), get (SplishID::KeyVelocity) };

    noteEnd.fill (-1);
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
    {
        const juce::ScopedLock sl (curveLock);
        p.curves = curves;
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

juce::File SplishAudioProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("MIUGLITCH").getChildFile ("Splish").getChildFile ("Presets");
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
    static juce::PropertiesFile file (SplishAudioProcessor::presetFolder().getParentDirectory().getChildFile ("Settings.xml"),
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

juce::File SplishAudioProcessor::defaultPresetFile()
{
    return presetFolder().getParentDirectory().getChildFile ("Default.splish");
}

int SplishAudioProcessor::getCurveGrid (bool vertical) const
{
    return juce::jlimit (1, 64, (int) apvts.state.getProperty (vertical ? kCurveGridYProp : kCurveGridXProp, 8));
}

void SplishAudioProcessor::setCurveGrid (bool vertical, int divisions)
{
    apvts.state.setProperty (vertical ? kCurveGridYProp : kCurveGridXProp, juce::jlimit (1, 64, divisions), nullptr);
}

bool SplishAudioProcessor::getCurveSnap() const
{
    return (bool) apvts.state.getProperty (kCurveSnapProp, true);
}

void SplishAudioProcessor::setCurveSnap (bool on)
{
    apvts.state.setProperty (kCurveSnapProp, on, nullptr);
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

void SplishAudioProcessor::renderSynth (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const bool enabled = raw.synthOn->load() > 0.5f;
    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0)
        return;
    // ~2 ms attack, ~40 ms release, one-pole
    const float attack = 1.0f - std::exp (-1.0f / (0.002f * (float) sampleRate));
    const float release = 1.0f - std::exp (-1.0f / (0.040f * (float) sampleRate));
    auto* out = buffer.getWritePointer (0);

    auto renderSpan = [&] (int from, int to)
    {
        for (auto& v : voices)
        {
            if (! v.on && v.level < 1e-5f) { v.level = 0.0f; continue; }
            const float target = v.on ? v.gain : 0.0f;
            const float k = v.on ? attack : release;
            for (int i = from; i < to; ++i)
            {
                v.level += (target - v.level) * k;
                const double ph = v.phase;
                const float tri = (float) (4.0 * std::abs (ph - std::floor (ph + 0.5)) - 1.0);
                out[i] += tri * v.level;
                v.phase += v.inc;
                if (v.phase >= 1.0) v.phase -= 1.0;
            }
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
            v.on = true;
            v.gain = 0.12f * (m.getVelocity() / 127.0f);
            v.inc = juce::MidiMessage::getMidiNoteInHertz (m.getNoteNumber()) / sampleRate;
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
    for (int p = 0; p < 128; ++p)
        if (noteEnd[(size_t) p] >= 0)
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, p), offset);
            noteEnd[(size_t) p] = -1;
        }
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
    const int follow = (int) raw.keyFollow->load();     // 0 off, 1 diatonic, 2 chromatic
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

    const bool run = follow == 0 ? isPlaying : gateOpen;
    if (! run)
    {
        if (wasRunning)
            stopAllNotes (midi, 0);
        wasRunning = false;
        lastModWheel = -1;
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
            steps = (follow == 1 && scaleOn) ? Splish::scaleDistance (root, currentKey, root, mask) : currentKey - root;
        const bool diatonic = follow == 1 && scaleOn;
        const bool keyVel = follow != 0 && raw.keyVelocity->load() > 0.5f;
        auto outPitch = [&] (int p)
        {
            if (steps == 0) return p;
            p = diatonic ? Splish::scaleStep (p, steps, root, mask) : p + steps;
            return Splish::foldIntoRange (p, lo, hi);
        };

        double a = std::fmod (startU, L);
        if (a < 0.0) a += L;

        // mod wheel curve: CC1 whenever its value changes (once per block)
        if (const int mw = playing->modWheelAt (a / L); mw >= 0 && mw != lastModWheel)
        {
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, mw), 0);
            lastModWheel = mw;
        }
        double remaining = numSamples / samplesPerUnit;
        double offsetU = 0.0;
        int emitted = 0;
        constexpr int kMaxEventsPerBlock = 4096;

        for (int wraps = 0; remaining > 1e-12 && wraps < 64; ++wraps)
        {
            const double segEnd = juce::jmin (a + remaining, L);
            auto it = std::lower_bound (notes.begin(), notes.end(), a,
                                        [] (const NoteEvent& e, double v) { return e.start < v; });
            for (; it != notes.end() && it->start < segEnd && emitted < kMaxEventsPerBlock; ++it, ++emitted)
            {
                const int off = juce::jlimit (0, numSamples - 1, (int) ((offsetU + it->start - a) * samplesPerUnit));
                const int pitch = outPitch (it->pitch);
                int vel = it->velocity;
                if (keyVel)
                    vel = juce::jmax (1, vel * currentKeyVelocity / 127);
                auto& end = noteEnd[(size_t) pitch];
                if (end >= 0)
                    midi.addEvent (juce::MidiMessage::noteOff (1, pitch),
                                   juce::jlimit (0, off, (int) (end - sampleClock)));
                midi.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) vel), off);
                end = sampleClock + off + juce::jmax ((std::int64_t) 1, (std::int64_t) (it->length * samplesPerUnit));
            }
            const double used = segEnd - a;
            offsetU += used;
            remaining -= used;
            a = segEnd >= L ? 0.0 : segEnd;
        }
        playhead = a / L;
    }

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
    state.removeChild (cs, nullptr);
    apvts.replaceState (state);
    markDirty();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SplishAudioProcessor();
}
