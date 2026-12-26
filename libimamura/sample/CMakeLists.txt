add_executable(imamura_sample sample.cpp)
add_executable(imamura_name name.cpp)
foreach(program imamura_sample imamura_name)
    set_target_properties(${program} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(${program} PRIVATE libimamura)
endforeach()

# Runs them for a second without a display or a sound device.
if(LIBIMAMURA_TESTS)
    add_test(NAME sample COMMAND imamura_sample --frames 60 --image sample.png)
    add_test(NAME name_sample COMMAND imamura_name --image name.png)
    set_tests_properties(sample name_sample PROPERTIES TIMEOUT 60
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_AUDIO_DRIVER=dummy"
        FAIL_REGULAR_EXPRESSION "could not")
endif()
