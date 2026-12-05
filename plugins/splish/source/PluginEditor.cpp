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
    pianoRoll.setTooltip ("Drag onto a MIDI track to make a clip. Ruler: drag to zoom and scroll, double-click to fit.");

    // ---- length
    syncBtn = &makeToggle ("SYNC", orange);
    timeBtn = &makeToggle ("TIME", orange);
    bindChoiceButtons ({ syncBtn, timeBtn }, SplishID::LengthMode);
    // switching keeps the clip length: convert at the host tempo, then snap
    syncBtn->onClick = [this] { switchLengthMode (false); };
    timeBtn->onClick = [this] { switchLengthMode (true); };

    addAndMakeVisible (dragMidi);
    dragMidi.onDragOut = [this] { dragClipOut(); };

    for (auto* f : { &syncLength, &timeLength, &noteCount, &maxNotes, &root, &octaves, &seed,
                     &scatterAmount, &scatterChance, &overlay, &nodePos, &nodeValue,
                     &velBase, &velAmount, &velChance })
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

    bindField (timeLength, SplishID::TimeLength);
    timeLength.setMode (ValueField::Mode::Log);
    timeLength.toText = formatMs;
    timeLength.fromText = parseMs;

    // ---- notes
    bindField (noteCount, SplishID::NoteCount);
    setupCountField (noteCount);
    addAndMakeVisible (countBox);
    countBox.addAndMakeVisible (countOverlay);
    bindField (countOverlay, SplishID::NoteCount);
    setupCountField (countOverlay);

    // note range of the whole plugin, on the piano roll
    addAndMakeVisible (rangeBox);
    for (auto* f : { &noteMin, &noteMax })
    {
        rangeBox.addAndMakeVisible (*f);
        f->setLinearPixels (900.0);
        f->toText = [] (double v) { return juce::String (noteName ((int) v)); };
        f->fromText = parseNote;
    }
    for (auto* f : { &noteMin, &noteMax, &countOverlay })
        f->setBackgroundAlpha (0.55f);
    bindField (noteMin, SplishID::NoteMin);
    bindField (noteMax, SplishID::NoteMax);
    noteMin.setTooltip ("Lowest note Splish will output (notes fold by octaves into the range)");
    noteMax.setTooltip ("Highest note Splish will output");

    tripBtn = &makeToggle ("T", blue);
    dotBtn = &makeToggle ("D", blue);
    tripBtn->setTooltip ("Allow triplet note counts");
    dotBtn->setTooltip ("Allow dotted note counts");
    bindToggle (*tripBtn, SplishID::Triplets);
    bindToggle (*dotBtn, SplishID::Dotted);

    bindField (maxNotes, SplishID::MaxNotes);
    maxNotes.setMode (ValueField::Mode::Log);
    maxNotes.toText = [] (double v) { return withThousands ((int) v); };
    maxNotes.setTooltip ("Safety filter: never generate more notes than this");

    // ---- key
    bindField (root, SplishID::Root);
    root.setLinearPixels (900.0);
    root.toText = [] (double v) { return juce::String (noteName ((int) v)); };
    root.fromText = parseNote;

    scaleBtn = &makeToggle ("SCALE", orange);
    bindToggle (*scaleBtn, SplishID::ScaleOn);
    addAndMakeVisible (scaleBox);
    bindCombo (scaleBox, SplishID::Scale);

    // ---- arp
    arpBtn = &makeToggle ("ARP", pink);
    bindToggle (*arpBtn, SplishID::ArpOn);
    addAndMakeVisible (chordBox);
    bindCombo (chordBox, SplishID::Chord);
    bindField (octaves, SplishID::Octaves);
    octaves.setLabel ("Oct");
    octaves.setLinearPixels (120.0);
    addAndMakeVisible (arpTypeBox);
    bindCombo (arpTypeBox, SplishID::ArpType);

    // ---- seed
    bindField (seed, SplishID::Seed);
    seed.stepper = [] (double v, int steps) { return v + steps; };
    addAndMakeVisible (arpPreview);
    addAndMakeVisible (dice);
    dice.onClick = [this] { proc.randomiseSeed(); };

    // ---- presets
    addAndMakeVisible (presetBox);
    refreshPresetList();
    presetBox.onChange = [this]
    {
        const auto name = presetBox.getText();
        const auto file = SplishAudioProcessor::presetFolder().getChildFile (name + ".splish");
        if (file.existsAsFile())
            proc.loadPreset (file);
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
    kfDia = &makeToggle ("DIATONIC", blue);
    kfChr = &makeToggle ("CHROMATIC", blue);
    bindChoiceButtons ({ kfOff, kfDia, kfChr }, SplishID::KeyFollow);
    kfDia->setTooltip ("Incoming MIDI moves the pattern by scale steps from the root, staying in the scale");
    kfChr->setTooltip ("Incoming MIDI transposes the pattern by semitones from the root");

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
    keyVelBtn = &makeToggle ("KEY VEL", blue);
    bindToggle (*keyVelBtn, SplishID::KeyVelocity);
    keyVelBtn->setTooltip ("Incoming velocity scales the pattern's velocities");

    synthBtn = &makeToggle ("SYNTH", teal);
    bindToggle (*synthBtn, SplishID::SynthOn);
    synthBtn->setTooltip ("Preview synth: a simple triangle oscillator plays the clip");

    // ---- curve editor tools
    undoBtn = &makeToggle ("UNDO", orange);
    redoBtn = &makeToggle ("REDO", orange);
    resetBtn = &makeToggle ("RESET", orange);
    deleteBtn = &makeToggle ("DELETE", orange);
    for (auto* b : { undoBtn, redoBtn, resetBtn, deleteBtn })
        b->setClickingTogglesState (false);
    undoBtn->onClick = [this] { curveEditor.undo(); };
    redoBtn->onClick = [this] { curveEditor.redo(); };
    resetBtn->onClick = [this] { curveEditor.resetActive(); };
    deleteBtn->onClick = [this] { curveEditor.deleteSelection(); };
    undoBtn->setTooltip ("Undo curve edit (Ctrl+Z)");
    redoBtn->setTooltip ("Redo curve edit (Ctrl+Shift+Z)");
    resetBtn->setTooltip ("Reset this curve to its default");
    deleteBtn->setTooltip ("Delete the selected nodes (Delete key)");
    curveEditor.onHistoryChanged = [this] { updateHistoryButtons(); };
    updateHistoryButtons();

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

    // ---- velocity (under the curve editor, velocity tab): base value scattered like pitch
    velUp = &makeToggle ("UP", white);
    velDown = &makeToggle ("DOWN", white);
    velBi = &makeToggle ("BIPOLAR", white);
    bindChoiceButtons ({ velUp, velDown, velBi }, SplishID::VelocityDir);
    bindField (velBase, SplishID::Velocity);
    velBase.setLinearPixels (500.0);
    bindField (velAmount, SplishID::VelocityAmount);
    velAmount.setLinearPixels (500.0);
    bindField (velChance, SplishID::VelocityChance);
    velChance.toText = [] (double v) { return juce::String (v, 1) + " %"; };
    for (auto* f : { &velBase, &velAmount, &velChance })
        f->setAccent (white);

    // ---- grid (shared by the piano roll and the curve editor)
    addAndMakeVisible (gridBox);
    gridBox.addItemList (Timeline::gridChoices(), 1);
    timeline.gridChoice = proc.getGridChoice();
    gridBox.setSelectedItemIndex (timeline.gridChoice, juce::dontSendNotification);
    gridBox.onChange = [this]
    {
        timeline.gridChoice = gridBox.getSelectedItemIndex();
        proc.setGridChoice (timeline.gridChoice);
        timeline.changed();
    };
    gridBox.setTooltip ("Grid for the piano roll and for drawing curves (Shift-drag draws steps on it)");

    // ---- curve tabs
    for (int i = 0; i < NumCurves; ++i)
    {
        auto& b = makeToggle (juce::String (curveName ((CurveId) i)).toUpperCase(), curveColour (i));
        b.setClickingTogglesState (false);
        b.onClick = [this, i] { selectTab ((CurveId) i); };
        tabs[(size_t) i] = &b;
    }

    overlay.setRange (0.0, 100.0, false);
    overlay.setValue (proc.getOverlayOpacity() * 100.0);
    overlay.toText = [] (double v) { return juce::String ((int) std::round (v)) + " %"; };
    overlay.onChange = [this] (double v)
    {
        proc.setOverlayOpacity ((float) v / 100.0f);
        curveEditor.setOverlayOpacity ((float) v / 100.0f);
    };
    overlay.setTooltip ("Opacity of the other curves behind the one you edit");
    curveEditor.setOverlayOpacity (proc.getOverlayOpacity());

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
void SplishAudioProcessorEditor::selectTab (CurveId id)
{
    for (int i = 0; i < NumCurves; ++i)
        tabs[(size_t) i]->setToggleState (i == id, juce::dontSendNotification);
    curveEditor.setActive (id);

    switch (id)
    {
        case Pitch:    nodeValue.setRange (0.0, 127.0, true); nodeValue.toText = [] (double v) { return juce::String (noteName ((int) v)); }; nodeValue.fromText = parseNote; break;
        case NoteLength: nodeValue.setRange (0.0, 200.0, false); nodeValue.toText = [] (double v) { return juce::String (v, 1) + " %"; }; nodeValue.fromText = nullptr; break;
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
}

void SplishAudioProcessorEditor::updateVisibility()
{
    if (syncBtn == nullptr || timeBtn == nullptr)
        return;
    const bool sync = syncBtn->getToggleState();
    syncLength.setVisible (sync);
    timeLength.setVisible (! sync);
    if (tripBtn != nullptr) tripBtn->setVisible (sync);
    if (dotBtn != nullptr) dotBtn->setVisible (sync);

    const bool scatterTab = curveEditor.getActive() == Scatter;
    for (juce::Component* c : { (juce::Component*) scUp, (juce::Component*) scDown, (juce::Component*) scBi,
                                (juce::Component*) &scatterAmount, (juce::Component*) &scatterChance })
        if (c != nullptr) c->setVisible (scatterTab);

    const bool velocityTab = curveEditor.getActive() == Velocity;
    for (juce::Component* c : { (juce::Component*) velUp, (juce::Component*) velDown, (juce::Component*) velBi,
                                (juce::Component*) &velBase, (juce::Component*) &velAmount, (juce::Component*) &velChance })
        if (c != nullptr) c->setVisible (velocityTab);
}

//==============================================================================
void SplishAudioProcessorEditor::timerCallback()
{
    if (proc.getPatternVersion() != seenVersion)
        refreshFromPattern();
    const double ph = proc.getPlayheadFraction();
    pianoRoll.setPlayhead (ph);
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
        timeline.setClip (pattern->clip.length, pattern->clip.beats, host.beatsPerBar, params.triplets);
        pianoRoll.setPattern (pattern);
    }
    pianoRoll.setScale (params.rootNote, params.scaleEnabled ? scaleMask (params.scaleIndex) : (std::uint16_t) 0);

    std::array<Curve, NumCurves> all;
    for (int i = 0; i < NumCurves; ++i) all[(size_t) i] = proc.getCurve ((CurveId) i);
    curveEditor.setCurves (all);
    updateNodeFields();

    // the note count shown depends on length / triplets / dotted / max
    if (params.lengthMode == LengthMode::Sync)
    {
        const double beats = syncLengthBeats (params.syncLengthIndex, host.beatsPerBar);
        const int cap = params.maxNotes;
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
        countOverlay.stepper = stepper;
    }
    else
    {
        noteCount.stepper = nullptr;
        countOverlay.stepper = nullptr;
    }
    noteCount.repaint();
    countOverlay.repaint();
    curveEditor.setPattern (pattern);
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

void SplishAudioProcessorEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    int id = 1;
    for (const auto& f : SplishAudioProcessor::presetFolder().findChildFiles (juce::File::findFiles, false, "*.splish"))
        presetBox.addItem (f.getFileNameWithoutExtension(), id++);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTextWhenNoChoicesAvailable ("No presets yet");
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
                              {
                                  refreshPresetList();
                                  presetBox.setText (file.getFileNameWithoutExtension(), juce::dontSendNotification);
                              }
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
                                  presetBox.setText (file.getFileNameWithoutExtension(), juce::dontSendNotification);
                          });
}

