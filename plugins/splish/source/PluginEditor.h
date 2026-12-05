#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "Theme.h"
#include "Timeline.h"
#include "ValueField.h"
#include "PianoRoll.h"
#include "CurveEditor.h"
#include "DragButton.h"
#include "Widgets.h"

//==============================================================================
// Layout:
//   top bar      title, seed, new seed, drag hint
//   middle       piano roll (drag it onto a MIDI track to get the clip)
//   bottom-left  length / notes / key / arp fields
//   bottom-right curve tabs + overlay opacity, curve editor, node + scatter fields
//==============================================================================
class SplishAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    explicit SplishAudioProcessorEditor (SplishAudioProcessor&);
    ~SplishAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshFromPattern();
    void updateVisibility();
    void updateNodeFields();
    void selectTab (Splish::CurveId);
    void dragClipOut();
    void switchLengthMode (bool toTime);
    void updateHistoryButtons();
    void setupCountField (ValueField&);
    void refreshPresetList();
    void savePreset();
    void loadPresetFromFile();

    juce::TextButton& makeToggle (const juce::String& buttonText, juce::Colour accent);
    void bindToggle (juce::TextButton&, const juce::String& paramId);
    void bindChoiceButtons (std::vector<juce::TextButton*>, const juce::String& paramId);
    void bindCombo (juce::ComboBox&, const juce::String& paramId);
    void bindField (ValueField&, const juce::String& paramId);

    SplishAudioProcessor& proc;
    SplishTheme::LookAndFeel lnf;
    Timeline timeline;

    PianoRoll pianoRoll { timeline };
    CurveEditor curveEditor { timeline };

    // fields
    ValueField syncLength { "Length" }, timeLength { "Length" }, noteCount { "Notes" }, maxNotes { "Max notes" };
    ValueField root { "Root" }, octaves { "Octaves" }, seed { "Seed" };
    ValueField scatterAmount { "Scatter amount" }, scatterChance { "Scatter chance" };
    ValueField velBase { "Velocity" }, velAmount { "Vel. scatter" }, velChance { "Vel. scatter chance" };
    ValueField overlay { "Overlay" }, nodePos { "Node position" }, nodeValue { "Node value" };

    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    juce::TextButton *syncBtn {}, *timeBtn {}, *tripBtn {}, *dotBtn {}, *scaleBtn {}, *arpBtn {};
    juce::TextButton *scUp {}, *scDown {}, *scBi {};
    DiceButton dice;
    ArpPreview arpPreview;
    // key follow
    juce::TextButton *kfOff {}, *kfDia {}, *kfChr {}, *retrigBtn {}, *holdBtn {}, *keyVelBtn {};
    // piano roll overlays
    OverlayBox rangeBox, countBox;
    ValueField noteMin { "Lowest" }, noteMax { "Highest" }, countOverlay { "Number of notes" };
    // presets
    juce::ComboBox presetBox;
    juce::TextButton *saveBtn {}, *loadBtn {};
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton *velUp {}, *velDown {}, *velBi {};
    juce::TextButton *synthBtn {}, *undoBtn {}, *redoBtn {}, *resetBtn {}, *deleteBtn {};
    DragButton dragMidi;
    std::array<juce::TextButton*, Splish::NumCurves> tabs {};

    juce::ComboBox scaleBox, chordBox, arpTypeBox, gridBox;

    std::vector<std::unique_ptr<FieldAttachment>> fieldAttachments;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> paramAttachments;

    std::shared_ptr<const Splish::Pattern> pattern;
    int seenVersion = -1;
    juce::Rectangle<int> controlsPanel, curvePanel, topBar, logoArea, titleArea;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SplishAudioProcessorEditor)
};
