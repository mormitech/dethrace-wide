# dethrace-wide: the automatic tests, see docs/TESTING.md. "ctest" runs them all.

# The unit tests: a program of its own, made of the game's compiled files without its main(). So the tested code is exactly what the game has, and the
# game contains nothing of the tests.
add_executable(dethrace_tests
    main.c
    test.h
    camflip.c
    camstick.c
    camtune.c
    collision.c
    crashreports.c
    devices.c
    features.c
    gametype.c
    mcp.c
    memory.c
    netopponents.c
    text.c
    "$<FILTER:$<TARGET_OBJECTS:dethrace>,EXCLUDE,dethrace[.]dir/([.]/)?main[.]c>"
)
target_include_directories(dethrace_tests PRIVATE "$<TARGET_PROPERTY:dethrace,INCLUDE_DIRECTORIES>")
target_compile_definitions(dethrace_tests PRIVATE "$<TARGET_PROPERTY:dethrace,COMPILE_DEFINITIONS>")
target_link_libraries(dethrace_tests PRIVATE smackw32 harness BRender::Full BRender::DDI s3 compile_with_werror)

if(MSVC)
    target_link_libraries(dethrace_tests PRIVATE dbghelp)
endif()

foreach(group camflip camstick camtune collision crashreports devices features gametype mcp memory netopponents text)
    add_test(NAME unit_${group} COMMAND dethrace_tests ${group})
endforeach()

# The tests inside the game itself. They depend on how it was compiled and linked, or take the real time
function(add_game_test NAME VARIABLE SECONDS)
    add_test(NAME game_${NAME} COMMAND dethrace)
    set_tests_properties(game_${NAME} PROPERTIES ENVIRONMENT "${VARIABLE}=1" TIMEOUT ${SECONDS})
endfunction()

add_game_test(seats DETHRACE_SEAT_TEST 60) # the players' own variables, their controls, a session without a network

if(DETHRACE_NET_ENABLED)
    add_game_test(network DETHRACE_NET_TEST 300) # messages, passwords, six ends over a bad connection
endif()

add_game_test(recording DETHRACE_CAPTURE_TEST 120) # a video with sound, where there is something that can make one

get_property(all_tests DIRECTORY PROPERTY TESTS)
# The Windows build goes on after a bad memory access and ends without an error
set_tests_properties(${all_tests} PROPERTIES FAIL_REGULAR_EXPRESSION "ERROR: AddressSanitizer")
