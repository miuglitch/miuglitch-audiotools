#include "PluginEditor.h"
#include "MidiExport.h"
#include "Logo.h"

using namespace SplishTheme;
using namespace Splish;

namespace
{
    std::optional<double> parseNote (juce::String t)
    {
        t = t.trim().toUpperCase();
        if (t.isEmpty())
            return std::nullopt;
        if (t.containsOnly ("0123456789"))
            return t.getDoubleValue();
        static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };   // A..G
        const juce::juce_wchar c = t[0];
        if (c < 'A' || c > 'G')
            return std::nullopt;
        int pc = pcs[c - 'A'];
        int i = 1;
        if (t[i] == '#') { ++pc; ++i; }
        else if (t[i] == 'B' && t.length() > 2) { --pc; ++i; }
        const auto octText = t.substring (i);
        if (! octText.containsAnyOf ("0123456789"))
            return std::nullopt;
        return (octText.getIntValue() + 2) * 12 + pc;
    }

    juce::String formatMs (double ms)
    {
        if (ms >= 1000.0)
            return juce::String (ms / 1000.0, ms >= 10000.0 ? 2 : 3) + " s";
        return juce::String (ms, ms < 10.0 ? 2 : 1) + " ms";
    }

    std::optional<double> parseMs (juce::String t)
    {
        t = t.trim().toLowerCase();
        if (! t.containsAnyOf ("0123456789"))
            return std::nullopt;
        const double v = t.getDoubleValue();
        if (t.endsWith ("ms")) return v;
        if (t.endsWith ("s"))  return v * 1000.0;
        return v;
    }

    std::vector<ValueField::Option> noteOptions()
    {
        std::vector<ValueField::Option> o;
        for (int n = 0; n < 128; ++n)
            o.push_back ({ (double) n, juce::String (noteName (n)) });
        return o;
    }

    juce::String withThousands (int n)
    {
        auto s = juce::String (n);
        for (int i = s.length() - 3; i > 0; i -= 3)
            s = s.substring (0, i) + " " + s.substring (i);
        return s;
    }
}

