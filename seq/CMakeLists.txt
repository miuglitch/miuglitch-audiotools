# MiuglitchSeq: MIDI generators, pure C++17 with no JUCE dependency.
# Shared by the Splish plugin and (later) Splaesh, so both produce the
# exact same notes from the same parameters.
#   #include "seq/splish/splish.h"

add_library(MiuglitchSeq STATIC
    splish/curve.cpp
    splish/curve.h
    splish/music.cpp
    splish/music.h
    splish/splish.cpp
    splish/splish.h
)

target_include_directories(MiuglitchSeq PUBLIC ${PROJECT_SOURCE_DIR})
target_compile_features(MiuglitchSeq PUBLIC cxx_std_17)
set_target_properties(MiuglitchSeq PROPERTIES POSITION_INDEPENDENT_CODE ON)
