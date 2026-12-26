# Tests of imamura_sounds. They need no display and no sound device, and make the streams they play.
add_executable(player_test player_test.cpp)
target_include_directories(player_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests"
    "${CMAKE_SOURCE_DIR}/libimamura/src")
target_link_libraries(player_test PRIVATE sounds)
foreach(case reads refused damaged plays rates loops pauses jumps switches shortened gaps late early)
    add_test(NAME sounds.${case} COMMAND player_test ${case})
    set_tests_properties(sounds.${case} PROPERTIES TIMEOUT 60)
endforeach()

add_executable(sounds_viewer_test viewer_test.cpp)
target_include_directories(sounds_viewer_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests"
    "${CMAKE_SOURCE_DIR}/libimamura/src")
target_link_libraries(sounds_viewer_test PRIVATE sounds SDL3::SDL3-static)
foreach(case lists keys shows make)
    add_test(NAME sounds.${case} COMMAND sounds_viewer_test ${case})
    set_tests_properties(sounds.${case} PROPERTIES TIMEOUT 60)
endforeach()
set_tests_properties(sounds.make PROPERTIES FIXTURES_SETUP sounds_folder)

# The program itself, with its thread for sound, for a second
add_test(NAME sounds.program COMMAND imamura_sounds --game made_up_sounds_program --frames 60 loop)
set_tests_properties(sounds.program PROPERTIES FAIL_REGULAR_EXPRESSION "cannot|could not|no stream|not in memory")
add_test(NAME sounds.list COMMAND imamura_sounds --game made_up_sounds_program --list)
set_tests_properties(sounds.list PROPERTIES
    PASS_REGULAR_EXPRESSION "a_LOOP +0:06.3  16000 Hz  2 ch  loops to 0:00.0\nb_once +0:00.0  16000 Hz  1 ch\n")
add_test(NAME sounds.unknown COMMAND imamura_sounds --game made_up_sounds_program damaged)
set_tests_properties(sounds.unknown PROPERTIES PASS_REGULAR_EXPRESSION "no stream with this in its name: damaged")
set_tests_properties(sounds.program sounds.list sounds.unknown PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED sounds_folder
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_AUDIO_DRIVER=dummy")

# This needs the player's own copy of the game: IMAMURA_IMAGE=<image> ctest -L local
add_executable(local_player_test local_player_test.cpp)
target_include_directories(local_player_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests"
    "${CMAKE_SOURCE_DIR}/libimamura/src")
target_link_libraries(local_player_test PRIVATE sounds)
add_test(NAME local.streams COMMAND local_player_test)
set_tests_properties(local.streams PROPERTIES LABELS local SKIP_RETURN_CODE 77 TIMEOUT 600)