//==============================================================================
SplishAudioProcessorEditor::SplishAudioProcessorEditor (SplishAudioProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (pianoRoll);
    addAndMakeVisible (curveEditor);
    pianoRoll.onDragOut = [this] { dragClipOut(); };

    // ---- length
    // one switch: SYNC / FREE / MANUAL. Manual keeps the last length mode's
    // length; switching Sync <-> Free keeps the clip length (converted at the
    // host tempo, then snapped)
    syncBtn = &makeToggle ("SYNC", orange);
    timeBtn = &makeToggle ("FREE", orange);
    for (auto* b : { syncBtn, timeBtn })
        b->setClickingTogglesState (false);
    syncBtn->onClick = [this] { setManual (false); switchLengthMode (false); updateVisibility(); };
    timeBtn->onClick = [this] { setManual (false); switchLengthMode (true); updateVisibility(); };
    for (const auto* id : { &SplishID::LengthMode, &SplishID::LengthManual })
    {
        auto att = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (*id), [this] (float) { updateVisibility(); });
        paramAttachments.push_back (std::move (att));
    }

    addAndMakeVisible (dragMidi);
    dragMidi.onDragOut = [this] { dragClipOut(); };

    for (auto* f : { &syncLength, &timeLength, &noteCount, &root, &octaves, &seed,
                     &scatterAmount, &scatterChance, &overlay, &nodePos, &nodeValue,
                     &legato, &velAmount, &velChance, &gridX, &gridY, &smooth })
        addAndMakeVisible (*f);

    bindField (syncLength, SplishID::SyncLength);
    syncLength.toText = [] (double v) { return juce::String (syncLengths()[(size_t) juce::jlimit (0, (int) syncLengths().size() - 1, (int) v)].name); };
    syncLength.stepper = [] (double v, int steps) { return v + steps; };
    syncLength.fromText = [] (const juce::String& t) -> std::optional<double>
    {
        const auto s = t.trim().toLowerCase();
        for (int i = 0; i < (int) syncLengths().size(); ++i)
            if (s == juce::String (syncLengths()[(size_t) i].name).toLowerCase())
                return i;
        if (s.contains ("/"))
        {
            const int d = s.fromFirstOccurrenceOf ("/", false, false).getIntValue();
            for (int i = 0; i < (int) syncLengths().size(); ++i)
                if (syncLengths()[(size_t) i].wholeNotes > 0 && std::abs (1.0 / syncLengths()[(size_t) i].wholeNotes - d) < 0.5)
                    return i;
            return std::nullopt;
        }
        if (s.containsAnyOf ("0123456789"))
            return 5 + juce::jlimit (1, 128, s.getIntValue());   // bars
        return std::nullopt;
    };
    syncLength.options = []
    {
        std::vector<ValueField::Option> o;
        // doubles only (1/64 .. 1/2, 1, 2, 4 .. 128 bars); typing "5" still gives 5 bars
        for (int i = 0; i < (int) syncLengths().size(); ++i)
            if (const int bars = syncLengths()[(size_t) i].bars; bars == 0 || juce::isPowerOfTwo (bars))
                o.push_back ({ (double) i, juce::String (syncLengths()[(size_t) i].name) });
        return o;
    };
    // Manual: a Scan knob becomes the playhead (automatable)
    manualBtn = &makeToggle ("MANUAL", orange);
    manualBtn->setClickingTogglesState (false);
    manualBtn->onClick = [this] { setManual (true); updateVisibility(); };
    manualBtn->setTooltip ("Manual: scan through the clip with the Scan knob instead of the transport");
    addChildComponent (scanKnob);
    scanKnob.setColour (juce::Slider::rotarySliderFillColourId, orange);
    scanKnob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    scanKnob.setMouseDragSensitivity (300);
    scanAttachment = std::make_unique<juce::SliderParameterAttachment> (*proc.apvts.getParameter (SplishID::Scan), scanKnob);
    scanKnob.setDoubleClickReturnValue (true, 0.0);
    scanKnob.setTooltip ("Scan: where in the clip the playhead is. Notes play as it passes them. Automatable");
    syncLength.setTooltip ("Clip length. Click for a list, type, or drag. Double-click: default");
    timeLength.setTooltip ("Clip length in ms or s. Type \"2.5 s\" or drag. Double-click: default");

    bindField (timeLength, SplishID::TimeLength);
    timeLength.setMode (ValueField::Mode::Log);
    timeLength.toText = formatMs;
    timeLength.fromText = parseMs;

    // ---- notes
    bindField (noteCount, SplishID::NoteCount);
    setupCountField (noteCount);
    noteCount.setTooltip ("Number of notes in the clip. Synced, it steps through musical divisions. Click for a list");

    // note range of the whole plugin, on the piano roll
    addAndMakeVisible (rangeBox);
    for (auto* f : { &noteMin, &noteMax })
    {
        rangeBox.addAndMakeVisible (*f);
        f->setLinearPixels (900.0);
        f->toText = [] (double v) { return juce::String (noteName ((int) v)); };
        f->fromText = parseNote;
        f->options = noteOptions;
    }
    for (auto* f : { &noteMin, &noteMax })
        f->setBackgroundAlpha (0.55f);
    bindField (noteMin, SplishID::NoteMin);
    bindField (noteMax, SplishID::NoteMax);

    tripBtn = &makeToggle ("TRIP", blue);
    dotBtn = &makeToggle ("DOTS", blue);
    tripBtn->setTooltip ("Allow triplet note counts");
    dotBtn->setTooltip ("Allow dotted note counts");
    bindToggle (*tripBtn, SplishID::Triplets);
    bindToggle (*dotBtn, SplishID::Dotted);


    // ---- key
    bindField (root, SplishID::Root);
    root.setLinearPixels (900.0);
    root.toText = [] (double v) { return juce::String (noteName ((int) v)); };
    root.fromText = parseNote;
    root.options = noteOptions;
    root.setTooltip ("Root note. Also moves the pitch curve. Click for a list or type e.g. A2");
    octaves.setTooltip ("How many octaves the arp chord spans");
    seed.setTooltip ("Seed for scatter and random arps. Same seed, same clip");

    scaleBtn = &makeToggle ("SCALE", orange);
    bindToggle (*scaleBtn, SplishID::ScaleOn);
    addAndMakeVisible (scaleBox);
    bindCombo (scaleBox, SplishID::Scale);

    // ---- arp
    chordBtn = &makeToggle ("CHORD", pink);
    bindToggle (*chordBtn, SplishID::ChordsOn);
    arpBtn = &makeToggle ("ARP", pink);
    bindToggle (*arpBtn, SplishID::ArpOn);
    // the arp plays the chord: ARP on turns CHORD on, CHORD off turns ARP off
    auto setParam = [this] (const juce::String& id, bool on)
    {
        if (auto* prm = proc.apvts.getParameter (id); prm != nullptr && (prm->getValue() > 0.5f) != on)
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
            prm->endChangeGesture();
        }
    };
    arpBtn->onClick = [this, setParam] { if (arpBtn->getToggleState()) setParam (SplishID::ChordsOn, true); };
    chordBtn->onClick = [this, setParam] { if (! chordBtn->getToggleState()) setParam (SplishID::ArpOn, false); };
    addAndMakeVisible (chordBrowser);
    chordBrowser.title = "Chords";
    chordBrowser.makeItems = [this]
    {
        const bool scaleOn = proc.snapshotParams().scaleEnabled;
        std::vector<BrowserPopup::Item> items;
        for (int i = 0; i < numChords(); ++i)
        {
            const auto& ch = chord (i);
            items.push_back ({ ch.title, ch.name, [i, scaleOn] (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col)
            {
                // two octaves of keys with the chord tones lit
                const auto& c = chord (i);
                constexpr int keys = 24;
                static const bool blackKey[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
                int whites = 0;
                for (int k = 0; k < keys; ++k) if (! blackKey[k % 12]) ++whites;
                r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), r.getWidth() * 0.32f));
                const float ww = r.getWidth() / (float) whites;
                auto lit = [&] (int k) { for (int t = 0; t < c.numTones; ++t) if (c.semis[(size_t) t] == k) return true; return false; };
                int w = 0;
                for (int k = 0; k < keys; ++k)
                    if (! blackKey[k % 12])
                    {
                        auto key = juce::Rectangle<float> (r.getX() + w++ * ww, r.getY(), ww, r.getHeight()).reduced (0.5f, 0.0f);
                        g.setColour (lit (k) ? col : juce::Colour (0xffc9cacd));
                        g.fillRect (key);
                    }
                w = 0;
                for (int k = 0; k < keys; ++k)
                {
                    if (! blackKey[k % 12]) { ++w; continue; }
                    auto key = juce::Rectangle<float> (r.getX() + w * ww - ww * 0.3f, r.getY(), ww * 0.6f, r.getHeight() * 0.6f);
                    g.setColour (lit (k) ? col.darker (0.2f) : juce::Colour (0xff111214));
                    g.fillRect (key);
                }
                (void) scaleOn;
            } });
        }
        return items;
    };
    chordBrowser.setTooltip ("Chord the arp walks through. Click to browse");
    bindField (octaves, SplishID::Octaves);
    octaves.setLabel ("Oct");
    octaves.setLinearPixels (120.0);
    addAndMakeVisible (arpBrowser);
    arpBrowser.title = "Arp patterns";
    arpBrowser.makeItems = [this]
    {
        const auto params = proc.snapshotParams();
        const int tones = juce::jlimit (2, 8, chord (params.chordIndex).numTones * params.octaveSteps);
        std::vector<BrowserPopup::Item> items;
        for (int i = 0; i < (int) ArpType::NumTypes; ++i)
        {
            const auto type = (ArpType) i;
            juce::String caption;
            if (type == ArpType::Chord)
                caption = "all at once";
            else
                for (int v : arpIndices (type, tones, 8, 1))
                    caption << (v + 1) << " ";
            items.push_back ({ arpTypeName (type), caption.trim(), [type, tones] (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col)
            {
                ArpPreview::draw (g, r, type, tones, col);
            } });
        }
        return items;
    };
    arpBrowser.setTooltip ("Arp pattern. Click to browse");
    // both browsers follow their parameters
    for (auto [b, id] : { std::pair<BrowserButton*, juce::String> { &chordBrowser, SplishID::Chord },
                          std::pair<BrowserButton*, juce::String> { &arpBrowser, SplishID::ArpType } })
    {
        auto* param = proc.apvts.getParameter (id);
        const bool isChord = b == &chordBrowser;
        auto att = std::make_unique<juce::ParameterAttachment> (*param, [b = b, isChord] (float v)
        {
            const int i = (int) std::round (v);
            b->setSelected (i, isChord ? juce::String (chord (i).title) : juce::String (arpTypeName ((ArpType) i)));
        });
        auto* rawAtt = att.get();
        b->onPick = [rawAtt] (int i) { rawAtt->setValueAsCompleteGesture ((float) i); };
        rawAtt->sendInitialUpdate();
        paramAttachments.push_back (std::move (att));
    }

    // ---- seed
    bindField (seed, SplishID::Seed);
    seed.stepper = [] (double v, int steps) { return v + steps; };
    addAndMakeVisible (arpPreview);
    addAndMakeVisible (dice);
    dice.onClick = [this] { proc.randomiseSeed(); };
    addAndMakeVisible (cog);
    cog.onClick = [this] { toggleSettings(); };

    // ---- presets
    addAndMakeVisible (presetPicker);
    presetPicker.getNames = []
    {
        juce::StringArray names;
        for (const auto& f : SplishAudioProcessor::presetFolder().findChildFiles (juce::File::findFiles, false, "*.splish"))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    };
    presetPicker.onPick = [this] (const juce::String& name)
    {
        if (name == PresetPicker::defaultName())
        {
            proc.loadDefaultPreset();
            return;
        }
        const auto file = SplishAudioProcessor::presetFolder().getChildFile (name + ".splish");
        if (file.existsAsFile())
            proc.loadPreset (file);
    };
    presetPicker.onSetDefault = [this] { proc.saveAsDefault(); };
    presetPicker.onSelectFolder = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Select preset folder", SplishAudioProcessor::presetFolder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().isDirectory())
                                      SplishAudioProcessor::setPresetFolder (fc.getResult());
                              });
    };
    saveBtn = &makeToggle ("SAVE", orange);
    loadBtn = &makeToggle ("LOAD", orange);
    saveBtn->setClickingTogglesState (false);
    loadBtn->setClickingTogglesState (false);
    saveBtn->onClick = [this] { savePreset(); };
    loadBtn->onClick = [this] { loadPresetFromFile(); };
    saveBtn->setTooltip ("Save the current settings as a preset");
    loadBtn->setTooltip ("Load a preset file");

    // ---- MIDI key follow
    kfOff = &makeToggle ("OFF", blue);
    kfOn = &makeToggle ("ON", blue);
    bindChoiceButtons ({ kfOff, kfOn }, SplishID::KeyFollow);
    kfOn->setTooltip ("Incoming MIDI moves the pattern from the root: by scale steps with a scale on, by semitones without");

    retrigBtn = &makeToggle ("LATCH", teal);
    {
        auto* param = proc.apvts.getParameter (SplishID::Retrigger);
        auto att = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            const bool retrig = v > 0.5f;
            retrigBtn->setButtonText (retrig ? "RETRIGGER" : "LATCH");
            retrigBtn->setColour (juce::TextButton::buttonOnColourId, retrig ? orange : teal);
            retrigBtn->setToggleState (true, juce::dontSendNotification);
            retrigBtn->repaint();
        });
        auto* rawAtt = att.get();
        retrigBtn->setClickingTogglesState (false);
        retrigBtn->onClick = [rawAtt, param] { rawAtt->setValueAsCompleteGesture (param->getValue() > 0.5f ? 0.0f : 1.0f); };
        rawAtt->sendInitialUpdate();
        paramAttachments.push_back (std::move (att));
    }
    retrigBtn->setTooltip ("Retrigger: a new key restarts the pattern. Latch: a new key transposes it and it keeps going");

    holdBtn = &makeToggle ("HOLD", teal);
    bindToggle (*holdBtn, SplishID::Hold);
    holdBtn->setTooltip ("Keep playing after the key is released. Stop it by pressing the same key again, turning Hold off or stopping the host. The sustain pedal works as Hold too");
    keyVelBtn = &makeToggle ("KEY VELOCITY", blue);
    bindToggle (*keyVelBtn, SplishID::KeyVelocity);
    keyVelBtn->setTooltip ("Incoming MIDI velocity scales the pattern's velocities (with MIDI in on)");

    // ---- settings panel (hidden until the cog is clicked)
    addChildComponent (settingsPanel);
    settingsPanel.addAndMakeVisible (styleBox);
    settingsPanel.addAndMakeVisible (maxNotes);
    settingsPanel.addAndMakeVisible (*keyVelBtn);
    tooltipsBtn = &makeToggle ("TOOLTIPS", orange);
    settingsPanel.addAndMakeVisible (*tooltipsBtn);
    tooltipsBtn->setToggleState (SplishAudioProcessor::getGlobalSetting ("tooltips", 1) != 0, juce::dontSendNotification);
    tooltipsBtn->onClick = [this] { SplishAudioProcessor::setGlobalSetting ("tooltips", tooltipsBtn->getToggleState() ? 1 : 0); };
    tooltipsBtn->setTooltip ("Show hints in the lower right for whatever is under the mouse");
    resetDefaultBtn = &makeToggle ("RESET TO DEFAULT", orange);
    resetDefaultBtn->setClickingTogglesState (false);
    settingsPanel.addAndMakeVisible (*resetDefaultBtn);
    resetDefaultBtn->onClick = [this]
    {
        proc.resetDefaultToFactory();
        presetPicker.setText (PresetPicker::defaultName());
    };
    resetDefaultBtn->setTooltip ("Put the factory settings back as the Default preset and load them (the old default is kept as Default.splish.bak)");
    styleBox.addItemList (SplishTheme::styleNames(), 1);
    styleBox.setSelectedItemIndex (SplishAudioProcessor::getGlobalSetting ("style", 0), juce::dontSendNotification);
    styleBox.onChange = [this]
    {
        SplishAudioProcessor::setGlobalSetting ("style", styleBox.getSelectedItemIndex());
        applyStyle (styleBox.getSelectedItemIndex());
    };
    styleBox.setTooltip ("Visual style, for every Splish instance");
    bindField (maxNotes, SplishID::MaxNotes);
    maxNotes.setMode (ValueField::Mode::Log);
    maxNotes.setLabel ({});
    maxNotes.toText = [] (double v) { return withThousands ((int) v); };
    maxNotes.setTooltip ("Safety limit: Splish never makes more notes than this");

    synthBtn = &makeToggle ("SYNTH", teal);
    {
        // click: a menu of sounds (and Off). The button lights while a sound plays.
        auto att = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (SplishID::SynthOn), [this] (float v)
        {
            synthBtn->setToggleState (v > 0.5f, juce::dontSendNotification);
        });
        auto* onAtt = att.get();
        onAtt->sendInitialUpdate();
        paramAttachments.push_back (std::move (att));
        auto voiceAtt = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (SplishID::SynthVoice), [this] (float v)
        {
            synthBtn->setTooltip ("Preview synth (" + SplishAudioProcessor::synthVoiceNames()[(int) v]
                                  + "). Click to pick a sound or turn it off");
        });
        auto* voiceRaw = voiceAtt.get();
        voiceRaw->sendInitialUpdate();
        paramAttachments.push_back (std::move (voiceAtt));
        buttonParams[synthBtn] = SplishID::SynthOn;
        synthBtn->setClickingTogglesState (false);
        synthBtn->onClick = [this, onAtt, voiceRaw]
        {
            const bool on = proc.apvts.getRawParameterValue (SplishID::SynthOn)->load() > 0.5f;
            const int cur = (int) proc.apvts.getRawParameterValue (SplishID::SynthVoice)->load();
            juce::PopupMenu m;
            m.addItem (1, "Off", true, ! on);
            m.addSeparator();
            const auto names = SplishAudioProcessor::synthVoiceNames();
            for (int i = 0; i < names.size(); ++i)
                m.addItem (10 + i, names[i], true, on && i == cur);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (synthBtn).withMinimumWidth (150),
                             [onAtt, voiceRaw] (int r)
                             {
                                 if (r == 1) onAtt->setValueAsCompleteGesture (0.0f);
                                 else if (r >= 10)
                                 {
                                     voiceRaw->setValueAsCompleteGesture ((float) (r - 10));
                                     onAtt->setValueAsCompleteGesture (1.0f);
                                 }
                             });
        };
    }

    // ---- curve editor tools
    addAndMakeVisible (undoBtn);
    addAndMakeVisible (redoBtn);
    undoBtn.onClick = [this] { if (laneActive()) laneEditor.undo(); else curveEditor.undo(); };
    redoBtn.onClick = [this] { if (laneActive()) laneEditor.redo(); else curveEditor.redo(); };
    resetBtn = &makeToggle ("RESET", orange);
    resetBtn->setClickingTogglesState (false);
    resetBtn->onClick = [this] { if (laneActive()) laneEditor.clear(); else curveEditor.resetActive(); };
    resetBtn->setTooltip ("Reset this curve to its default");
    curveEditor.onHistoryChanged = [this] { updateHistoryButtons(); };
    updateHistoryButtons();

    // curve grid + snap (UI settings, saved with the session)
    for (auto* f : { &gridX, &gridY })
    {
        f->setRange (1.0, 64.0, true);
        f->setLinearPixels (400.0);
        f->setDefault (8.0);
        f->onChange = [this] (double) { proc.setCurveGrid (false, (int) gridX.getValue()); proc.setCurveGrid (true, (int) gridY.getValue());
                                        curveEditor.setGrid ((int) gridX.getValue(), (int) gridY.getValue(), snapBtn->getToggleState());
                                        laneEditor.setGrid ((int) gridX.getValue(), snapBtn->getToggleState()); };
    }
    gridX.setValue (proc.getCurveGrid (false));
    gridY.setValue (proc.getCurveGrid (true));
    gridX.setTooltip ("Grid X: how many columns the curve grid has across the clip");
    gridY.setTooltip ("Grid Y: how many rows the curve grid has");
    snapBtn = &makeToggle ("SNAP", orange);
    snapBtn->setToggleState (proc.getCurveSnap (Pitch), juce::dontSendNotification);
    snapBtn->onClick = [this]
    {
        proc.setCurveSnap (snapTab(), snapBtn->getToggleState());
        curveEditor.setGrid ((int) gridX.getValue(), (int) gridY.getValue(), snapBtn->getToggleState());
        laneEditor.setGrid ((int) gridX.getValue(), snapBtn->getToggleState());
    };
    snapBtn->setTooltip ("Snap nodes to the curve grid. Hold Alt while dragging a node to do the opposite");
    curveEditor.setGrid (proc.getCurveGrid (false), proc.getCurveGrid (true), proc.getCurveSnap (Pitch));
    laneEditor.setGrid (proc.getCurveGrid (false), proc.getCurveSnap (Pitch));

    smooth.setRange (0.0, 100.0, false);
    smooth.setDefault (0.0);
    smooth.toText = [] (double v) { return juce::String ((int) std::round (v)) + " %"; };
    smooth.onGestureBegin = [this] { curveEditor.beginGesture(); };
    smooth.onChange = [this] (double v) { curveEditor.setActiveSmooth (v / 100.0); };
    smooth.setTooltip ("Rounds off corners and steps of this curve");

    // ---- note length tab: legato extend on top of the curve
    bindField (legato, SplishID::Legato);
    legato.toText = [] (double v) { return juce::String (v, 1) + " %"; };
    legato.setTooltip ("Extends every note by this much of the gap to the next note, on top of the curve. Same-pitch notes are cut at the next one");

    // ---- scatter (under the curve editor, scatter tab)
    scUp = &makeToggle ("UP", purple);
    scDown = &makeToggle ("DOWN", purple);
    scBi = &makeToggle ("BIPOLAR", purple);
    bindChoiceButtons ({ scUp, scDown, scBi }, SplishID::ScatterDir);
    bindField (scatterAmount, SplishID::ScatterAmount);
    scatterAmount.setLinearPixels (400.0);
    scatterAmount.toText = [] (double v) { return juce::String ((int) v) + " st"; };
    bindField (scatterChance, SplishID::ScatterChance);
    scatterChance.toText = [] (double v) { return juce::String (v, 1) + " %"; };
    scatterAmount.setAccent (purple);
    scatterChance.setAccent (purple);

    // ---- velocity (under the curve editor, velocity tab): the curve, scattered like pitch
    velUp = &makeToggle ("UP", white);
    velDown = &makeToggle ("DOWN", white);
    velBi = &makeToggle ("BIPOLAR", white);
    bindChoiceButtons ({ velUp, velDown, velBi }, SplishID::VelocityDir);
    bindField (velAmount, SplishID::VelocityAmount);
    velAmount.setLinearPixels (500.0);
    bindField (velChance, SplishID::VelocityChance);
    velChance.toText = [] (double v) { return juce::String (v, 1) + " %"; };
    for (auto* f : { &velAmount, &velChance })
        f->setAccent (white);
    for (auto* b : { velUp, velDown, velBi })
        b->setTooltip ("Velocity scatter direction");
    velAmount.setTooltip ("How far velocity can scatter from the curve");
    velChance.setTooltip ("Chance that a note's velocity is scattered");
    for (auto* b : { scUp, scDown, scBi })
        b->setTooltip ("Pitch scatter direction");
    scatterAmount.setTooltip ("Scatter range: the furthest a note can travel, in semitones (snapped to the scale). The Scatter curve scales it");
    scatterChance.setTooltip ("Scatter amount: share of notes that move. At 100% every note moves somewhere between its own pitch and the range");

    // ---- grid (shared by the piano roll and the curve editor)
    addAndMakeVisible (gridBox);
    gridBox.addItemList (Timeline::gridChoices(), 1);
    timeline.gridChoice = proc.getGridChoice();
    editTimeline.gridChoice = timeline.gridChoice;
    gridBox.setSelectedItemIndex (timeline.gridChoice, juce::dontSendNotification);
    gridBox.onChange = [this]
    {
        timeline.gridChoice = gridBox.getSelectedItemIndex();
        editTimeline.gridChoice = timeline.gridChoice;
        proc.setGridChoice (timeline.gridChoice);
        timeline.changed();
        editTimeline.changed();
    };
    gridBox.setTooltip ("Piano roll grid");
    gridBox.setColour (juce::ComboBox::backgroundColourId, juce::Colours::black.withAlpha (0.6f));
    addAndMakeVisible (fitBtn);
    fitBtn.onClick = [this] { pianoRoll.zoomToFit(); };
    addAndMakeVisible (editFitBtn);
    editFitBtn.onClick = [this] { editTimeline.fit(); };
    editFitBtn.setTooltip ("Zoom out to show the whole clip");

    // ---- curve tabs
    for (int i = 0; i < NumCurves; ++i)
    {
        auto& b = makeToggle (juce::String (curveName ((CurveId) i)).toUpperCase(), curveColour (i));
        b.setClickingTogglesState (false);
        b.onClick = [this, i] { selectTab ((CurveId) i); };
        tabs[(size_t) i] = &b;
    }

    // ---- experimental lanes: chords / arp types over time
    laneTabs[0] = &makeToggle ("CHORDS", blue);
    laneTabs[1] = &makeToggle ("ARP", pink);
    for (int k = 0; k < 2; ++k)
    {
        laneTabs[(size_t) k]->setClickingTogglesState (false);
        laneTabs[(size_t) k]->onClick = [this, k] { selectLane (k); };
        laneTabs[(size_t) k]->setTooltip (k == 0 ? "Experimental: chord changes over time. Empty steps play single notes (or the Arp panel's chord under an Arp step)"
                                                 : "Experimental: arp pattern changes over time, with or without ARP on. Empty steps play no arp");
    }
    // enable lights inside every tab: off bypasses the whole tab
    for (int t = 0; t < NumCurves + 2; ++t)
    {
        auto* tab = t < NumCurves ? tabs[(size_t) t] : laneTabs[(size_t) (t - NumCurves)];
        auto& light = tabLights[(size_t) t];
        tab->addAndMakeVisible (light);
        tab->getProperties().set ("lightPad", 14);
        light.setTooltip ("Turn this tab on or off. Off bypasses everything on it");
        light.onToggle = [this, t] (bool on) { proc.setTabOn (t, on); };
    }
    refreshTabLights();
    addChildComponent (laneEditor);
    laneEditor.onChange = [this] (const StepLane& l)
    {
        proc.setLane (activeLane == 1, l);
        // programming a lane switches it on
        if (! l.steps.empty() && ! proc.getTabOn (kLaneTab0 + activeLane))
        {
            proc.setTabOn (kLaneTab0 + activeLane, true);
            refreshTabLights();
        }
    };
    laneEditor.onHistoryChanged = [this] { updateHistoryButtons(); };
    addChildComponent (laneBrowser);
    laneBrowser.makeItems = [this] { return activeLane == 1 ? arpBrowser.makeItems() : chordBrowser.makeItems(); };
    laneBrowser.getMarked = [this]
    {
        std::vector<bool> m ((size_t) (activeLane == 1 ? (int) ArpType::NumTypes : numChords()), false);
        for (int id : proc.getPalette (activeLane == 1))
            if (id >= 0 && id < (int) m.size()) m[(size_t) id] = true;
        return m;
    };
    laneBrowser.onToggle = [this] (int id, bool on)
    {
        auto pal = proc.getPalette (activeLane == 1);
        pal.erase (std::remove (pal.begin(), pal.end(), id), pal.end());
        if (on) pal.push_back (id);
        std::sort (pal.begin(), pal.end());
        proc.setPalette (activeLane == 1, pal);
        refreshLaneRows();
    };
    laneBrowser.setTooltip ("Pick which ones the lane offers. Click to highlight, click again to remove. Programmed steps stay");

    // ---- scatter tab: Lock chords
    lockChordsBtn = &makeToggle ("LOCK CHORDS", purple);
    bindToggle (*lockChordsBtn, SplishID::LockChords);
    lockChordsBtn->setTooltip ("Scatter whole chords instead of each chord note on its own (by scale steps with the scale on)");

    // ---- lane dice (chords / arp tabs)
    addChildComponent (laneDice);
    laneDice.setTooltip ("Fill the grid steps with random picks from the highlighted ones (some stay empty)");
    laneDice.onClick = [this] { laneEditor.randomise(); };

    // ---- distribution scatter (distribution tab)
    addChildComponent (distScatter);
    bindField (distScatter, SplishID::DistScatter);
    distScatter.toText = [] (double v) { return juce::String (v, 1) + " %"; };
    distScatter.setTooltip ("Moves each note's start at random, up to halfway to its neighbours at 100%. Notes never overlap");
    addChildComponent (shuffle);
    bindField (shuffle, SplishID::Shuffle);
    shuffle.toText = [] (double v) { return juce::String ((int) std::round (v)) + " %"; };
    shuffle.setTooltip ("Shuffle: delays every second note of the chosen resolution. 100% pushes it onto the triplet");
    addChildComponent (shuffleDiv);
    bindCombo (shuffleDiv, SplishID::ShuffleDiv);
    shuffleDiv.setTooltip ("Shuffle resolution: which note value gets swung");
    shuffleDiv.setColour (juce::ComboBox::backgroundColourId, juce::Colours::black.withAlpha (0.6f));

    // ---- Retrigger Pitch (top bar)
    retrigPitchBtn = &makeToggle ("RETRIGGER PITCH", SplishTheme::red);
    retrigPitchBtn->getProperties().set ("frame", true);
    retrigPitchBtn->getProperties().set ("darkText", true);
    bindToggle (*retrigPitchBtn, SplishID::RetrigOn);
    retrigPitchBtn->setTooltip ("Plays the root key, retriggered at the frequency of each note (A = 440 hits a second). For pitched drums or granular sampling");
    addAndMakeVisible (retrigCog);
    retrigCog.setFixedColour (SplishTheme::red);
    retrigCog.setTooltip ("Retrigger Pitch settings: hit length and the highest rate");
    retrigCog.onClick = [this]
    {
        const bool show = ! retrigPanel.isVisible();
        retrigPanel.setVisible (show);
        retrigCog.setToggleState (show, juce::dontSendNotification);
        if (show) retrigPanel.toFront (false);
    };
    addChildComponent (retrigPanel);
    retrigPanel.title = "RETRIGGER PITCH";
    for (auto* f : { &retrigPulse, &retrigMax })
    {
        retrigPanel.addAndMakeVisible (*f);
        f->setLabel ({});
        f->setAccent (SplishTheme::red);
    }
    bindField (retrigPulse, SplishID::RetrigPulse);
    retrigPulse.setMode (ValueField::Mode::Log);
    // shows the rate a hit of this length implies, so the output limit is an informed choice
    const auto hzNote = [] (double hz)
    {
        const int n = (int) std::lround (69.0 + 12.0 * std::log2 (juce::jmax (1.0e-3, hz) / 440.0));
        return juce::String (hz, hz < 100.0 ? 1 : 0) + " Hz, " + juce::String (noteName (juce::jlimit (0, 127, n)));
    };
    retrigPulse.toText = [hzNote] (double v) { return juce::String (v, v < 10.0 ? 2 : 1) + " ms (" + hzNote (1000.0 / juce::jmax (0.01, v)) + ")"; };
    retrigPulse.setTooltip ("Length of each hit (never longer than 90% of the time between hits)");
    bindField (retrigMax, SplishID::RetrigMaxHz);
    retrigMax.setMode (ValueField::Mode::Log);
    retrigMax.toText = [] (double v)
    {
        const int n = (int) std::lround (69.0 + 12.0 * std::log2 (juce::jmax (1.0e-3, v) / 440.0));
        return juce::String ((int) v) + " Hz (" + juce::String (noteName (juce::jlimit (0, 127, n))) + ")";
    };
    retrigMax.setTooltip ("Highest retrigger rate. Higher notes drop by octaves until they fit. Very dense output is thinned evenly to stay safe");

    overlay.setRange (0.0, 100.0, false);
    overlay.setDefault (35.0);
    overlay.setValue (proc.getOverlayOpacity() * 100.0);
    overlay.toText = [] (double v) { return juce::String ((int) std::round (v)) + " %"; };
    overlay.onChange = [this] (double v)
    {
        proc.setOverlayOpacity ((float) v / 100.0f);
        curveEditor.setOverlayOpacity ((float) v / 100.0f);
    };
    overlay.setTooltip ("Opacity of the other curves behind the one you edit");
    curveEditor.setOverlayOpacity (proc.getOverlayOpacity());
    addChildComponent (laneOverlay);
    laneOverlay.setRange (0.0, 100.0, false);
    laneOverlay.setDefault (15.0);
    laneOverlay.setValue (proc.getLaneOverlayOpacity() * 100.0);
    laneOverlay.toText = [] (double v) { return juce::String ((int) std::round (v)) + " %"; };
    laneOverlay.onChange = [this] (double v)
    {
        proc.setLaneOverlayOpacity ((float) v / 100.0f);
        refreshLaneOverlay();
    };
    laneOverlay.setTooltip ("Opacity of the other lane's steps behind the one you edit");

    curveEditor.onCurveChanged = [this] (CurveId id, const Curve& c) { proc.setCurve (id, c); };
    curveEditor.onSelectionChanged = [this] { updateNodeFields(); };

    nodePos.setRange (0.0, 1.0, false);
    nodePos.setLinearPixels (600.0);
    nodePos.toText = [this] (double x) { return timeline.label (x * timeline.length); };
    nodePos.fromText = [this] (const juce::String& t) -> std::optional<double>
    {
        if (! t.containsAnyOf ("0123456789"))
            return std::nullopt;
        if (! timeline.beats)
        {
            const auto ms = parseMs (t.endsWithIgnoreCase ("s") ? t : t + "s");
            return ms ? std::optional<double> (*ms / 1000.0 / timeline.length) : std::nullopt;
        }
        auto parts = juce::StringArray::fromTokens (t, ".", "");
        const double bar = parts[0].getDoubleValue() - 1.0;
        const double beat = parts.size() > 1 ? parts[1].getDoubleValue() - 1.0 : 0.0;
        const double six = parts.size() > 2 ? parts[2].getDoubleValue() - 1.0 : 0.0;
        return (bar * timeline.beatsPerBar + beat + six / 16.0) / timeline.length;
    };
    nodePos.onChange = [this] (double x) { curveEditor.setSelectedNodeX (x); };
    nodePos.onGestureBegin = [this] { curveEditor.beginGesture(); };
    nodeValue.onGestureBegin = [this] { curveEditor.beginGesture(); };

    nodeValue.onChange = [this] (double v) { curveEditor.setSelectedNodeY (curveY (curveEditor.getActive(), v)); };

    selectTab (Distribution);
    {
        std::array<Curve, NumCurves> all;
        for (int i = 0; i < NumCurves; ++i) all[(size_t) i] = proc.getCurve ((CurveId) i);
        curveEditor.setCurves (all);
    }

    nodePos.setTooltip ("Position of the selected node");
    nodeValue.setTooltip ("Value of the selected node");
    noteMin.setTooltip ("Lowest note Splish will output. Notes fold by octaves into the range");
    noteMax.setTooltip ("Highest note Splish will output");
    for (int i = 0; i < NumCurves; ++i)
        tabs[(size_t) i]->setTooltip ("Edit the " + juce::String (curveName ((CurveId) i)) + " curve");
    syncBtn->setTooltip ("Clip length follows the host tempo");
    timeBtn->setTooltip ("Clip length in milliseconds or seconds");
    scaleBtn->setTooltip ("Snap notes to the scale");
    scaleBox.setTooltip ("Scale");
    arpBtn->setTooltip ("Arpeggiate each note through the chord (turns CHORD on)");
    chordBtn->setTooltip ("Play every note as a chord of the chosen type. With ARP on, the arp plays this chord");
    arpPreview.setTooltip ("How the arp pattern walks through the chord");
    kfOff->setTooltip ("Ignore incoming MIDI");
    addAndMakeVisible (hintBar);
    addMouseListener (this, true);

    for (auto& b : buttons)
    {
        const auto c = b->findColour (juce::TextButton::buttonOnColourId);
        const juce::Colour palette[] = { orange, blue, teal, purple, pink, white };
        for (int i = 0; i < 6; ++i)
            if (c == palette[i]) accentRoles.push_back ({ b.get(), i });
    }
    {
        const int style = SplishAudioProcessor::getGlobalSetting ("style", 0);
        SplishTheme::applyStyle (style);
        lnf.refresh();
        applyAccents();
        sendLookAndFeelChange();
    }

    setResizable (true, true);
    setResizeLimits (1000, 680, 3200, 2200);
    setSize (1400, 900);

    refreshFromPattern();
    startTimerHz (30);
}

