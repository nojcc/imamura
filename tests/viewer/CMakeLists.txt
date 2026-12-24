# Tests of imamura_textures. They need no display and make the folder they show.
add_executable(viewer_test viewer_test.cpp)
target_include_directories(viewer_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests")
target_link_libraries(viewer_test PRIVATE viewer SDL3::SDL3-static)
foreach(case lists keys repeats moves levels alpha details letters missing make)
    add_test(NAME viewer.${case} COMMAND viewer_test ${case})
    set_tests_properties(viewer.${case} PROPERTIES TIMEOUT 60)
endforeach()
set_tests_properties(viewer.make PROPERTIES FIXTURES_SETUP viewer_folder)

# The program itself, for half a second
add_test(NAME viewer.program
    COMMAND imamura_textures --game made_up_textures_program --frames 30 many.cmb)
set_tests_properties(viewer.program PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED viewer_folder
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software" FAIL_REGULAR_EXPRESSION "cannot|could not|no texture")
add_test(NAME viewer.no_folder COMMAND imamura_textures --game no_such_folder)
set_tests_properties(viewer.no_folder PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "does not hold the game's files")
