# Tests of imamura_models. They make the folder it reads. Those that draw are skipped without a graphics card.
add_executable(models_test models_test.cpp)
target_include_directories(models_test PRIVATE "${CMAKE_SOURCE_DIR}/libimamura/tests")
target_link_libraries(models_test PRIVATE models SDL3::SDL3-static)
foreach(case reads damaged commands several angles missing animates places order blending sides textures vertex_colors
        turns lights fog turned_bones depth_offsets kept_colors vertex_lights projected chooses refused ways_back
        turns_down moves several_bones make)
    add_test(NAME models.${case} COMMAND models_test ${case})
    set_tests_properties(models.${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endforeach()
set_tests_properties(models.make PROPERTIES FIXTURES_SETUP models_folder)

# The program itself, where there is no graphics card
add_test(NAME models.no_card COMMAND imamura_models --game made_up_models_program --frames 1)
set_tests_properties(models.no_card PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED models_folder
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" PASS_REGULAR_EXPRESSION "There is no graphics card that can be used")
add_test(NAME models.no_folder COMMAND imamura_models --game no_such_folder)
set_tests_properties(models.no_folder PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "does not hold the game's files")

# This needs the player's own copy of the game: IMAMURA_IMAGE=<image> ctest -L local
add_test(NAME local.logo COMMAND models_test logo)
add_test(NAME local.drawn COMMAND models_test all)
set_tests_properties(local.logo local.drawn PROPERTIES LABELS local SKIP_RETURN_CODE 77 TIMEOUT 600)