SplishAudioProcessorEditor::~SplishAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
juce::TextButton& SplishAudioProcessorEditor::makeToggle (const juce::String& buttonText, juce::Colour accent)
{
    auto b = std::make_unique<juce::TextButton> (buttonText);
    b->setColour (juce::TextButton::buttonOnColourId, accent);
    b->setClickingTogglesState (true);
    addAndMakeVisible (*b);
    buttons.push_back (std::move (b));
    return *buttons.back();
}

void SplishAudioProcessorEditor::bindToggle (juce::TextButton& b, const juce::String& id)
{
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id), b));
    buttonParams[&b] = id;
}

void SplishAudioProcessorEditor::bindChoiceButtons (std::vector<juce::TextButton*> bs, const juce::String& id)
{
    auto* param = proc.apvts.getParameter (id);
    auto att = std::make_unique<juce::ParameterAttachment> (*param, [this, bs] (float v)
    {
        for (int i = 0; i < (int) bs.size(); ++i)
            bs[(size_t) i]->setToggleState ((int) std::round (v) == i, juce::dontSendNotification);
        updateVisibility();
    });
    auto* raw = att.get();
    for (int i = 0; i < (int) bs.size(); ++i)
    {
        bs[(size_t) i]->setClickingTogglesState (false);
        bs[(size_t) i]->onClick = [raw, i] { raw->setValueAsCompleteGesture ((float) i); };
        buttonParams[bs[(size_t) i]] = id;
    }
    raw->sendInitialUpdate();
    paramAttachments.push_back (std::move (att));
}

