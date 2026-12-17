cmake_minimum_required(VERSION 3.16...3.26)

# Set the default build type to "MinSizeRel"
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	message(STATUS "Setting build type to 'MinSizeRel' as none was specified.")
	set(CMAKE_BUILD_TYPE "MinSizeRel" CACHE STRING "Choose the type of build." FORCE)

	# Set the possible values of build type for cmake-gui
	set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
else()
	message(STATUS "Build type is set to '${CMAKE_BUILD_TYPE}'.")
endif()

# Set 32-bit platform for Visual Studio generator
if(CMAKE_GENERATOR MATCHES "Visual Studio")
	set(CMAKE_GENERATOR_PLATFORM Win32)
endif()

project(vanillafixes LANGUAGES C RC)

# Check for 32-bit environment
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(
		FATAL_ERROR
		"A 32-bit environment is required to compile VanillaFixes. "
		"Launch CMake with the x86 VS Native Tools command prompt, or use a 32-bit (i686) MinGW compiler."
	)
endif()

option(BUILD_DLL "Build the DLL (VfPatcher.dll)" ON)
option(BUILD_LAUNCHER "Build the launcher (VanillaFixes.exe)" ON)
option(BUILD_TESTS "Build the tests (requires MinGW)" OFF)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
endif()

# Settings shared by all targets
add_library(vanillafixes_common INTERFACE)
target_compile_features(vanillafixes_common INTERFACE c_std_99)
target_compile_definitions(vanillafixes_common INTERFACE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(vanillafixes_common INTERFACE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(vanillafixes_common INTERFACE shlwapi winmm ntdll)

if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
	target_compile_options(vanillafixes_common INTERFACE "/W3" "/Gw")
	target_link_options(vanillafixes_common INTERFACE "/MANIFEST:NO" "/OPT:REF" "/OPT:ICF")
else()
	# msse2 needed for _mm_lfence
	target_compile_options(vanillafixes_common INTERFACE
		"$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wno-unused-parameter;-Wno-cast-function-type;-msse2;-fno-strict-aliasing;-ffunction-sections;-fdata-sections;-fno-asynchronous-unwind-tables;-fno-ident>")
	# The time of building is not stored, so that the same source code always results in the same files
	target_link_options(vanillafixes_common INTERFACE
		"-static-libgcc" "-municode" "-Wl,--gc-sections" "-Wl,--no-insert-timestamp")

	if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
		target_link_options(vanillafixes_common INTERFACE "-s")
	endif()
endif()

if(BUILD_DLL)
	add_subdirectory(src/dll)
endif()

if(BUILD_LAUNCHER)
	add_subdirectory(src/launcher)
endif()

if(BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()
