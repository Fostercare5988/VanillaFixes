add_executable(vanillafixes_launcher WIN32
	"main.c"
	"cmdline.c"
	"selftest.c"

	"${CMAKE_SOURCE_DIR}/src/loader.c"
	"${CMAKE_SOURCE_DIR}/src/os.c"
	"${CMAKE_SOURCE_DIR}/src/textfile.c"

	"launcher.rc")

# Files included by launcher.rc, which are not detected automatically
set_source_files_properties("launcher.rc" PROPERTIES OBJECT_DEPENDS
	"${CMAKE_SOURCE_DIR}/src/version.rc;${CMAKE_SOURCE_DIR}/src/version.h;${CMAKE_CURRENT_SOURCE_DIR}/launcher.manifest;${CMAKE_CURRENT_SOURCE_DIR}/vanillafixes.ico")

target_link_libraries(vanillafixes_launcher PRIVATE vanillafixes_common)

if(NOT CMAKE_C_COMPILER_ID STREQUAL "MSVC")
	# Skip the startup code of the C runtime, which prepares features that are not used by VanillaFixes
	target_compile_definitions(vanillafixes_launcher PRIVATE VF_NO_CRT_STARTUP)
	target_link_options(vanillafixes_launcher PRIVATE "-nostartfiles" "-Wl,--entry=_VfEntryPoint@0")
endif()

set_target_properties(vanillafixes_launcher PROPERTIES OUTPUT_NAME "VanillaFixes")