void SplishAudioProcessorEditor::bindCombo (juce::ComboBox& box, const juce::String& id)
{
    auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id));
    jassert (param != nullptr);
    box.addItemList (param->choices, 1);
    comboAttachments.push_back (std::make_unique<juce::ComboBoxParameterAttachment> (*param, box));
}

void SplishAudioProcessorEditor::bindField (ValueField& f, const juce::String& id)
{
    fieldAttachments.push_back (std::make_unique<FieldAttachment> (*proc.apvts.getParameter (id), f));
}

//==============================================================================
void SplishAudioProcessorEditor::selectLane (int lane)
{
    activeLane = lane;
    for (int i = 0; i < NumCurves; ++i)
        tabs[(size_t) i]->setToggleState (false, juce::dontSendNotification);
    for (int k = 0; k < 2; ++k)
        if (laneTabs[(size_t) k] != nullptr)
            laneTabs[(size_t) k]->setToggleState (k == lane, juce::dontSendNotification);
    laneBrowser.title = lane == 1 ? "Arp patterns for the lane" : "Chords for the lane";
    laneBrowser.setSelected (-1, lane == 1 ? "ARP PATTERNS..." : "CHORDS...");
    laneEditor.setLane (proc.getLane (lane == 1));
    refreshLaneRows();
    refreshSnap();
    curveEditor.setVisible (false);
    laneEditor.setVisible (true);
    updateHistoryButtons();
    updateVisibility();
}

