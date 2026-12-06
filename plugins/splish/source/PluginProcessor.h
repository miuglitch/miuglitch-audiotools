#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>

#include "seq/splish/splish.h"

//==============================================================================
// Splish plugin: maps host parameters onto Splish::SplishParams, regenerates
// the clip on a background thread when anything changes, and plays the clip
// as MIDI out while the host is playing (looping over the clip length).
//==============================================================================

namespace SplishID
{
    inline const juce::String LengthMode    = "length_mode";
    inline const juce::String SyncLength    = "sync_length";
    inline const juce::String TimeLength    = "time_length_ms";
    inline const juce::String NoteCount     = "note_count";
    inline const juce::String MaxNotes      = "max_notes";
    inline const juce::String Triplets      = "triplets";
    inline const juce::String Dotted        = "dotted";
    inline const juce::String Root          = "root";
    inline const juce::String ScaleOn       = "scale_on";
    inline const juce::String Scale         = "scale";
    inline const juce::String ScatterDir    = "scatter_dir";
    inline const juce::String ScatterAmount = "scatter_amount";
    inline const juce::String ScatterChance = "scatter_chance";
    inline const juce::String Legato        = "legato";
    inline const juce::String VelocityDir   = "velocity_dir";
    inline const juce::String VelocityAmount = "velocity_amount";
    inline const juce::String VelocityChance = "velocity_chance";
    inline const juce::String ArpOn         = "arp_on";
    inline const juce::String Chord         = "chord";
    inline const juce::String Octaves       = "octaves";
    inline const juce::String ArpType       = "arp_type";
    inline const juce::String Seed          = "seed";
    inline const juce::String SynthOn       = "synth_on";
    inline const juce::String SynthVoice    = "synth_voice";
    inline const juce::String NoteMin       = "note_min";
    inline const juce::String NoteMax       = "note_max";
    inline const juce::String KeyFollow     = "key_follow";
    inline const juce::String Retrigger     = "retrigger";
    inline const juce::String Hold          = "hold";
    inline const juce::String KeyVelocity   = "key_velocity";
    inline const juce::String DistScatter   = "dist_scatter";
    inline const juce::String Shuffle       = "shuffle";
    inline const juce::String ShuffleDiv    = "shuffle_div";
    inline const juce::String RetrigOn      = "retrig_on";
    inline const juce::String RetrigPulse   = "retrig_pulse_ms";
    inline const juce::String RetrigMaxHz   = "retrig_max_hz";
    inline const juce::String ChordsOn      = "chords_on";
    inline const juce::String LockChords    = "lock_chords";
    inline const juce::String LengthManual  = "length_manual";
    inline const juce::String Scan          = "scan";
}

class SplishAudioProcessor : public juce::AudioProcessor,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Thread
{
public:
    SplishAudioProcessor();
    ~SplishAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    const juce::String getName() const override { return "SPLISH"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    //==========================================================================
    // Message thread API for the editor
    Splish::Curve getCurve (Splish::CurveId) const;
    void setCurve (Splish::CurveId, const Splish::Curve&);

    // Experimental chord / arp lanes, and which chords / arp types their editors show
    Splish::StepLane getLane (bool arp) const;
    void setLane (bool arp, const Splish::StepLane&);
    // Tab enable lights: curve ids, then the Chords and Arp lanes
    static constexpr int kChordTab = Splish::NumCurves, kArpTab = Splish::NumCurves + 1, kNumTabs = Splish::NumCurves + 2;
    bool getTabOn (int tab) const;
    void setTabOn (int tab, bool on);
    std::vector<int> getPalette (bool arp) const;
    void setPalette (bool arp, const std::vector<int>&);

    Splish::SplishParams snapshotParams() const;
    Splish::HostInfo getHostInfo() const;
    std::shared_ptr<const Splish::Pattern> getLatestPattern() const;
    int getPatternVersion() const { return patternVersion.load(); }

    // Clip playhead (0..1 of the clip) or -1 when stopped.
    double getPlayheadFraction() const { return playhead.load(); }

    void randomiseSeed();

    float getOverlayOpacity() const;
    void setOverlayOpacity (float);
    float getLaneOverlayOpacity() const;
    void setLaneOverlayOpacity (float);
    static juce::File splishFolder();               // Documents/MIUGLITCH/Splish
    static juce::File presetFolder();               // the user's choice, else splishFolder()/Presets
    static void setPresetFolder (const juce::File&);
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);

    int getGridChoice() const;
    void setGridChoice (int);

    // Curve editor grid (divisions across / up) and snap. UI state, saved with the session.
    int getCurveGrid (bool vertical) const;
    void setCurveGrid (bool vertical, int divisions);
    // Snap is kept per tab (curve id, or 100 / 101 for the chord / arp lanes);
    // off by default on Distribution and Note Length.
    bool getCurveSnap (int tab) const;
    void setCurveSnap (int tab, bool);

    // "Set current as default": stored outside the preset list and loaded
    // whenever a new instance is created.
    static juce::File defaultPresetFile();

