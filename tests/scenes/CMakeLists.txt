# Tests of imamura_scenes. They make the folder it reads. Those that draw are skipped without a graphics card.
add_executable(scenes_test scenes_test.cpp)
target_include_directories(scenes_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests")
target_link_libraries(scenes_test PRIVATE scenes SDL3::SDL3-static)
foreach(case spans short mixes sun fixed paces around lit rooms order further flies looks lights times fog animates
        windows reloads skies outside stars sunny drift hides sky_rooms foggy upside_down sky_refused moon_places moonlit
        moon_refused starts says refused make)
    add_test(NAME scenes.${case} COMMAND scenes_test ${case})
    set_tests_properties(scenes.${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endforeach()
set_tests_properties(scenes.make PROPERTIES FIXTURES_SETUP scenes_folder)

# The program itself, where there is no graphics card
add_test(NAME scenes.no_card COMMAND imamura_scenes --game made_up_scenes_program --frames 1 made)
set_tests_properties(scenes.no_card PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED scenes_folder
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" PASS_REGULAR_EXPRESSION "There is no graphics card that can be used")
add_test(NAME scenes.no_folder COMMAND imamura_scenes --game no_such_folder made)
set_tests_properties(scenes.no_folder PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "does not hold the game's files")
set(number 0)
foreach(options "--time 24:00 made" "--time 12 made" "--time 1:60 made" "--day 4 made" "--day 0 made" "--setting x made"
        "made other" "--day 1")
    math(EXPR number "${number} + 1")
    separate_arguments(options)
    add_test(NAME scenes.usage_${number} COMMAND imamura_scenes --game no_such_folder ${options})
    set_tests_properties(scenes.usage_${number} PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "usage: imamura_scenes")
endforeach()

# This needs the player's own copy of the game: IMAMURA_IMAGE=<image> ctest -L local
add_test(NAME local.shown COMMAND scenes_test all)
set_tests_properties(local.shown PROPERTIES LABELS local SKIP_RETURN_CODE 77 TIMEOUT 600)