void SplishAudioProcessorEditor::refreshTabLights()
{
    for (int t = 0; t < NumCurves + 2; ++t)
    {
        tabLights[(size_t) t].setOn (proc.getTabOn (t));
        tabLights[(size_t) t].colour = t < NumCurves ? curveColour (t) : (t == NumCurves ? blue : pink);
        tabLights[(size_t) t].repaint();
    }
}

int SplishAudioProcessorEditor::snapTab() const
{
    return activeLane >= 0 ? 100 + activeLane : (int) curveEditor.getActive();
}

void SplishAudioProcessorEditor::refreshSnap()
{
    if (snapBtn == nullptr) return;
    const bool on = proc.getCurveSnap (snapTab());
    snapBtn->setToggleState (on, juce::dontSendNotification);
    curveEditor.setGrid ((int) gridX.getValue(), (int) gridY.getValue(), on);
    laneEditor.setGrid ((int) gridX.getValue(), on);
}

void SplishAudioProcessorEditor::refreshLaneRows()
{
    const bool arp = activeLane == 1;
    laneEditor.setRows (proc.getPalette (arp),
                        [arp] (int id) { return arp ? juce::String (arpTypeName ((ArpType) juce::jlimit (0, (int) ArpType::NumTypes - 1, id)))
                                                    : juce::String (chord (id).title); },
                        arp ? pink : blue);
    refreshLaneOverlay();
}

void SplishAudioProcessorEditor::refreshLaneOverlay()
{
    if (! laneActive()) return;
    const bool arp = activeLane == 1;
    laneEditor.setOverlay (proc.getLane (! arp), arp ? blue : pink, proc.getLaneOverlayOpacity());
}

void SplishAudioProcessorEditor::selectTab (CurveId id)
{
    activeLane = -1;
    for (int k = 0; k < 2; ++k)
        if (laneTabs[(size_t) k] != nullptr)
            laneTabs[(size_t) k]->setToggleState (false, juce::dontSendNotification);
    laneEditor.setVisible (false);
    curveEditor.setVisible (true);
    for (int i = 0; i < NumCurves; ++i)
        tabs[(size_t) i]->setToggleState (i == id, juce::dontSendNotification);
    curveEditor.setActive (id);
    refreshSnap();

    switch (id)
    {
        case Pitch:    nodeValue.setRange (0.0, 127.0, true); nodeValue.toText = [] (double v) { return juce::String (noteName ((int) v)); }; nodeValue.fromText = parseNote; break;
        case Velocity:
        case ModWheel: nodeValue.setRange (0.0, 127.0, true); nodeValue.toText = [] (double v) { return juce::String ((int) v); }; nodeValue.fromText = nullptr; break;
        case PitchBend: nodeValue.setRange (-100.0, 100.0, false); nodeValue.toText = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " %"; }; nodeValue.fromText = nullptr; break;
        default:       nodeValue.setRange (0.0, 100.0, false); nodeValue.toText = [] (double v) { return juce::String (v, 1) + " %"; }; nodeValue.fromText = nullptr; break;
    }
    nodeValue.setAccent (curveColour (id));
    nodePos.setAccent (curveColour (id));
    updateNodeFields();
    updateVisibility();
}

void SplishAudioProcessorEditor::updateNodeFields()
{
    const int sel = curveEditor.getSelectedNode();
    const auto& c = curveEditor.activeCurve();
    const bool has = sel >= 0 && sel < (int) c.nodes.size();
    nodePos.setEnabled (has && sel > 0 && sel + 1 < (int) c.nodes.size());
    nodeValue.setEnabled (has);
    nodePos.setAlpha (nodePos.isEnabled() ? 1.0f : 0.4f);
    nodeValue.setAlpha (has ? 1.0f : 0.4f);
    if (has)
    {
        nodePos.setValue (c.nodes[(size_t) sel].x);
        nodeValue.setValue (curveValue (curveEditor.getActive(), c.nodes[(size_t) sel].y));
    }
    nodePos.repaint();
    nodeValue.repaint();
    if (! smooth.isEditing())
        smooth.setValue (c.smooth * 100.0);
}