void SplishAudioProcessorEditor::updateHistoryButtons()
{
    undoBtn->setEnabled (curveEditor.canUndo());
    redoBtn->setEnabled (curveEditor.canRedo());
    undoBtn->setAlpha (curveEditor.canUndo() ? 1.0f : 0.4f);
    redoBtn->setAlpha (curveEditor.canRedo() ? 1.0f : 0.4f);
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

    g.setColour (panel);
    g.fillRect (topBar);
    g.fillRect (controlsPanel);
    g.fillRect (curvePanel);

    MiuLogo::draw (g, logoArea.toFloat(), white);

    {
        const auto tf = titleFont (34.0f);
        const auto ta = titleArea.toFloat();
        juce::GlyphArrangement ga;
        ga.addFittedText (tf, "SPLISH", ta.getX(), ta.getY(), ta.getWidth(), ta.getHeight(), juce::Justification::centredLeft, 1);
        juce::Path p;
        ga.createPath (p);
        const auto b = p.getBounds();
        g.setGradientFill (juce::ColourGradient (teal, b.getX(), b.getY(), blue, b.getRight(), b.getBottom(), false));
        g.fillPath (p);
    }
    // section labels in the controls panel
    g.setFont (font (13.0f, true));
    const int rowH = (controlsPanel.getHeight() - 20) / 5;
    const char* names[] = { "LENGTH", "NOTES", "KEY", "ARP", "MIDI IN" };
    const juce::Colour cols[] = { orange, blue, teal, pink, purple };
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
        dice.setBounds (t.removeFromRight (40));
        t.removeFromRight (6);
        seed.setBounds (t.removeFromRight (90));
        t.removeFromRight (12);
        synthBtn->setBounds (t.removeFromRight (76));

        logoArea = t.removeFromLeft (96).withSizeKeepingCentre (96, 22);
        t.removeFromLeft (14);
        titleArea = t.removeFromLeft (124);
        t.removeFromLeft (14);
        dragMidi.setBounds (t.removeFromLeft (130).reduced (0, 2));
        t.removeFromLeft (24);
        presetBox.setBounds (t.removeFromLeft (220).reduced (0, 4));
        t.removeFromLeft (6);
        saveBtn->setBounds (t.removeFromLeft (60).reduced (0, 4));
        t.removeFromLeft (6);
        loadBtn->setBounds (t.removeFromLeft (60).reduced (0, 4));
    }

    r.reduce (8, 0);
    r.removeFromBottom (8);
    const int bottomH = juce::jlimit (280, 420, (int) (getHeight() * 0.40));
    auto bottom = r.removeFromBottom (bottomH);
    r.removeFromBottom (8);
    r.removeFromTop (8);
    pianoRoll.setBounds (r);
    {
        // overlays in the piano roll's bottom corners
        const int h = 36;
        auto pr = r.reduced (8).withTrimmedLeft (PianoRoll::keyboardWidth);
        auto bottomRow = pr.removeFromBottom (h);
        rangeBox.setBounds (bottomRow.removeFromLeft (196));
        countBox.setBounds (bottomRow.removeFromRight (190));
        auto rb = rangeBox.getLocalBounds();
        noteMin.setBounds (rb.removeFromLeft ((rb.getWidth() - 6) / 2));
        rb.removeFromLeft (6);
        noteMax.setBounds (rb);
        countOverlay.setBounds (countBox.getLocalBounds());
    }

    controlsPanel = bottom.removeFromLeft (juce::jlimit (460, 600, (int) (getWidth() * 0.36)));
    bottom.removeFromLeft (8);
    curvePanel = bottom;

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
        syncLength.setBounds (lr);
        timeLength.setBounds (lr);

        auto nr = row();
        maxNotes.setBounds (nr.removeFromRight (110));
        nr.removeFromRight (8);
        dotBtn->setBounds (nr.removeFromRight (32));
        nr.removeFromRight (4);
        tripBtn->setBounds (nr.removeFromRight (32));
        nr.removeFromRight (8);
        noteCount.setBounds (nr);

        auto kr = row();
        root.setBounds (kr.removeFromLeft (80));
        kr.removeFromLeft (8);
        scaleBtn->setBounds (kr.removeFromLeft (64));
        kr.removeFromLeft (8);
        scaleBox.setBounds (kr);

        auto ar = row();
        arpBtn->setBounds (ar.removeFromLeft (44));
        ar.removeFromLeft (6);
        chordBox.setBounds (ar.removeFromLeft (74));
        ar.removeFromLeft (6);
        octaves.setBounds (ar.removeFromLeft (46));
        ar.removeFromLeft (6);
        arpTypeBox.setBounds (ar.removeFromLeft (112));
        ar.removeFromLeft (6);
        arpPreview.setBounds (ar);

        auto mr = row();
        const int bw = (mr.getWidth() - 5 * 4) / 6;
        for (auto* b : { kfOff, kfDia, kfChr, retrigBtn, holdBtn, keyVelBtn })
        {
            b->setBounds (mr.removeFromLeft (b == kfDia || b == kfChr || b == retrigBtn ? bw + 10 : bw - 10));
            mr.removeFromLeft (4);
        }
    }

    // curves
    {
        auto c = curvePanel.reduced (10, 8);
        auto tabRow = c.removeFromTop (28);
        c.removeFromTop (6);
        auto tools = c.removeFromTop (28);
        overlay.setBounds (tools.removeFromRight (120));
        tools.removeFromRight (6);
        gridBox.setBounds (tools.removeFromRight (130));
        for (auto* b : { undoBtn, redoBtn, resetBtn, deleteBtn })
        {
            b->setBounds (tools.removeFromLeft (70).reduced (0, 2));
            tools.removeFromLeft (6);
        }
        const int tw = tabRow.getWidth() / NumCurves;
        for (int i = 0; i < NumCurves; ++i)
            tabs[(size_t) i]->setBounds (tabRow.removeFromLeft (tw).reduced (2, 0));

        c.removeFromTop (6);
        auto fieldRow = c.removeFromBottom (40);
        c.removeFromBottom (6);
        curveEditor.setBounds (c);

        nodePos.setBounds (fieldRow.removeFromLeft (150));
        fieldRow.removeFromLeft (8);
        nodeValue.setBounds (fieldRow.removeFromLeft (150));
        fieldRow.removeFromLeft (24);
        {
            auto v = fieldRow;
            velBase.setBounds (v.removeFromLeft (110));
            v.removeFromLeft (8);
            velUp->setBounds (v.removeFromLeft (50).reduced (0, 6));
            v.removeFromLeft (4);
            velDown->setBounds (v.removeFromLeft (62).reduced (0, 6));
            v.removeFromLeft (4);
            velBi->setBounds (v.removeFromLeft (78).reduced (0, 6));
            v.removeFromLeft (8);
            velAmount.setBounds (v.removeFromLeft (120));
            v.removeFromLeft (8);
            velChance.setBounds (v.removeFromLeft (120));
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
