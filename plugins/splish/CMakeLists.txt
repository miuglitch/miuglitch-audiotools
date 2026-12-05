# Splish: procedural MIDI clip generator.
# Registered as an instrument with MIDI out, because Ableton Live can't load
# VST3 MIDI effects: put it on a MIDI track and set another track's
# "MIDI From" to it, or drag the clip out of the piano roll.
miuglitch_add_plugin(Splish
    NAME       "Splish"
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
        source/ui/DragButton.h
        source/ui/Timeline.h
        source/ui/ValueField.cpp
        source/ui/ValueField.h
        source/ui/PianoRoll.cpp
        source/ui/PianoRoll.h
        source/ui/CurveEditor.cpp
        source/ui/CurveEditor.h
        source/ui/MidiExport.cpp
        source/ui/MidiExport.h)

target_link_libraries(Splish PRIVATE MiuglitchSeq)
target_include_directories(Splish PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/source/ui)