void SplishAudioProcessorEditor::updateVisibility()
{
    if (syncBtn == nullptr || timeBtn == nullptr || manualBtn == nullptr)
        return;
    const bool sync = proc.apvts.getRawParameterValue (SplishID::LengthMode)->load() < 0.5f;
    syncLength.setVisible (sync);
    timeLength.setVisible (! sync);
    {
        const bool manual = proc.apvts.getRawParameterValue (SplishID::LengthManual)->load() > 0.5f;
        manualBtn->setToggleState (manual, juce::dontSendNotification);
        syncBtn->setToggleState (! manual && sync, juce::dontSendNotification);
        timeBtn->setToggleState (! manual && ! sync, juce::dontSendNotification);
        scanKnob.setVisible (true);
        scanKnob.setEnabled (manual);
        scanKnob.setAlpha (manual ? 1.0f : 0.35f);
    }
    if (tripBtn != nullptr) tripBtn->setVisible (sync);
    if (dotBtn != nullptr) dotBtn->setVisible (sync);

    const bool scatterTab = curveEditor.getActive() == Scatter;
    for (juce::Component* c : { (juce::Component*) scUp, (juce::Component*) scDown, (juce::Component*) scBi,
                                (juce::Component*) &scatterAmount, (juce::Component*) &scatterChance })
        if (c != nullptr) c->setVisible (scatterTab);

    const bool velocityTab = curveEditor.getActive() == Velocity;
    for (juce::Component* c : { (juce::Component*) velUp, (juce::Component*) velDown, (juce::Component*) velBi,
                                (juce::Component*) &velAmount, (juce::Component*) &velChance })
        if (c != nullptr) c->setVisible (velocityTab);
    legato.setVisible (curveEditor.getActive() == NoteLength);
    distScatter.setVisible (curveEditor.getActive() == Distribution);
    shuffle.setVisible (curveEditor.getActive() == Distribution);
    shuffleDiv.setVisible (curveEditor.getActive() == Distribution);

    // lane tabs: the lane editor replaces the curve editor and its curve-only controls
    if (laneActive())
    {
        for (juce::Component* c : { (juce::Component*) scUp, (juce::Component*) scDown, (juce::Component*) scBi,
                                    (juce::Component*) &scatterAmount, (juce::Component*) &scatterChance,
                                    (juce::Component*) velUp, (juce::Component*) velDown, (juce::Component*) velBi,
                                    (juce::Component*) &velAmount, (juce::Component*) &velChance, (juce::Component*) &legato,
                                    (juce::Component*) &distScatter, (juce::Component*) &shuffle, (juce::Component*) &shuffleDiv, (juce::Component*) &nodePos, (juce::Component*) &nodeValue,
                                    (juce::Component*) &gridY, (juce::Component*) &smooth, (juce::Component*) &overlay })
            if (c != nullptr) c->setVisible (false);
    }
    else
    {
        for (juce::Component* c : { (juce::Component*) &nodePos, (juce::Component*) &nodeValue, (juce::Component*) &gridY,
                                    (juce::Component*) &smooth, (juce::Component*) &overlay })
            c->setVisible (true);
    }
    laneBrowser.setVisible (laneActive());
    laneDice.setVisible (laneActive());
    laneOverlay.setVisible (laneActive());
    if (lockChordsBtn != nullptr) lockChordsBtn->setVisible (! laneActive() && curveEditor.getActive() == Scatter);
}

//==============================================================================
void SplishAudioProcessorEditor::timerCallback()
{
    if (proc.getPatternVersion() != seenVersion)
        refreshFromPattern();
    const double ph = proc.getPlayheadFraction();
    pianoRoll.setPlayhead (ph);
    curveEditor.setPlayhead (ph);
    laneEditor.setPlayhead (ph);
    updateHint();
}

void SplishAudioProcessorEditor::updateHint()
{
    // the hint bar shows the hint of whatever is under the mouse
    juce::String hint;
    if (tooltipsBtn != nullptr && ! tooltipsBtn->getToggleState())
    {
        hintBar.setHint ({});
        return;
    }
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c != nullptr && (c == this || isParentOf (c)))
        for (; c != nullptr && c != this; c = c->getParentComponent())
            if (auto* tc = dynamic_cast<juce::TooltipClient*> (c))
                if (hint = tc->getTooltip(); hint.isNotEmpty())
                    break;
    hintBar.setHint (hint);
}

void SplishAudioProcessorEditor::applyStyle (int style)
{
    SplishTheme::applyStyle (style);
    lnf.refresh();
    applyAccents();
    sendLookAndFeelChange();
    repaint();
}

void SplishAudioProcessorEditor::applyAccents()
{
    const juce::Colour palette[] = { orange, blue, teal, purple, pink, white };
    for (auto [b, role] : accentRoles)
        b->setColour (juce::TextButton::buttonOnColourId, palette[role]);
    for (int i = 0; i < NumCurves; ++i)
        tabs[(size_t) i]->setColour (juce::TextButton::buttonOnColourId, curveColour (i));
    scatterAmount.setAccent (purple);
    scatterChance.setAccent (purple);
    for (auto* f : { &velAmount, &velChance })
        f->setAccent (white);
    nodeValue.setAccent (curveColour (curveEditor.getActive()));
    nodePos.setAccent (curveColour (curveEditor.getActive()));
    for (auto& a : paramAttachments)
        a->sendInitialUpdate();   // e.g. Retrigger / Latch colours
}

void SplishAudioProcessorEditor::toggleSettings()
{
    const bool show = ! settingsPanel.isVisible();
    settingsPanel.setVisible (show);
    cog.setToggleState (show, juce::dontSendNotification);
    if (show)
        settingsPanel.toFront (false);
}

void SplishAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    if (settingsPanel.isVisible() && e.eventComponent != &cog
        && e.eventComponent != &settingsPanel && ! settingsPanel.isParentOf (e.eventComponent))
    {
        // a ComboBox list is a separate window: leave the panel open for it
        if (e.eventComponent != nullptr && e.eventComponent->getTopLevelComponent() == getTopLevelComponent())
            toggleSettings();
    }
    if (retrigPanel.isVisible() && e.eventComponent != &retrigCog
        && e.eventComponent != &retrigPanel && ! retrigPanel.isParentOf (e.eventComponent)
        && e.eventComponent != nullptr && e.eventComponent->getTopLevelComponent() == getTopLevelComponent())
    {
        retrigPanel.setVisible (false);
        retrigCog.setToggleState (false, juce::dontSendNotification);
    }
    for (auto* b : { &chordBrowser, &arpBrowser, &laneBrowser })
        if (b->isOpen() && e.eventComponent != b && ! b->popupContains (e.eventComponent))
            b->close();
    // clicking anywhere else closes open fields and the preset list
    ValueField::dismissAllFor (e.eventComponent);
    if (presetPicker.isOpen() && e.eventComponent != &presetPicker && ! presetPicker.popupContains (e.eventComponent))
        presetPicker.close();
}

void SplishAudioProcessorEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    // double-click a toggle: back to its default
    auto* b = dynamic_cast<juce::Button*> (e.eventComponent);
    const auto it = b != nullptr ? buttonParams.find (b) : buttonParams.end();
    if (it == buttonParams.end())
        return;
    if (auto* param = proc.apvts.getParameter (it->second))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
}

void SplishAudioProcessorEditor::refreshFromPattern()
{
    seenVersion = proc.getPatternVersion();
    pattern = proc.getLatestPattern();
    const auto params = proc.snapshotParams();
    const auto host = proc.getHostInfo();

    if (pattern != nullptr)
    {
        timeline.bpm = host.bpm;
        timeline.setClip (pattern->clip.length, pattern->clip.beats, host.beatsPerBar, params.triplets, params.dotted);
        editTimeline.bpm = host.bpm;
        editTimeline.setClip (pattern->clip.length, pattern->clip.beats, host.beatsPerBar, params.triplets, params.dotted);
        pianoRoll.setPattern (pattern);
    }
    pianoRoll.setScale (params.rootNote, params.scaleEnabled ? scaleMask (params.scaleIndex) : (std::uint16_t) 0);

    std::array<Curve, NumCurves> all;
    for (int i = 0; i < NumCurves; ++i) all[(size_t) i] = proc.getCurve ((CurveId) i);
    curveEditor.setCurves (all);
    refreshTabLights();
    updateNodeFields();

    // the note count shown depends on length / triplets / dotted
    if (params.lengthMode == LengthMode::Sync)
    {
        const double beats = syncLengthBeats (params.syncLengthIndex, host.beatsPerBar);
        const int cap = params.maxNotes;
        noteCount.options = [beats, cap, trip = params.triplets, dot = params.dotted]
        {
            std::vector<ValueField::Option> o;
            for (const auto& c : syncCountOptions (beats, trip, dot, cap))
                o.push_back ({ (double) c.count, withThousands (c.count) + "  (" + juce::String (c.division) + ")" });
            return o;
        };
        const bool trip = params.triplets, dot = params.dotted;
        auto stepper = [this, beats, cap, trip, dot] (double v, int steps)
        {
            const auto opts = syncCountOptions (beats, trip, dot, cap);
            if (opts.empty()) return v;
            auto params2 = proc.snapshotParams();
            params2.noteCount = (int) v;
            const int current = resolveClip (params2, proc.getHostInfo()).count;
            int idx = 0;
            for (int i = 0; i < (int) opts.size(); ++i)
                if (opts[(size_t) i].count == current) idx = i;
            return (double) opts[(size_t) juce::jlimit (0, (int) opts.size() - 1, idx + steps)].count;
        };
        noteCount.stepper = stepper;
    }
    else
    {
        noteCount.stepper = nullptr;
        noteCount.options = nullptr;
    }
    noteCount.repaint();
    curveEditor.setPattern (pattern);
    if (laneActive())
    {
        laneEditor.setLane (proc.getLane (activeLane == 1));
        refreshLaneOverlay();
    }
    arpPreview.setPattern (params.arpType, chord (params.chordIndex).numTones * params.octaveSteps, params.arpEnabled);
    updateVisibility();
}

void SplishAudioProcessorEditor::setupCountField (ValueField& f)
{
    f.setMode (ValueField::Mode::Log);
    f.toText = [this] (double v)
    {
        auto params = proc.snapshotParams();
        if (params.lengthMode == LengthMode::Time)
            return withThousands (juce::jmin ((int) v, params.maxNotes));
        params.noteCount = (int) v;
        const auto c = resolveClip (params, proc.getHostInfo());
        return withThousands (c.count) + "  (" + juce::String (c.division) + ")";
    };
    f.stepper = nullptr;
    f.fromText = [] (const juce::String& t) -> std::optional<double>
    {
        auto s2 = t.removeCharacters (" ,.");
        if (! s2.containsAnyOf ("0123456789")) return std::nullopt;
        return s2.getDoubleValue();
    };
}

