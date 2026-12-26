# add_cases(<program> <case>...) builds <program>.cpp and adds one test for each case.
function(add_cases program)
    add_executable(${program} ${program}.cpp)
    set_target_properties(${program} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(${program} PRIVATE libimamura)
    foreach(case IN LISTS ARGN)
        add_test(NAME ${program}.${case} COMMAND ${program} ${case})
        set_tests_properties(${program}.${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
    endforeach()
endfunction()

add_cases(time_test conversion frames manual host)
add_cases(os_test priority give_way sleep interrupt sleep_length numbers frame frame_rate
    lock_nesting lock_order lock_stress light_once light_sticky events wait_all timeouts handles
    copy_of_current_thread queue_order queue_waiting queue_stress
    host exit host_exit watchdog_spin watchdog_deadlock watchdog_quiet stop host_wait)
add_cases(video_test layout pixels update touch close save)
add_cases(input_test keys taps circle_pad dead_zones mouse focus map map_mistakes controller stick touchpad pointer
    sensors mouse_motion reconnect)
add_cases(keyboard_test rules text touches marks characters pictures keys mouse controller window requests)
add_cases(motion_test turns level drift zero_play steep mouse pause)
add_cases(audio_test blocks silence tone limit replace rate missing)
add_cases(voice_test pcm adpcm rates resampling curves low_pass two_pole positions queue loops histories changes
    volumes filters_of_voices memory)
add_cases(mixer_test volumes buses rear mono clipping many echoes loops low_pass reverb_settings reverb_buses)
add_cases(sound_requests_test start records volumes buffers effects reverb untouched late stop sleep curves
    handles wrap thread device)
add_cases(device_test clear triangle)
add_cases(memory_test areas pointers shared)
add_cases(graphics_requests_test registration rights registers memory black priorities pictures)
add_cases(screens_test interrupts full lost swaps clock)
add_cases(work_test order chain copies fills lists transfers frame drawn)
add_cases(straight_test pictures scaled threads requests panels)
add_cases(list_test memory registers long_commands numbers tables jumps damaged shader_files)
add_cases(draw_state_test pictures textures lighting fog tests missing vertex_kinds indices vertex_memory
    described_vertices separate_vertices vertices_outside)
add_cases(program_test instructions registers flow jumps refused metal)
add_cases(draw_test instructions multiply_add infinity addresses conditions calls loops jumps outputs
    stage_operations stage_operands stage_sources buffer blending alpha_test depth_test stencil_test culling
    areas clipping coordinates filters levels transfer memory indices kept_vertices programs_of_draws
    drawn_textures partly_filled drawn_parts other_forms without_depth copies missing refused)
add_cases(light_test diffuse rotations highlights table_sides second_highlight alphas narrowing places spots
    bumps tables_of_draws same_vertices fog)
add_cases(image_test hash files refused unsafe_names damaged)
add_cases(system_test languages choices)
add_cases(file_requests_test jobs archives files paths failures)
add_cases(save_test files names uncommitted format backups again damaged sizes unreadable folders
    stopped_replacing stopped_creating stopped_deleting stopped_formatting refused_by_disk two_programs)
set_tests_properties(save_test.sizes PROPERTIES PASS_REGULAR_EXPRESSION "a.sav has 5 bytes.*a.sav.bak, has 9"
    FAIL_REGULAR_EXPRESSION "failed:")
foreach(program device_test list_test draw_state_test program_test draw_test light_test image_test video_test input_test
    motion_test audio_test system_test save_test file_requests_test voice_test
    mixer_test sound_requests_test graphics_requests_test screens_test work_test straight_test keyboard_test)
    target_include_directories(${program} PRIVATE ../src)
    target_link_libraries(${program} PRIVATE SDL3::SDL3-static)
endforeach()
add_cases(file_test names reading shortened places changes links utf8 threads)
add_cases(texture_test sizes order colors etc1_modes etc1_modifiers etc1_tiles limits)
add_cases(storage_test folder)
# The variables that move the home folder on Linux and macOS
set(TEST_HOME "${CMAKE_CURRENT_BINARY_DIR}/home")
file(MAKE_DIRECTORY "${TEST_HOME}")
set_tests_properties(storage_test.folder PROPERTIES ENVIRONMENT
    "IMAMURA_TEST_HOME=${TEST_HOME};XDG_DATA_HOME=${TEST_HOME};CFFIXED_USER_HOME=${TEST_HOME}")
add_cases(record_test table calls summary strict)
set_tests_properties(record_test.summary PROPERTIES
    PASS_REGULAR_EXPRESSION "2  0x000200  video     Second \\(0x7\\).*1  0x000300  +not in the table \\(\\)")
set_tests_properties(record_test.strict PROPERTIES
    PASS_REGULAR_EXPRESSION "1  0x000200  video     Second \\(0x7\\)"
    FAIL_REGULAR_EXPRESSION "failed:")
if(LIBIMAMURA_SANITIZER)
    add_cases(bounds_test string view span vector)
endif()
