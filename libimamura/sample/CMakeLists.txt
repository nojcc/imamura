add_executable(imamura_sample sample.cpp)
set_target_properties(imamura_sample PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(imamura_sample PRIVATE libimamura)

# Runs it for a second without a display or a sound device.
if(LIBIMAMURA_TESTS)
    add_test(NAME sample COMMAND imamura_sample --frames 60 --image sample.png)
    set_tests_properties(sample PROPERTIES TIMEOUT 60
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_AUDIO_DRIVER=dummy"
        FAIL_REGULAR_EXPRESSION "could not")
endif()