void SplishAudioProcessorEditor::savePreset()
{
    auto folder = SplishAudioProcessor::presetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save Splish preset", folder.getChildFile ("New preset.splish"), "*.splish");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();
                              if (file == juce::File()) return;
                              file = file.withFileExtension ("splish");
                              if (proc.savePreset (file))
                                  presetPicker.setText (file.getFileNameWithoutExtension());
                          });
}

void SplishAudioProcessorEditor::loadPresetFromFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load Splish preset", SplishAudioProcessor::presetFolder(), "*.splish");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file.existsAsFile() && proc.loadPreset (file))
                                  presetPicker.setText (file.getFileNameWithoutExtension());
                          });
}

void SplishAudioProcessorEditor::updateHistoryButtons()
{
    undoBtn.setEnabled (laneActive() ? laneEditor.canUndo() : curveEditor.canUndo());
    redoBtn.setEnabled (laneActive() ? laneEditor.canRedo() : curveEditor.canRedo());
}

void SplishAudioProcessorEditor::setManual (bool on)
{
    if (auto* prm = proc.apvts.getParameter (SplishID::LengthManual); prm != nullptr && (prm->getValue() > 0.5f) != on)
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
        prm->endChangeGesture();
    }
}

void SplishAudioProcessorEditor::switchLengthMode (bool toTime)
{
    auto* mode = proc.apvts.getParameter (SplishID::LengthMode);
    const bool isTime = mode->getValue() > 0.5f;
    if (isTime == toTime)
        return;

    const auto host = proc.getHostInfo();
    const auto params = proc.snapshotParams();
    if (toTime)
    {
        const double beats = syncLengthBeats (params.syncLengthIndex, host.beatsPerBar);
        auto* ms = proc.apvts.getParameter (SplishID::TimeLength);
        ms->beginChangeGesture();
        ms->setValueNotifyingHost (ms->convertTo0to1 ((float) (beats * 60000.0 / host.bpm)));
        ms->endChangeGesture();
    }
    else
    {
        const double beats = params.timeLengthMs / 60000.0 * host.bpm;
        int best = 0;
        double bestD = 1e18;
        for (int i = 0; i < (int) syncLengths().size(); ++i)
        {
            const double d = std::abs (std::log (syncLengthBeats (i, host.beatsPerBar) / juce::jmax (1e-9, beats)));
            if (d < bestD) { bestD = d; best = i; }
        }
        auto* len = proc.apvts.getParameter (SplishID::SyncLength);
        len->beginChangeGesture();
        len->setValueNotifyingHost (len->convertTo0to1 ((float) best));
        len->endChangeGesture();
    }
    mode->beginChangeGesture();
    mode->setValueNotifyingHost (toTime ? 1.0f : 0.0f);
    mode->endChangeGesture();
}

void SplishAudioProcessorEditor::dragClipOut()
{
    auto p = proc.getLatestPattern();
    if (p == nullptr || p->notes.empty())
        return;
    const auto host = proc.getHostInfo();
    const auto file = SplishMidi::writeTempFile (*p, host.bpm, host.beatsPerBar);
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

//==============================================================================
void SplishAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    // the light: slightly left of centre, above the window
    {
        const auto w = (float) getWidth(), h = (float) getHeight();
        juce::ColourGradient light (juce::Colours::white.withAlpha (0.045f), w * 0.45f, -h * 0.15f,
                                    juce::Colours::white.withAlpha (0.0f), w * 0.45f, h * 0.9f, true);
        g.setGradientFill (light);
        g.fillAll();
    }

    auto raisedPanel = [&g] (juce::Rectangle<int> r, float corner, float depth)
    {
        const auto rf = r.toFloat();
        dropShadow (g, rf, corner, depth);
        g.setColour (panel);
        g.fillRoundedRectangle (rf, corner);
        // lit from above: a touch lighter at the top, darker toward the bottom (any palette)
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.05f), 0.0f, rf.getY(),
                                                 shadow.withAlpha (0.16f * shadowAlpha), 0.0f, rf.getBottom(), false));
        g.fillRoundedRectangle (rf, corner);
        g.setColour (juce::Colours::white.withAlpha (0.05f));   // lit top edge
        g.drawHorizontalLine (r.getY(), rf.getX() + corner, rf.getRight() - corner);
    };
    raisedPanel (controlsPanel, 4.0f, 6.0f);
    raisedPanel (curvePanel, 4.0f, 6.0f);
    raisedPanel (topBar, 0.0f, 8.0f);

    MiuLogo::draw (g, logoArea.toFloat(), white);

    {
        const auto tf = titleFont (36.0f);
        const auto ta = titleArea.toFloat();
        juce::GlyphArrangement ga;
        ga.addFittedText (tf, "SPLISH", ta.getX(), ta.getY(), ta.getWidth(), ta.getHeight(), juce::Justification::centredLeft, 1);
        juce::Path p;
        ga.createPath (p);
        const auto b = p.getBounds();
        // splash drops (like the 💦 emoji), drawn so they match the title on every system
        auto drop = [] (juce::Path& d, float cx, float cy, float r, float angle)
        {
            juce::Path one;
            one.startNewSubPath (0.0f, -r * 2.1f);
            one.cubicTo (r * 0.35f, -r * 1.3f, r, -r * 0.65f, r, 0.0f);
            one.addCentredArc (0.0f, 0.0f, r, r, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, false);
            one.cubicTo (-r, -r * 0.65f, -r * 0.35f, -r * 1.3f, 0.0f, -r * 2.1f);
            one.closeSubPath();
            d.addPath (one, juce::AffineTransform::rotation (angle).translated (cx, cy));
        };
        const float h = b.getHeight();
        const float dx = b.getRight() + h * 0.2f, dy = b.getCentreY();
        const float tail = -2.36f;   // tips trail toward the lower left, drops fly up and right
        drop (p, dx + h * 0.28f, dy + h * 0.18f, h * 0.23f, tail);
        drop (p, dx + h * 0.80f, dy - h * 0.12f, h * 0.18f, tail);
        drop (p, dx + h * 0.38f, dy - h * 0.36f, h * 0.11f, tail);
        const auto pb = p.getBounds();
        g.setColour (shadow.withAlpha (0.45f * shadowAlpha));
        g.fillPath (p, juce::AffineTransform::translation (shadowDir().x * 2.0f, shadowDir().y * 2.0f));
        g.setGradientFill (juce::ColourGradient (teal, pb.getX(), pb.getY(), blue, pb.getRight(), pb.getBottom(), false));
        g.fillPath (p);
    }
    // section labels in the controls panel
    g.setFont (font (13.0f, true));
    const int rowH = (controlsPanel.getHeight() - 20) / 5;
    const char* names[] = { "LENGTH", "NOTES", "KEY", "ARP", "MIDI IN" };
    const juce::Colour cols[] = { orange, blue, teal, pink, purple };
    // engraved dividers between the rows: a shadow line with a lit line under it
    for (int i = 1; i < 5; ++i)
    {
        const int y = controlsPanel.getY() + 10 + i * rowH;
        const float x0 = (float) controlsPanel.getX() + 10.0f, x1 = (float) controlsPanel.getRight() - 10.0f;
        g.setColour (shadow.withAlpha (0.8f * shadowAlpha));
        g.drawHorizontalLine (y - 1, x0, x1);
        g.drawHorizontalLine (y, x0, x1);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.drawHorizontalLine (y + 1, x0, x1);
    }
    for (int i = 0; i < 5; ++i)
    {
        auto r = juce::Rectangle<int> (controlsPanel.getX() + 12, controlsPanel.getY() + 10 + i * rowH, 70, rowH);
        g.setColour (cols[i]);
        g.fillRect (r.getX(), r.getCentreY() - 8, 3, 16);
        g.setColour (text);
        g.drawText (names[i], r.withTrimmedLeft (9), juce::Justification::centredLeft);
    }
}

