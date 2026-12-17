add_library(vanillafixes_dll SHARED
	"dll.c"
	"memory.c"
	"tsc.c"

	"${CMAKE_SOURCE_DIR}/src/loader.c"
	"${CMAKE_SOURCE_DIR}/src/os.c"
	"${CMAKE_SOURCE_DIR}/src/textfile.c"

	"dll.rc")

# Files included by dll.rc, which are not detected automatically
set_source_files_properties("dll.rc" PROPERTIES OBJECT_DEPENDS
	"${CMAKE_SOURCE_DIR}/src/version.rc;${CMAKE_SOURCE_DIR}/src/version.h")

target_link_libraries(vanillafixes_dll PRIVATE vanillafixes_common)

if(NOT CMAKE_C_COMPILER_ID STREQUAL "MSVC")
	# Skip the startup code of the C runtime, which prepares features that are not used by VanillaFixes
	# MinGW exports all functions by default, which means that unused functions can't be removed
	target_link_options(vanillafixes_dll PRIVATE "-nostartfiles" "-Wl,--entry=_DllMain@12" "-Wl,--exclude-all-symbols")
endif()

set_target_properties(vanillafixes_dll PROPERTIES PREFIX "")
set_target_properties(vanillafixes_dll PROPERTIES OUTPUT_NAME "VfPatcher")
