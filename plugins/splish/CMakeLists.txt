# Splish: procedural MIDI clip generator.
# Registered as an instrument with MIDI out, because Ableton Live can't load
# VST3 MIDI effects: put it on a MIDI track and set another track's
# "MIDI From" to it, or drag the clip out of the piano roll.
miuglitch_add_plugin(Splish
    NAME       "SPLISH"
    CODE       Spls
    FORMATS    VST3
    MIDI_INPUT
    MIDI_OUTPUT
    SYNTH
    KEYBOARD_FOCUS
    CATEGORIES "Instrument" "Generator"
    SOURCES
        source/PluginProcessor.cpp
        source/PluginProcessor.h
        source/PluginEditor.cpp
        source/PluginEditor.h
        source/ui/Theme.h
        source/ui/Theme.cpp
        source/ui/DragButton.h
        source/ui/Widgets.h
        source/ui/Logo.h
        source/ui/Timeline.h
        source/ui/ValueField.cpp
        source/ui/ValueField.h
        source/ui/PianoRoll.cpp
        source/ui/PianoRoll.h
        source/ui/CurveEditor.cpp
        source/ui/CurveEditor.h
        source/ui/LaneEditor.cpp
        source/ui/LaneEditor.h
        source/ui/Browser.h
        source/ui/MidiExport.cpp
        source/ui/MidiExport.h)

# Fonts (SIL Open Font License, see assets/fonts/*-OFL.txt):
#   Rubik Bubbles (title), Barlow Semi Condensed (interface)
juce_add_binary_data(SplishAssets
    NAMESPACE SplishAssets
    SOURCES
        assets/fonts/RubikBubbles-Regular.ttf
        assets/fonts/BarlowSemiCondensed-Regular.ttf
        assets/fonts/BarlowSemiCondensed-SemiBold.ttf)
set_target_properties(SplishAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(Splish PRIVATE MiuglitchSeq SplishAssets)
target_include_directories(Splish PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/source/ui)