void SplishAudioProcessorEditor::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (56);
    {
        auto t = topBar.reduced (12, 8);
        cog.setBounds (t.removeFromRight (36));
        t.removeFromRight (4);
        dice.setBounds (t.removeFromRight (40));
        t.removeFromRight (6);
        seed.setBounds (t.removeFromRight (90));
        t.removeFromRight (12);
        synthBtn->setBounds (t.removeFromRight (76));
        t.removeFromRight (10);
        redoBtn.setBounds (t.removeFromRight (34));
        t.removeFromRight (2);
        undoBtn.setBounds (t.removeFromRight (34));

        logoArea = t.removeFromLeft (96).withSizeKeepingCentre (96, 22);
        t.removeFromLeft (14);
        titleArea = t.removeFromLeft (176);
        t.removeFromLeft (14);
        dragMidi.setBounds (t.removeFromLeft (130).reduced (0, 2));
        t.removeFromLeft (24);
        presetPicker.setBounds (t.removeFromLeft (220).reduced (0, 4));
        t.removeFromLeft (6);
        saveBtn->setBounds (t.removeFromLeft (60).reduced (0, 4));
        t.removeFromLeft (6);
        loadBtn->setBounds (t.removeFromLeft (60).reduced (0, 4));
        t.removeFromLeft (16);
        retrigPitchBtn->setBounds (t.removeFromLeft (150).reduced (0, 4));
        t.removeFromLeft (4);
        retrigCog.setBounds (t.removeFromLeft (32));
    }

    r.reduce (8, 0);
    hintStrip = r.removeFromBottom (24);
    const int bottomH = juce::jlimit (280, 420, (int) (getHeight() * 0.40));
    auto bottom = r.removeFromBottom (bottomH);
    r.removeFromBottom (8);
    r.removeFromTop (8);
    pianoRoll.setBounds (r);
    {
        // overlays in the piano roll: grid top-left, note range bottom-left
        auto pr = r.reduced (8).withTrimmedLeft (PianoRoll::keyboardWidth);
        auto gridRow = pr.withTrimmedTop (PianoRoll::rulerHeight).removeFromTop (26);
        gridBox.setBounds (gridRow.removeFromLeft (104));
        gridRow.removeFromLeft (4);
        fitBtn.setBounds (gridRow.removeFromLeft (26));
        auto bottomRow = pr.removeFromBottom (36);
        rangeBox.setBounds (bottomRow.removeFromLeft (196));
        auto rb = rangeBox.getLocalBounds();
        noteMin.setBounds (rb.removeFromLeft ((rb.getWidth() - 6) / 2));
        rb.removeFromLeft (6);
        noteMax.setBounds (rb);
    }

    {
        // settings panel under the cog
        const int w = 300, rowH = 40;
        settingsPanel.setBounds (juce::Rectangle<int> (w, 30 + 5 * rowH + 24)
                                     .withPosition (cog.getRight() - w + 6, topBar.getBottom() - 4));
        auto sp = settingsPanel.getLocalBounds().reduced (18).withTrimmedTop (24);
        settingsPanel.labels.clear();
        auto addRow = [&] (const juce::String& label, juce::Component& c)
        {
            auto rr = sp.removeFromTop (rowH).reduced (0, 4);
            settingsPanel.labels.push_back ({ label, rr.removeFromLeft (100) });
            c.setBounds (rr);
        };
        addRow ("Visual style", styleBox);
        addRow ("Max notes", maxNotes);
        addRow ("MIDI in", *keyVelBtn);
        addRow ("Hints", *tooltipsBtn);
        addRow ("Default preset", *resetDefaultBtn);
    }

    {
        const int w = 360, rowH = 40;
        retrigPanel.setBounds (juce::Rectangle<int> (w, 30 + 2 * rowH + 24)
                                   .withPosition (retrigCog.getX() - 20, topBar.getBottom() - 4));
        auto sp = retrigPanel.getLocalBounds().reduced (18).withTrimmedTop (24);
        retrigPanel.labels.clear();
        auto addRow = [&] (const juce::String& label, juce::Component& comp)
        {
            auto rr = sp.removeFromTop (rowH).reduced (0, 4);
            retrigPanel.labels.push_back ({ label, rr.removeFromLeft (100) });
            comp.setBounds (rr);
        };
        addRow ("Hit length", retrigPulse);
        addRow ("Max rate", retrigMax);
    }

    controlsPanel = bottom.removeFromLeft (juce::jlimit (460, 600, (int) (getWidth() * 0.36)));
    bottom.removeFromLeft (8);
    curvePanel = bottom;
    hintBar.setBounds (hintStrip.withLeft (curvePanel.getX()).reduced (2, 0).withTrimmedRight (26));   // clear of the resize handle

    // controls
    {
        auto c = controlsPanel.reduced (12, 10);
        const int rowH = c.getHeight() / 5;
        const int fieldH = juce::jmin (42, rowH - 8);
        auto row = [&] { auto x = c.removeFromTop (rowH).withSizeKeepingCentre (c.getWidth(), fieldH); x.removeFromLeft (80); return x; };

        auto lr = row();
        auto modes = lr.removeFromLeft (120);
        syncBtn->setBounds (modes.removeFromLeft (58));
        modes.removeFromLeft (4);
        timeBtn->setBounds (modes);
        lr.removeFromLeft (8);
        scanKnob.setBounds (lr.removeFromRight (lr.getHeight()).expanded (2));
        lr.removeFromRight (4);
        manualBtn->setBounds (lr.removeFromRight (64));
        lr.removeFromRight (6);
        syncLength.setBounds (lr);
        timeLength.setBounds (lr);

        auto nr = row();
        dotBtn->setBounds (nr.removeFromRight (52));
        nr.removeFromRight (4);
        tripBtn->setBounds (nr.removeFromRight (52));
        nr.removeFromRight (8);
        noteCount.setBounds (nr);

        auto kr = row();
        root.setBounds (kr.removeFromLeft (80));
        kr.removeFromLeft (8);
        scaleBtn->setBounds (kr.removeFromLeft (64));
        kr.removeFromLeft (8);
        scaleBox.setBounds (kr);

        auto ar = row();
        chordBtn->setBounds (ar.removeFromLeft (56));
        ar.removeFromLeft (4);
        arpBtn->setBounds (ar.removeFromLeft (42));
        ar.removeFromLeft (6);
        chordBrowser.setBounds (ar.removeFromLeft (90));
        ar.removeFromLeft (6);
        octaves.setBounds (ar.removeFromLeft (44));
        ar.removeFromLeft (6);
        arpBrowser.setBounds (ar.removeFromLeft (108));
        ar.removeFromLeft (6);
        arpPreview.setBounds (ar);
        arpPreview.setVisible (ar.getWidth() >= 24);

        auto mr = row();
        const int bw = (mr.getWidth() - 3 * 4) / 4;
        for (auto* b : { kfOff, kfOn, retrigBtn, holdBtn })
        {
            b->setBounds (mr.removeFromLeft (b == retrigBtn ? bw + 24 : bw - 8));
            mr.removeFromLeft (4);
        }
    }

    // curves
    {
        auto c = curvePanel.reduced (10, 8);
        auto tabRow = c.removeFromTop (28);
        c.removeFromTop (6);
        auto tools = c.removeFromTop (30);
        overlay.setBounds (tools.removeFromRight (120));
        laneOverlay.setBounds (overlay.getBounds());
        resetBtn->setBounds (tools.removeFromLeft (70).reduced (0, 3));
        tools.removeFromLeft (4);
        editFitBtn.setBounds (tools.removeFromLeft (30).reduced (2, 2));
        tools.removeFromLeft (8);
        gridX.setBounds (tools.removeFromLeft (92));
        tools.removeFromLeft (6);
        gridY.setBounds (tools.removeFromLeft (92));
        tools.removeFromLeft (6);
        snapBtn->setBounds (tools.removeFromLeft (60).reduced (0, 3));
        tools.removeFromLeft (12);
        smooth.setBounds (tools.withWidth (110));
        laneBrowser.setBounds (tools.withWidth (200).reduced (0, 1));
        laneDice.setBounds (tools.withTrimmedLeft (206).withWidth (32));
        lockChordsBtn->setBounds (tools.withTrimmedLeft (122).withWidth (110).reduced (0, 3));

        // tab order: the note curves, the lanes, then the controller curves
        const int tw = tabRow.getWidth() / (NumCurves + 2);
        for (auto* b : { tabs[Distribution], tabs[NoteLength], tabs[Pitch], tabs[Scatter], tabs[ArpAmount], tabs[Velocity],
                         laneTabs[0], laneTabs[1], tabs[PitchBend], tabs[ModWheel] })
            b->setBounds (tabRow.removeFromLeft (tw).reduced (2, 0));
        for (int t = 0; t < NumCurves + 2; ++t)
        {
            auto* tab = t < NumCurves ? tabs[(size_t) t] : laneTabs[(size_t) (t - NumCurves)];
            tabLights[(size_t) t].setBounds (2, 0, 14, tab->getHeight());
        }

        c.removeFromTop (6);
        auto fieldRow = c.removeFromBottom (40);
        c.removeFromBottom (6);
        curveEditor.setBounds (c);
        laneEditor.setBounds (c);
        editorArea = c;

        nodePos.setBounds (fieldRow.removeFromLeft (150));
        fieldRow.removeFromLeft (8);
        nodeValue.setBounds (fieldRow.removeFromLeft (150));
        fieldRow.removeFromLeft (24);
        legato.setBounds (fieldRow.withWidth (160));
        {
            auto d = fieldRow;
            distScatter.setBounds (d.removeFromLeft (150));
            d.removeFromLeft (8);
            shuffle.setBounds (d.removeFromLeft (130));
            d.removeFromLeft (6);
            shuffleDiv.setBounds (d.removeFromLeft (70).reduced (0, 7));
        }
        {
            auto v = fieldRow;
            velUp->setBounds (v.removeFromLeft (50).reduced (0, 6));
            v.removeFromLeft (4);
            velDown->setBounds (v.removeFromLeft (62).reduced (0, 6));
            v.removeFromLeft (4);
            velBi->setBounds (v.removeFromLeft (78).reduced (0, 6));
            v.removeFromLeft (8);
            velAmount.setBounds (v.removeFromLeft (130));
            v.removeFromLeft (8);
            velChance.setBounds (v.removeFromLeft (130));
        }
        scUp->setBounds (fieldRow.removeFromLeft (50).reduced (0, 6));
        fieldRow.removeFromLeft (4);
        scDown->setBounds (fieldRow.removeFromLeft (62).reduced (0, 6));
        fieldRow.removeFromLeft (4);
        scBi->setBounds (fieldRow.removeFromLeft (78).reduced (0, 6));
        fieldRow.removeFromLeft (8);
        scatterAmount.setBounds (fieldRow.removeFromLeft (140));
        fieldRow.removeFromLeft (8);
        scatterChance.setBounds (fieldRow.removeFromLeft (140));
    }
}
