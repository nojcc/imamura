# Matched files of mm3d-decomp, built as they are and run against libimamura.
set(GAME_CODE
    close_handle_after_151b44
    close_handle_word
    end_thread_124df0
    global_6a3e14_word_pairs
    input_read_touch
    leave_critical_section
    locked_lookup_166c7c
    locked_word_170
    offset_tails
    ring_pop
    ring_take
    start_thread_115770
    two_or_one_after_303c0
    y2r_open
)
list(TRANSFORM GAME_CODE PREPEND "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/")
list(TRANSFORM GAME_CODE APPEND ".cpp")

add_library(game_code OBJECT ${GAME_CODE})
set_target_properties(game_code PROPERTIES CXX_STANDARD 98 CXX_EXTENSIONS ON)
target_include_directories(game_code PRIVATE "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
target_link_libraries(game_code PRIVATE libimamura) # for the sanitizer it may be built with
target_compile_options(game_code PRIVATE
    -include "${CMAKE_SOURCE_DIR}/src/compat/armcc.h" -fsigned-char -fno-rtti -fno-exceptions -fno-strict-aliasing)

add_executable(game_code_test game_code_test.cpp host.cpp $<TARGET_OBJECTS:game_code> $<TARGET_OBJECTS:compat>)
set_source_files_properties(game_code_test.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # The decompilation's functions return a result class with C linkage.
    set_source_files_properties(game_code_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
    target_compile_options(game_code PRIVATE -Wno-return-type-c-linkage)
endif()
target_link_libraries(game_code_test PRIVATE bindings SDL3::SDL3-static)
foreach(case lock_waits lock_serialises ring queue end_thread system_calls thread_object touch)
    add_test(NAME game_code.${case} COMMAND game_code_test ${case})
    set_tests_properties(game_code.${case} PROPERTIES TIMEOUT 60)
endforeach()
