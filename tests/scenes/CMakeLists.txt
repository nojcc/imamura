# Tests of imamura_scenes. They make the folder it reads. Those that draw are skipped without a graphics card.
add_executable(scenes_test scenes_test.cpp)
target_include_directories(scenes_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests")
target_link_libraries(scenes_test PRIVATE scenes SDL3::SDL3-static)
foreach(case spans short mixes sun fixed around lit)
    add_test(NAME scenes.${case} COMMAND scenes_test ${case})
    set_tests_properties(scenes.${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endforeach()
