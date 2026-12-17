if(CMAKE_C_COMPILER_ID STREQUAL "MSVC" OR NOT BUILD_DLL OR NOT BUILD_LAUNCHER)
	message(FATAL_ERROR "The tests must be compiled with MinGW, together with the DLL and launcher.")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")

# Program that behaves like the game, named WoW.exe so it can be found by the launcher
add_executable(vf_fakegame WIN32 "fakegame.c")
target_link_libraries(vf_fakegame PRIVATE vanillafixes_common)
set_target_properties(vf_fakegame PROPERTIES OUTPUT_NAME "WoW")

# Version of the game without the optional signature
add_executable(vf_oldgame WIN32 "fakegame.c")
target_compile_definitions(vf_oldgame PRIVATE OLD_CLIENT)
target_link_libraries(vf_oldgame PRIVATE vanillafixes_common)
set_target_properties(vf_oldgame PROPERTIES OUTPUT_NAME "WoW_old")

# Mods and DXVK replacement
add_library(vf_testmod SHARED "testmod.c")
add_library(vf_brokenmod SHARED "testmod.c")
add_library(vf_hangingmod SHARED "testmod.c")
add_library(vf_fakedxvk SHARED "fakedxvk.c")
target_compile_definitions(vf_brokenmod PRIVATE BROKEN_MOD)
target_compile_definitions(vf_hangingmod PRIVATE HANGING_MOD)
set_target_properties(vf_testmod PROPERTIES OUTPUT_NAME "testmod")
set_target_properties(vf_brokenmod PROPERTIES OUTPUT_NAME "brokenmod")
set_target_properties(vf_hangingmod PROPERTIES OUTPUT_NAME "hangingmod")
set_target_properties(vf_fakedxvk PROPERTIES OUTPUT_NAME "d3d9")
foreach(library vf_testmod vf_brokenmod vf_hangingmod vf_fakedxvk)
	target_link_libraries(${library} PRIVATE vanillafixes_common)
	set_target_properties(${library} PROPERTIES PREFIX "")
	target_link_options(${library} PRIVATE "-Wl,--kill-at")
endforeach()

add_executable(vf_tests
	"test_suite.c"

	"${CMAKE_SOURCE_DIR}/src/dll/memory.c"
	"${CMAKE_SOURCE_DIR}/src/dll/tsc.c"
	"${CMAKE_SOURCE_DIR}/src/launcher/cmdline.c"
	"${CMAKE_SOURCE_DIR}/src/loader.c"
	"${CMAKE_SOURCE_DIR}/src/os.c"
	"${CMAKE_SOURCE_DIR}/src/textfile.c")
target_link_libraries(vf_tests PRIVATE vanillafixes_common)
add_dependencies(vf_tests vf_fakegame vf_oldgame vf_testmod vf_brokenmod vf_hangingmod vf_fakedxvk vanillafixes_dll vanillafixes_launcher)

# The test suite needs the directories of VanillaFixes and the files above
add_test(NAME vf_tests COMMAND vf_tests "$<TARGET_FILE_DIR:vanillafixes_launcher>" "$<TARGET_FILE_DIR:vf_fakegame>")
