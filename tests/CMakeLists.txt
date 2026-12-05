add_executable(polychromatic_test polychromatic_test.cpp)
target_link_libraries(polychromatic_test PRIVATE GlitchCore)
add_test(NAME polychromatic_test COMMAND polychromatic_test)

add_executable(splish_test splish_test.cpp)
target_link_libraries(splish_test PRIVATE MiuglitchSeq)
add_test(NAME splish_test COMMAND splish_test)
