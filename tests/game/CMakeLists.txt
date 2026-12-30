# Matched files of mm3d-decomp, built as they are and run against libimamura.
set(GAME_CODE
    bool_opposite_10d8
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

# An object library of the decompilation's files, compiled as they need it.
function(add_game_code name)
    add_library(${name} OBJECT ${ARGN})
    set_target_properties(${name} PROPERTIES CXX_STANDARD 98 CXX_EXTENSIONS ON)
    target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/mm3d-decomp/include"
        "${CMAKE_SOURCE_DIR}/mm3d-decomp/src")
    target_link_libraries(${name} PRIVATE libimamura) # for the sanitizer it may be built with
    target_compile_options(${name} PRIVATE
        -include "${CMAKE_SOURCE_DIR}/src/compat/decomp.h" -fsigned-char -fno-rtti -fno-exceptions -fno-strict-aliasing)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # The decompilation's functions return a result class with C linkage. Its global objects are not destroyed when
        # the program ends, as on the 3DS.
        target_compile_options(${name} PRIVATE -Wno-return-type-c-linkage -fno-c++-static-destructors)
    endif()
endfunction()

add_game_code(game_code ${GAME_CODE})

add_executable(game_code_test game_code_test.cpp host.cpp $<TARGET_OBJECTS:game_code> $<TARGET_OBJECTS:compat>)
set_source_files_properties(game_code_test.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(game_code_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
endif()
target_link_libraries(game_code_test PRIVATE bindings SDL3::SDL3-static)
foreach(case lock_waits lock_serialises ring queue end_thread system_calls thread_object buttons
    circle_pad touch)
    add_test(NAME game_code.${case} COMMAND game_code_test ${case})
    set_tests_properties(game_code.${case} PROPERTIES TIMEOUT 60)
endforeach()

# A file whose constructor calls the library before main. Its object is linked ahead of the library.
add_game_code(game_constructor "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/duplicate_thread_handle.cpp")
add_executable(static_constructor_test static_constructor_test.cpp host.cpp $<TARGET_OBJECTS:game_constructor>
    $<TARGET_OBJECTS:compat>)
set_source_files_properties(static_constructor_test.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
target_link_libraries(static_constructor_test PRIVATE bindings SDL3::SDL3-static)
add_test(NAME static_constructor COMMAND static_constructor_test)
set_tests_properties(static_constructor PROPERTIES TIMEOUT 60)

# The game's functions that find a file in an archive, on one src/assets wrote.
add_game_code(game_archive "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/z_zar.cpp")
add_executable(archive_test archive_test.cpp archive_host.cpp host.cpp $<TARGET_OBJECTS:game_archive>)
set_source_files_properties(archive_test.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(archive_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
endif()
target_link_libraries(archive_test PRIVATE assets SDL3::SDL3-static)
add_test(NAME game_code.archive COMMAND archive_test)
set_tests_properties(game_code.archive PROPERTIES TIMEOUT 60)

# The game's code that sets up its files when it starts, on a folder the test makes.
add_game_code(game_files "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/name_data_call.cpp"
    "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/name_rom_call.cpp"
    "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/zeroed_block_to_112ff0.cpp")
add_executable(files_test files_test.cpp files_host.cpp host.cpp $<TARGET_OBJECTS:game_files> $<TARGET_OBJECTS:compat>)
set_source_files_properties(files_test.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(files_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
endif()
target_link_libraries(files_test PRIVATE bindings SDL3::SDL3-static)
foreach(case reads refusals lost)
    add_test(NAME game_files.${case} COMMAND files_test ${case})
    set_tests_properties(game_files.${case} PROPERTIES TIMEOUT 60)
endforeach()
set_tests_properties(game_files.lost PROPERTIES PASS_REGULAR_EXPRESSION "The file rom:/long.bin can no longer be read")

# The game's save jobs and the entry of a name
add_executable(saves_test saves_test.cpp host.cpp $<TARGET_OBJECTS:compat>)
target_include_directories(saves_test PRIVATE "${IMAMURA_GENERATED_DIR}")
target_link_libraries(saves_test PRIVATE bindings SDL3::SDL3-static)
foreach(case jobs files failures name)
    add_test(NAME game_saves.${case} COMMAND saves_test ${case})
    set_tests_properties(game_saves.${case} PROPERTIES TIMEOUT 60)
endforeach()

# What the game does first: settings, screens, input, memory and errors.
set(GAME_START
    13f438_is_1
    accelerometer_reader_init
    byte_of_block_a0002
    call_12f940_6a450c
    call_five_1081d4_chain
    call_on_global_with_args
    close_handle_or_fail
    end_thread_124df0
    fatal_unless_c8a0cffc
    finalize_infrared
    global_6a3e14_word_pairs
    global_byte_loads
    global_signed_byte_loads
    heap_alloc
    locked_161fa4
    release_if_8
    report_failure_with_pc
    set_byte_6a3e14
    start_thread_115770
    startup_call_chains
    swapped_arg_calls
    text_language
    three_start_calls_12fe74
    two_or_one_after_303c0
    word_8_of_6a4530_if_empty
)
list(TRANSFORM GAME_START PREPEND "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/game/unsorted/")
list(TRANSFORM GAME_START APPEND ".cpp")
add_game_code(game_start ${GAME_START})
add_executable(start_up_test start_up_test.cpp start_up_host.cpp host.cpp $<TARGET_OBJECTS:game_start>
    $<TARGET_OBJECTS:compat>)
set_source_files_properties(start_up_test.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(start_up_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
endif()
target_link_libraries(start_up_test PRIVATE bindings SDL3::SDL3-static)
foreach(case language settings services screens devices memory close information programs pedometer before_main)
    add_test(NAME game_start.${case} COMMAND start_up_test ${case})
    set_tests_properties(game_start.${case} PROPERTIES TIMEOUT 60)
endforeach()
foreach(stop "17a9c8 error 0xD8601837" "13caf0 error 0xE0A0CFF8" "192e1c error 0xC8A0CFF0" "114420 error 0xD8E007F7"
        "1622ec reason 0")
    string(SUBSTRING "${stop}" 0 6 function)
    string(SUBSTRING "${stop}" 7 -1 report)
    add_test(NAME game_start.stop_${function} COMMAND start_up_test stop_${function})
    set_tests_properties(game_start.stop_${function} PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "${report}\\.")
endforeach()

# The functions of the graphics library, called by the game's code that uses them
set(GAME_GRAPHICS
    game/unsorted/call_11add0_then_entry
    game/unsorted/call_15b4c4_by_byte
    game/unsorted/command_list_pair
    game/unsorted/copy_into_buffer_part
    game/unsorted/create_index_buffers
    game/unsorted/create_vertex_buffers
    game/unsorted/display_buffer_pair
    game/unsorted/end_frame_lists
    game/unsorted/global_byte_loads
    game/unsorted/global_pair_set
    game/unsorted/global_signed_byte_loads
    game/unsorted/global_take_word
    game/unsorted/global_word_add
    game/unsorted/region_size_by_kind
    game/unsorted/swap_command_lists
    game/unsorted/virtual_to_physical
    sdk/nngx_state
)
list(TRANSFORM GAME_GRAPHICS PREPEND "${CMAKE_SOURCE_DIR}/mm3d-decomp/src/")
list(TRANSFORM GAME_GRAPHICS APPEND ".cpp")
add_game_code(game_graphics ${GAME_GRAPHICS})
add_executable(graphics_test graphics_test.cpp graphics_drawing.cpp start_up_host.cpp host.cpp
    $<TARGET_OBJECTS:game_graphics> $<TARGET_OBJECTS:compat>)
set_source_files_properties(graphics_test.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/mm3d-decomp/include")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(graphics_test.cpp PROPERTIES COMPILE_OPTIONS -Wno-return-type-c-linkage)
endif()
# Its drawing is that of the library's tests.
set_source_files_properties(graphics_drawing.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/libimamura/tests")
target_link_libraries(graphics_test PRIVATE bindings SDL3::SDL3-static)
foreach(case video_memory screens names lists list_pair rows frames buffers depth)
    add_test(NAME game_graphics.${case} COMMAND graphics_test ${case})
    set_tests_properties(game_graphics.${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endforeach()
foreach(stop "screen 0x11ADD0 for 0x402" "area 0x14867C for 0x10000" "question 0x129910 for 0x601"
        "unreachable memory that it can't reach" "list_question 0x136C28 for 0x206" "list_missing it had not made"
        "list_full list of the game is full" "list_requests more in one command list"
        "rows copy of rows that it is not known to need" "run could not be done" "state 0x15BAB8 for 0x301"
        "buffer_target 0x16AF44 for 0x6800"
        "buffer_question 0x148234 for 0x8764" "buffer_place 0x147750 for 0x1020000"
        "buffer_end behind the end of a buffer"
        "switch 0x1175E8 for 0xBE2" "condition 0x10EEA0 for 0x203")
    string(FIND "${stop}" " " space)
    string(SUBSTRING "${stop}" 0 ${space} case)
    string(SUBSTRING "${stop}" ${space} -1 report)
    add_test(NAME game_graphics.stop_${case} COMMAND graphics_test stop_${case})
    set_tests_properties(game_graphics.stop_${case} PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "${report}")
endforeach()