    // Settings shared by all instances (Documents/MIUGLITCH/Splish/Settings.xml)
    static int getGlobalSetting (const juce::String& key, int fallback);
    static void setGlobalSetting (const juce::String& key, int value);
    static juce::String getGlobalString (const juce::String& key);
    static void setGlobalString (const juce::String& key, const juce::String& value);
    bool saveAsDefault() { return savePreset (defaultPresetFile()); }
    // "Default preset" in the list: the saved default, else the factory settings
    void loadDefaultPreset();
    // Settings > Reset to default: the factory settings (built in, never lost)
    // become the default again, and are loaded
    void resetDefaultToFactory();

private:
    juce::MemoryBlock factoryState;   // the state before any default was loaded
    void parameterChanged (const juce::String&, float) override { markDirty(); }
    void markDirty() { ++paramsVersion; notify(); }
    void run() override;

    void stopAllNotes (juce::MidiBuffer&, int sampleOffset);
    void renderSynth (juce::AudioBuffer<float>&, const juce::MidiBuffer&);
public:
    static juce::StringArray synthVoiceNames();
private:

    // Preview synth: one voice per key (Splish never overlaps a key).
    // Sounds: Triangle, Sine, Triangle Pluck, Saw Pluck, Bass Drum.
    struct Voice
    {
        double phase = 0.0, inc = 0.0;
        float level = 0.0f, gain = 0.0f;   // gate smoother (click-free on / off)
        float env = 0.0f, envMul = 1.0f;   // plucks + drum: exponential decay
        float lp = 0.0f;                   // saw pluck: low-pass state
        int age = 0, type = 0;             // samples since note on, sound
        bool on = false;
    };
    std::array<Voice, 128> voices {};

    // parameters
    struct Raw
    {
        std::atomic<float>* lengthMode; std::atomic<float>* syncLength; std::atomic<float>* timeLength;
        std::atomic<float>* noteCount; std::atomic<float>* triplets; std::atomic<float>* dotted;
        std::atomic<float>* maxNotes; std::atomic<float>* root; std::atomic<float>* scaleOn;
        std::atomic<float>* scale; std::atomic<float>* scatterDir; std::atomic<float>* scatterAmount;
        std::atomic<float>* scatterChance; std::atomic<float>* arpOn; std::atomic<float>* chord;
        std::atomic<float>* octaves; std::atomic<float>* arpType; std::atomic<float>* seed;
        std::atomic<float>* legato; std::atomic<float>* velocityDir; std::atomic<float>* velocityAmount;
        std::atomic<float>* velocityChance; std::atomic<float>* synthOn; std::atomic<float>* synthVoice;
        std::atomic<float>* noteMin; std::atomic<float>* noteMax; std::atomic<float>* keyFollow;
        std::atomic<float>* retrigger; std::atomic<float>* hold; std::atomic<float>* keyVelocity;
        std::atomic<float>* distScatter; std::atomic<float>* retrigOn; std::atomic<float>* retrigPulse;
        std::atomic<float>* retrigMaxHz; std::atomic<float>* shuffle; std::atomic<float>* shuffleDiv;
        std::atomic<float>* chordsOn; std::atomic<float>* lockChords;
        std::atomic<float>* lengthManual; std::atomic<float>* scan;
    } raw {};

    mutable juce::CriticalSection curveLock;
    std::array<Splish::Curve, Splish::NumCurves> curves = Splish::SplishParams::defaultCurves();
    Splish::StepLane chordLane, arpLane;   // under curveLock
    static std::array<bool, kNumTabs> defaultTabsOn() { std::array<bool, kNumTabs> a {}; a.fill (true); a[kChordTab] = a[kArpTab] = false; return a; }
    std::array<bool, kNumTabs> tabOn = defaultTabsOn();   // under curveLock

    // Retrigger Pitch voices: each playing note becomes a train of hits on the root key
    struct RetrigVoice { double periodSamples = 0.0, next = 0.0; std::int64_t end = 0; int velocity = 100; };
    std::vector<RetrigVoice> retrigVoices;
    std::int64_t retrigOffAt = -1;     // pending note-off of the root key
    int retrigKey = -1;
    struct Hit { int offset; int velocity; double period; std::int64_t untilEnd; };
    std::vector<Hit> hits;
    void renderRetrigger (juce::MidiBuffer&, int numSamples);

    std::atomic<int> paramsVersion { 1 };
    std::atomic<int> patternVersion { 0 };

    // host info written by the audio thread
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<double> hostBeatsPerBar { 4.0 };

    // pattern hand-over: generator -> audio thread (try-lock, never blocks audio)
    juce::SpinLock handoverLock;
    std::shared_ptr<const Splish::Pattern> fresh;
    bool freshIsNew = false;
    std::shared_ptr<const Splish::Pattern> playing;   // audio thread only

    mutable juce::CriticalSection latestLock;
    std::shared_ptr<const Splish::Pattern> latest;     // for the editor

    // playback state (audio thread)
    double sampleRate = 44100.0;
    bool wasPlaying = false;
    std::int64_t sampleClock = 0;           // samples since prepareToPlay
    std::int64_t timeModeStart = 0;         // sampleClock when play was pressed
    std::array<std::int64_t, 128> noteEnd {};   // sampleClock of pending note-off, -1 = idle
    std::atomic<double> playhead { -1.0 };
    bool wasRunning = false;
    int lastModWheel = -1, lastPitchBend = -1;
    double lastScanU = -1.0;   // Manual: where the Scan knob was last block (clip units)

    // key follow (audio thread)
    juce::MidiBuffer inputMidi;
    std::array<int, 16> held {};
    int numHeld = 0;
    int currentKey = -1;
    int currentKeyVelocity = 127;
    bool gateOpen = false;
    bool sustain = false;
    std::int64_t gateStart = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SplishAudioProcessor)
};
