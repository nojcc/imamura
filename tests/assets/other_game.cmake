# The program refuses another game, and says what it is.
set(IMAGE "${FOLDER}/other_game.image")
execute_process(COMMAND "${WRITER}" "${IMAGE}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${PROGRAM}" --list "${IMAGE}" RESULT_VARIABLE result ERROR_VARIABLE message)
if(NOT result EQUAL 1 OR NOT message MATCHES "it is title 0004000000ABCDEF \\(CTR-P-TEST\\), not Majora's Mask 3D")
    message(FATAL_ERROR "${result}: ${message}")
endif()
