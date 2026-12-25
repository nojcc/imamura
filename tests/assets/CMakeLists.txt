# Tests of what reads the game's files. They make the files they need.
set(LIBRARY_TESTS "${CMAKE_SOURCE_DIR}/libimamura/tests")

add_executable(write_test_image write_test_image.cpp)
target_include_directories(write_test_image PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(write_test_image PRIVATE libimamura)
add_test(NAME extract.other_game COMMAND "${CMAKE_COMMAND}" -DWRITER=$<TARGET_FILE:write_test_image>
    -DPROGRAM=$<TARGET_FILE:imamura_extract> -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}
    -P "${CMAKE_CURRENT_SOURCE_DIR}/other_game.cmake")

add_executable(extract_test extract_test.cpp)
target_include_directories(extract_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(extract_test PRIVATE assets)
foreach(case copies replaces leaves_others refuses check finds)
    add_test(NAME extract.${case} COMMAND extract_test ${case})
    set_tests_properties(extract.${case} PROPERTIES TIMEOUT 60)
endforeach()
# The variables that move the home folder on Linux and macOS
set(MADE_UP_HOME "${CMAKE_CURRENT_BINARY_DIR}/made_up_home")
set(NAMED_GAME "${CMAKE_CURRENT_BINARY_DIR}/named_game")
file(MAKE_DIRECTORY "${MADE_UP_HOME}")
set_tests_properties(extract.finds PROPERTIES ENVIRONMENT
    "IMAMURA_GAME=${NAMED_GAME};XDG_DATA_HOME=${MADE_UP_HOME};CFFIXED_USER_HOME=${MADE_UP_HOME}")

add_executable(formats_test formats_test.cpp)
target_include_directories(formats_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(formats_test PRIVATE assets)
foreach(case unpack unpack_damaged archive_layout archive_files archive_damaged vertex_colors)
    add_test(NAME formats.${case} COMMAND formats_test ${case})
    set_tests_properties(formats.${case} PROPERTIES TIMEOUT 60)
endforeach()

add_executable(textures_test textures_test.cpp)
target_include_directories(textures_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(textures_test PRIVATE assets)
foreach(case holders formats levels refused damaged)
    add_test(NAME textures.${case} COMMAND textures_test ${case})
    set_tests_properties(textures.${case} PROPERTIES TIMEOUT 60)
endforeach()

add_executable(scene_test scene_test.cpp)
target_include_directories(scene_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(scene_test PRIVATE assets)
foreach(case scene room skies actors further_headers refused damaged)
    add_test(NAME scene.${case} COMMAND scene_test ${case})
    set_tests_properties(scene.${case} PROPERTIES TIMEOUT 60)
endforeach()

add_executable(animation_test animation_test.cpp)
target_include_directories(animation_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(animation_test PRIVATE assets)
foreach(case reads values refused damaged)
    add_test(NAME animation.${case} COMMAND animation_test ${case})
    set_tests_properties(animation.${case} PROPERTIES TIMEOUT 60)
endforeach()

# These need the player's own copy of the game: IMAMURA_IMAGE=<image> ctest -L local
add_executable(local_test local_test.cpp)
target_include_directories(local_test PRIVATE "${LIBRARY_TESTS}")
target_link_libraries(local_test PRIVATE assets)
foreach(case formats archives textures models scenes animations extract)
    add_test(NAME local.${case} COMMAND local_test ${case})
    set_tests_properties(local.${case} PROPERTIES LABELS local SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
add_executable(local_sound_test local_sound_test.cpp)
target_include_directories(local_sound_test PRIVATE "${LIBRARY_TESTS}" "${CMAKE_SOURCE_DIR}/libimamura/src")
target_link_libraries(local_sound_test PRIVATE assets)
add_test(NAME local.sounds COMMAND local_sound_test)
set_tests_properties(local.sounds PROPERTIES LABELS local SKIP_RETURN_CODE 77 TIMEOUT 600)
