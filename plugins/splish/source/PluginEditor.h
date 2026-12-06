#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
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
#include "Browser.h"
#include "LaneEditor.h"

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

    // Every mouse event in the window passes here too (click-away, double-click defaults)
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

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
    void savePreset();
    void updateHint();
    void applyStyle (int style);       // Settings > Visual style
    void applyAccents();               // re-reads the palette into per-control colours
    void toggleSettings();
    void selectLane (int lane);        // 0 = chords, 1 = arp; -1 = back to curves
    void refreshLaneRows();
    void refreshLaneOverlay();
    bool laneActive() const { return activeLane >= 0; }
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
    Timeline editTimeline;   // the curve / step editors zoom on their own
    CurveEditor curveEditor { editTimeline };

    // fields
    ValueField syncLength { "Length" }, timeLength { "Length" }, noteCount { "Notes" };
    ValueField root { "Root" }, octaves { "Octaves" }, seed { "Seed" };
    ValueField scatterAmount { "Scatter range" }, scatterChance { "Scatter amount" };
    ValueField legato { "Legato extend" }, velAmount { "Vel. scatter" }, velChance { "Vel. scatter chance" };
    ValueField laneOverlay { "Overlay" };
    ValueField overlay { "Overlay" }, nodePos { "Node position" }, nodeValue { "Node value" };
    ValueField gridX { "Grid X" }, gridY { "Grid Y" }, smooth { "Smooth" };

    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    juce::TextButton *syncBtn {}, *timeBtn {}, *tripBtn {}, *dotBtn {}, *scaleBtn {}, *manualBtn {}, *arpBtn {}, *chordBtn {}, *lockChordsBtn {};
    juce::TextButton *scUp {}, *scDown {}, *scBi {};
    DiceButton dice, laneDice;
    juce::Slider scanKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    std::unique_ptr<juce::SliderParameterAttachment> scanAttachment;
    std::array<TabLight, Splish::NumCurves + 2> tabLights;   // curve tabs, then Chords / Arp
    void refreshTabLights();
    void setManual (bool on);
    static constexpr int kLaneTab0 = SplishAudioProcessor::kChordTab;
    ArpPreview arpPreview;
    // key follow
    juce::TextButton *kfOff {}, *kfOn {}, *retrigBtn {}, *holdBtn {}, *keyVelBtn {}, *resetDefaultBtn {};
    // piano roll overlays
    OverlayBox rangeBox;
    ValueField noteMin { "Lowest" }, noteMax { "Highest" };
    // presets
    PresetPicker presetPicker;
    juce::TextButton *saveBtn {}, *loadBtn {};
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton *velUp {}, *velDown {}, *velBi {};
    juce::TextButton *synthBtn {}, *resetBtn {}, *snapBtn {}, *tooltipsBtn {};
    ArrowButton undoBtn { false, "Undo curve edit (Ctrl+Z)" }, redoBtn { true, "Redo curve edit (Ctrl+Shift+Z)" };
    HintBar hintBar;
    std::map<juce::Button*, juce::String> buttonParams;   // for double-click defaults
    DragButton dragMidi;
    std::array<juce::TextButton*, Splish::NumCurves> tabs {};

    juce::ComboBox scaleBox, gridBox;
    BrowserButton chordBrowser, arpBrowser;
    FitButton fitBtn, editFitBtn;
    juce::Rectangle<int> editorArea;

    // experimental Chords / Arp lanes
    LaneEditor laneEditor { editTimeline };
    std::array<juce::TextButton*, 2> laneTabs {};
    int activeLane = -1;
    BrowserButton laneBrowser;
    ValueField distScatter { "Scatter" };
    ValueField shuffle { "Shuffle" };
    juce::ComboBox shuffleDiv;
    int snapTab() const;
    void refreshSnap();

    // Retrigger Pitch (top bar) and its settings
    juce::TextButton* retrigPitchBtn {};
    CogButton retrigCog;
    SettingsPanel retrigPanel;
    ValueField retrigPulse { "Hit length" }, retrigMax { "Max rate" };

    // settings (cog, top right)
    CogButton cog;
    SettingsPanel settingsPanel;
    juce::ComboBox styleBox;
    ValueField maxNotes { "Max notes" };
    std::vector<std::pair<juce::Button*, int>> accentRoles;   // which palette colour each toggle uses

    std::vector<std::unique_ptr<FieldAttachment>> fieldAttachments;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> paramAttachments;

    std::shared_ptr<const Splish::Pattern> pattern;
    int seenVersion = -1;
    juce::Rectangle<int> controlsPanel, curvePanel, topBar, logoArea, titleArea, hintStrip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SplishAudioProcessorEditor)
};
