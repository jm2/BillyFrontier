cmake_minimum_required(VERSION 3.21)

if(POLICY CMP0219)
	cmake_policy(SET CMP0219 NEW)
	set(CMAKE_POLICY_DEFAULT_CMP0219 NEW)
endif()

set(GAME_COPYRIGHT			"© 2003 Pangea Software, Inc., © 2025 Iliyas Jorio.")

# Keep product metadata in a format that CMake, Gradle, release scripts, and packaging
# tools can all consume without configuring (or modifying) the source tree first.
set(GAME_VERSION_PROPERTIES "${CMAKE_CURRENT_SOURCE_DIR}/version.properties")
if(NOT EXISTS "${GAME_VERSION_PROPERTIES}")
	message(FATAL_ERROR "Missing canonical version file: ${GAME_VERSION_PROPERTIES}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAME_VERSION_PROPERTIES}")

function(bf_read_property property_name output_variable)
	file(STRINGS "${GAME_VERSION_PROPERTIES}" _property_lines REGEX "^${property_name}=")
	list(LENGTH _property_lines _property_line_count)
	if(NOT _property_line_count EQUAL 1)
		message(FATAL_ERROR "version.properties must contain exactly one ${property_name} entry")
	endif()
	list(GET _property_lines 0 _property_line)
	string(REGEX REPLACE "^[^=]+=" "" _property_value "${_property_line}")
	if(_property_value STREQUAL "")
		message(FATAL_ERROR "${property_name} must not be empty in version.properties")
	endif()
	set(${output_variable} "${_property_value}" PARENT_SCOPE)
endfunction()

bf_read_property(GAME_NAME GAME_TARGET)
bf_read_property(GAME_FULL_NAME GAME_FULL_NAME)
bf_read_property(GAME_IDENTIFIER GAME_IDENTIFIER)
bf_read_property(GAME_VERSION GAME_VERSION)
bf_read_property(APPLE_BUILD_NUMBER APPLE_BUILD_NUMBER)
if(NOT GAME_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR "GAME_VERSION must be a three-part numeric version, got '${GAME_VERSION}'")
endif()
if(NOT APPLE_BUILD_NUMBER MATCHES "^[1-9][0-9]*$")
	message(FATAL_ERROR "APPLE_BUILD_NUMBER must be a positive integer, got '${APPLE_BUILD_NUMBER}'")
endif()

set(GAME_DATADIR			"${CMAKE_SOURCE_DIR}/Data")
set(GAME_SRCDIR				"${CMAKE_SOURCE_DIR}/Source")

set(CMAKE_CXX_STANDARD		20)
set(CMAKE_C_STANDARD		17)

# Platform-specific deployment targets
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum iOS deployment version")
	set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target iOS architectures")
elseif(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum tvOS deployment version")
	set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target tvOS architectures")
else()
	set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS deployment version")
	set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target macOS architectures")
endif()

project(${GAME_TARGET}
	VERSION ${GAME_VERSION}
	LANGUAGES C CXX)

if(ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	set(BF_MOBILE ON)
else()
	set(BF_MOBILE OFF)
endif()

# Developer/CI aid: render the desktop Linux build through gl4es and OpenGL ES 2, exactly
# as Android/iOS/tvOS do, to check the mobile rendering path without a device.
option(BF_GL4ES_DESKTOP "Render the desktop Linux build through gl4es + OpenGL ES 2 (testing only)" OFF)
if(BF_MOBILE OR (BF_GL4ES_DESKTOP AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
	set(BF_USE_GL4ES ON)
else()
	set(BF_USE_GL4ES OFF)
endif()

option(BUILD_SDL_FROM_SOURCE "Build SDL from the extern/SDL3 submodule" ON)
set(BF_SDL_SOURCE_DIR "${CMAKE_SOURCE_DIR}/extern/SDL3" CACHE PATH
	"Path to the SDL source tree used when BUILD_SDL_FROM_SOURCE is enabled")

set(_sdl_static_default OFF)
if(APPLE AND BUILD_SDL_FROM_SOURCE)
	# Source-built SDL is easiest to package as part of an Apple app bundle when linked
	# statically. Mobile builds require this, and it also removes the desktop build's
	# dependency on a separately downloaded SDL3.framework.
	set(_sdl_static_default ON)
endif()
option(SDL_STATIC "Static link SDL" ${_sdl_static_default})
unset(_sdl_static_default)

option(SANITIZE "Build with asan/ubsan" OFF)
set(BF_MACOS_CODE_SIGN_IDENTITY "" CACHE STRING
	"Code-signing identity for macOS release builds; leave empty for unsigned local builds")

include(CTest)

if(WIN32 OR APPLE)
	# Don't warn
elseif(SANITIZE)
	message("Sanitizers enabled")
else()
	message("Sanitizers disabled (pass -DSANITIZE=1 to enable)")
endif()

#------------------------------------------------------------------------------
# GLOBAL OPTIONS (BEFORE ADDING SUBDIRECTORIES)
#------------------------------------------------------------------------------

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

if(MSVC)
	# This lets us detect that MSVC supports C++20 features via the __cplusplus macro
	# (See: https://docs.microsoft.com/en-us/cpp/build/reference/zc-cplusplus)
	add_compile_options(/Zc:__cplusplus)
	add_compile_definitions(UNICODE _UNICODE)

	set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${GAME_TARGET})
elseif(APPLE AND NOT BUILD_SDL_FROM_SOURCE)
	# Let the game (and Pomme) find headers in an explicitly requested prebuilt framework.
	set(CMAKE_XCODE_ATTRIBUTE_FRAMEWORK_SEARCH_PATHS extern)
	add_compile_options("-F${CMAKE_SOURCE_DIR}/extern")  # for non-xcode IDEs
endif()

set(POMME_NO_GRAPHICS	true)
set(POMME_NO_INPUT		true)
set(POMME_NO_MP3		false)		# Billy Frontier needs this
set(POMME_NO_QD3D		true)
set(POMME_NO_VIDEO		true)
add_compile_definitions(POMME_CASE_SENSITIVE_FSSPEC=1)

# Android 16 KB page-size support. Google Play requires API-35+ apps to support 16 KB
# memory pages, and devices already running in 16 KB page mode crash when loading a
# 4 KB-aligned shared object. Keep 16 KB ELF segment alignment explicit for every
# shared object we ship -- the game's libBillyFrontier.so and the from-source libSDL3.so.
# Directory-scoped, so it propagates to the SDL subdirectory added below; a harmless
# no-op for the static libs.
if(ANDROID)
	# Strip dead sections in both libBillyFrontier.so and from-source libSDL3.so.
	add_compile_options(-ffunction-sections -fdata-sections)
	add_link_options("-Wl,--gc-sections" "-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
endif()

#------------------------------------------------------------------------------
# FIND SDL
#------------------------------------------------------------------------------

if(NOT BUILD_SDL_FROM_SOURCE)
	# Prefer a prebuilt SDL3 package dropped into extern/ (legacy layout), then the system.
	if(NOT DEFINED SDL3_DIR)
		if(APPLE AND EXISTS "${CMAKE_SOURCE_DIR}/extern/SDL3.framework/Resources/CMake")
			set(SDL3_DIR "${CMAKE_SOURCE_DIR}/extern/SDL3.framework/Resources/CMake")
		elseif(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/extern/SDL3-prebuilt/cmake")
			set(SDL3_DIR "${CMAKE_SOURCE_DIR}/extern/SDL3-prebuilt/cmake")
		endif()
	endif()
	find_package(SDL3 CONFIG REQUIRED)
	message("Found external SDL3 package")
else()
	# Build the same submodule checkout on every supported platform. Keep the binary
	# directory stable so packaging scripts never depend on an SDL release number.
	if(NOT EXISTS "${BF_SDL_SOURCE_DIR}/CMakeLists.txt")
		message(FATAL_ERROR
			"SDL3 source is missing at ${BF_SDL_SOURCE_DIR}. "
			"Run: git submodule update --init --recursive")
	endif()

	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_TESTS OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
	if(SDL_STATIC)
		set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	else()
		set(SDL_SHARED ON CACHE BOOL "" FORCE)
	endif()

	if(BF_MOBILE)
		# Trim unused SDL3 subsystems on mobile to reduce compile time and binary size.
		# Desktop keeps offscreen/dummy drivers for headless CI smoke tests.
		set(SDL_GPU OFF CACHE BOOL "" FORCE)
		set(SDL_RENDER OFF CACHE BOOL "" FORCE)
		set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
		set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
		set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
		set(SDL_TRAY OFF CACHE BOOL "" FORCE)
		set(SDL_POWER OFF CACHE BOOL "" FORCE)
		set(SDL_VIRTUAL_JOYSTICK OFF CACHE BOOL "" FORCE)
		set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
		set(SDL_DUMMYAUDIO OFF CACHE BOOL "" FORCE)
		set(SDL_DUMMYVIDEO OFF CACHE BOOL "" FORCE)
		set(SDL_OFFSCREEN OFF CACHE BOOL "" FORCE)
	endif()

	if(ANDROID)
		# AndroidBuild/ compiles the app-local SDL Java glue via Gradle; skip CMake's SDL3.jar.
		set(SDL_ANDROID_JAR OFF CACHE BOOL "" FORCE)
	endif()

	if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
		# gl4es drives Apple's OpenGL ES through SDL's UIKit EAGL backend.
		set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
	endif()

	if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
		# tvOS renders with Apple OpenGL ES (through gl4es), not Metal.
		set(SDL_METAL OFF CACHE BOOL "" FORCE)
	endif()

	message("Building SDL3 from source: " ${BF_SDL_SOURCE_DIR})
	add_subdirectory("${BF_SDL_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/extern/SDL3" EXCLUDE_FROM_ALL)

	if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
		# SDL3's dep_option(SDL_OPENGLES ... "NOT TVOS") forces SDL_OPENGLES=OFF on
		# tvOS even when requested, leaving UIKit's EAGL OpenGL ES 2/3 backend unbuilt.
		# Re-enable SDL_VIDEO_OPENGL_ES2 via compile definition so UIKit_GL_CreateContext
		# works on Apple TV. Note: generated SDL_build_config.h still reads
		# "/* #undef SDL_VIDEO_OPENGL_ES2 */", which is a CMake #cmakedefine comment
		# rather than a real #undef, so this PRIVATE compile definition takes effect.
		foreach(_sdl_target SDL3-static SDL3-shared)
			if(TARGET ${_sdl_target})
				target_compile_definitions(${_sdl_target} PRIVATE SDL_VIDEO_OPENGL_ES2=1)
			endif()
		endforeach()
	endif()

	# SDL compiles every platform's backends; on Apple most of them preprocess to
	# empty objects, and libtool warns about each one.
	if(CMAKE_GENERATOR STREQUAL "Xcode" AND TARGET SDL3-static)
		set_property(TARGET SDL3-static PROPERTY XCODE_ATTRIBUTE_OTHER_LIBTOOLFLAGS "-no_warning_for_no_symbols")
	endif()
endif()

#------------------------------------------------------------------------------
# DEPENDENCIES
#------------------------------------------------------------------------------

if(NOT DEFINED POMME_BUILD_TESTING)
	set(POMME_BUILD_TESTING OFF)
endif()
add_subdirectory(extern/Pomme)

if(BF_USE_GL4ES)
	# The renderer is written against fixed-function desktop OpenGL. On mobile, gl4es
	# translates it to OpenGL ES 2.0 (static library, initialized explicitly at context
	# creation in OGL_Support.c).
	set(STATICLIB ON CACHE BOOL "" FORCE)
	set(DEFAULT_ES 2 CACHE STRING "" FORCE)
	set(NO_GBM ON CACHE BOOL "" FORCE)
	set(NOX11 ON CACHE BOOL "" FORCE)
	set(NO_INIT_CONSTRUCTOR ON CACHE BOOL "" FORCE)
	set(NOEGL ON CACHE BOOL "" FORCE)

	if(ANDROID)
		set(USE_ANDROID_LOG ON CACHE BOOL "" FORCE)
	endif()
	if(APPLE)
		# Link the complete lookup table, including aliases ordinary game calls may
		# never pull from the archive. Follow BUILD_TESTING on every configure.
		set(GL4ES_BUILD_LINK_TEST "${BUILD_TESTING}" CACHE BOOL "" FORCE)
	endif()

	add_subdirectory(extern/gl4es)

	# gl4es hard-codes its archive output to ${CMAKE_SOURCE_DIR}/lib, which resolves to the
	# repo root here -- a single directory shared by every per-arch/SDK build tree. Redirect
	# the static lib into this build tree so each configuration keeps its own copy.
	if(TARGET GL)
		set_target_properties(GL PROPERTIES
			ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gl4es"
			LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gl4es")
	endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	# Emit DWARF debug info for statically linked SDL3 and Pomme in Apple Release
	# builds so the sibling BillyFrontier.app.dSYM resolves file/line frames inside
	# them too; the shipped binary remains stripped by DEPLOYMENT_POSTPROCESSING.
	foreach(_apple_dep SDL3-static Pomme GL)
		if(TARGET ${_apple_dep})
			target_compile_options(${_apple_dep} PRIVATE $<$<CONFIG:Release>:-g>)
			set_property(TARGET ${_apple_dep} PROPERTY
				XCODE_ATTRIBUTE_GCC_GENERATE_DEBUGGING_SYMBOLS[variant=Release] "YES")
		endif()
	endforeach()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	add_compile_definitions(__IOS__)
elseif(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	add_compile_definitions(__TVOS__)
endif()

if(NOT BF_USE_GL4ES)
	find_package(OpenGL REQUIRED)
endif()

#------------------------------------------------------------------------------
# EXECUTABLE TARGET
#------------------------------------------------------------------------------

# Write version info into the build tree. Configuring must never dirty the source tree.
set(GAME_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GAME_GENERATED_INCLUDE_DIR}")
configure_file(
	${GAME_SRCDIR}/Headers/version.h.in
	${GAME_GENERATED_INCLUDE_DIR}/version.h
	@ONLY)

# Glob all source files
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS ${GAME_SRCDIR}/*.c ${GAME_SRCDIR}/*.cpp ${GAME_SRCDIR}/*.h)

# Make source groups match file tree
source_group(TREE ${GAME_SRCDIR} PREFIX "" FILES ${GAME_SOURCES})

if(WIN32)
	# Windows resource file
	set(GAME_WINDOWS_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/${GAME_TARGET}.exe.rc")
	configure_file(
		${CMAKE_SOURCE_DIR}/packaging/${GAME_TARGET}.ico
		${CMAKE_CURRENT_BINARY_DIR}/${GAME_TARGET}.ico
		COPYONLY)
	configure_file(${CMAKE_SOURCE_DIR}/packaging/win32.rc.in ${GAME_WINDOWS_RESOURCE} @ONLY)
	list(APPEND GAME_SOURCES ${GAME_WINDOWS_RESOURCE})
elseif(APPLE)
	if(NOT BF_MOBILE)
		list(APPEND GAME_SOURCES ${CMAKE_SOURCE_DIR}/packaging/${GAME_TARGET}.icns)
		set_source_files_properties(${CMAKE_SOURCE_DIR}/packaging/${GAME_TARGET}.icns PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
	endif()
	if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
		# tvOS-only NSUserDefaults storage bridge (the Caches dir SDL_GetPrefPath returns is
		# purgeable). Objective-C, so it isn't matched by the .c/.cpp/.h glob above.
		enable_language(OBJC)
		list(APPEND GAME_SOURCES ${GAME_SRCDIR}/System/TVOSStorage.m)
	endif()
endif()

if(ANDROID)
	add_library(${GAME_TARGET} SHARED ${GAME_SOURCES})
else()
	add_executable(${GAME_TARGET} ${GAME_SOURCES})
endif()

target_include_directories(${GAME_TARGET} PRIVATE
	${GAME_GENERATED_INCLUDE_DIR}
	${GAME_SRCDIR}/Headers)
if(BF_USE_GL4ES)
	target_include_directories(${GAME_TARGET} PRIVATE ${CMAKE_SOURCE_DIR}/extern/gl4es/include)
	target_compile_definitions(${GAME_TARGET} PRIVATE BF_USE_GL4ES=1)
endif()
if(BF_MOBILE)
	target_compile_definitions(${GAME_TARGET} PRIVATE BF_MOBILE=1)
endif()

#------------------------------------------------------------------------------
# COMPILER/LINKER OPTIONS
#------------------------------------------------------------------------------

add_compile_definitions(
	"$<$<CONFIG:DEBUG>:_DEBUG>"
)

target_compile_definitions(${GAME_TARGET} PRIVATE
	GL_SILENCE_DEPRECATION
	GLES_SILENCE_DEPRECATION)

if(NOT MSVC)
	target_compile_options(${GAME_TARGET} PRIVATE
		-fexceptions
		-Wall
		-Wextra
		-Wshadow
		-Werror=return-type
		$<$<COMPILE_LANGUAGE:C>:-Werror=incompatible-pointer-types>
		-Wno-multichar
		-Wno-unknown-pragmas
		-Wstrict-aliasing=2
	)

	# Sanitizers in debug mode (Linux only)
	# When using a debugger, you should export LSAN_OPTIONS=detect_leaks=0
	if(SANITIZE)
		target_compile_options(${GAME_TARGET} PRIVATE
			-fsanitize=alignment
			-fsanitize=address
			-fsanitize=leak
			-fsanitize=undefined
			-fno-omit-frame-pointer
		)
	endif()
else()
	target_compile_definitions(${GAME_TARGET} PRIVATE
		WIN32_LEAN_AND_MEAN
		NOGDI				# don't clash with Mac function names
		NOUSER				# don't clash with Mac function names
	)

	target_compile_options(${GAME_TARGET} PRIVATE
		/EHs	# synchronous exceptions; also, extern "C" functions may throw exceptions
		/W4
		/wd4068 # ignore unrecognized pragmas
		/wd4100 # unreferenced formal parameters
		/wd4200 # nonstandard extension (zero-sized array in struct/union)
		/wd4201 # nonstandard extension (nameless struct)
		/wd4244 # conversion from double to float
		/wd4305 # truncation from double to float
		/wd5105 # see https://developercommunity.visualstudio.com/t/1249671
		/MP		# multiprocessor build
		/Zi		# output info to PDB
	)

	# Let executable be debugged with PDB, even in Release builds
	target_link_options(${GAME_TARGET} PRIVATE /DEBUG)

	# Enable console for debug builds
	set_target_properties(${GAME_TARGET} PROPERTIES LINK_FLAGS_DEBUG "/SUBSYSTEM:CONSOLE")
	set_target_properties(${GAME_TARGET} PROPERTIES COMPILE_DEFINITIONS_DEBUG "_CONSOLE")
endif()

#------------------------------------------------------------------------------
# LINK LIBRARIES
#------------------------------------------------------------------------------

# Link sanitizers first. Pass -fsanitize to the linker (not raw "asan"/"ubsan" library names,
# which only exist for GCC) so the compiler links its own runtime -- works on both GCC and Clang.
if(SANITIZE)
	target_link_options(${GAME_TARGET} PRIVATE
		-fsanitize=alignment
		-fsanitize=address
		-fsanitize=leak
		-fsanitize=undefined
	)
endif()

# Explicitly link math lib on Linux
if(NOT APPLE AND NOT WIN32)
	target_link_libraries(${GAME_TARGET} PRIVATE m)
endif()

# Link SDL
if(NOT SDL_STATIC)
	target_link_libraries(${GAME_TARGET} PRIVATE SDL3::SDL3)
else()
	target_link_libraries(${GAME_TARGET} PRIVATE SDL3::SDL3-static)
endif()

# Link core dependencies
target_link_libraries(${GAME_TARGET} PRIVATE Pomme)
if(NOT BF_USE_GL4ES)
	target_link_libraries(${GAME_TARGET} PRIVATE OpenGL::GL)
elseif(NOT BF_MOBILE)
	# BF_GL4ES_DESKTOP: gl4es reaches the system's OpenGL ES through SDL_GL_GetProcAddress.
	target_link_libraries(${GAME_TARGET} PRIVATE GL dl)
endif()

if(APPLE AND NOT BF_MOBILE)
	target_link_libraries(${GAME_TARGET} PRIVATE "-framework Foundation" "-framework IOKit")
endif()

# iOS/tvOS frameworks (SDL3-static links most of its own Apple frameworks)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	target_link_libraries(${GAME_TARGET} PRIVATE
		"-framework Foundation"
		"-framework UIKit"
		"-framework OpenGLES"
		"-framework QuartzCore"
		"-framework GameController"
		"-framework AudioToolbox"
		"-framework AVFoundation"
		"-framework CoreAudio"
		"-framework CoreGraphics"
	)
	if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
		target_link_libraries(${GAME_TARGET} PRIVATE "-framework CoreMotion")
	endif()
	# Link gl4es static library
	target_link_libraries(${GAME_TARGET} PRIVATE GL)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	target_compile_definitions(${GAME_TARGET} PRIVATE BF_USE_TVOS_STORAGE=1)
endif()

if(ANDROID)
	# Link gl4es static library; it loads libGLESv2 through SDL_GL_GetProcAddress.
	target_link_libraries(${GAME_TARGET} PRIVATE GL log android dl)
endif()

#------------------------------------------------------------------------------
# PLATFORM-SPECIFIC PROPERTIES
#------------------------------------------------------------------------------

set_target_properties(${GAME_TARGET} PROPERTIES
	#--------------------------------------------------------------------------
	# MSVC/WIN32
	#--------------------------------------------------------------------------

	WIN32_EXECUTABLE					TRUE					# GUI application instead of console application
	VS_DEBUGGER_WORKING_DIRECTORY		"${CMAKE_SOURCE_DIR}"
	VS_DPI_AWARE						"PerMonitor"

	#--------------------------------------------------------------------------
	# APPLE
	#--------------------------------------------------------------------------

	# Build it as an .app bundle
	MACOSX_BUNDLE						TRUE

	# Set framework search path to (App bundle)/Contents/Frameworks for legacy prebuilt-framework builds.
	XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/../Frameworks"

	# Default Apple targets to no identity. Desktop release signing is configured below.
	XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""

	# Set up Info.plist values
	MACOSX_BUNDLE_ICON_FILE				"${GAME_TARGET}.icns"	# CFBundleIconFile
	MACOSX_BUNDLE_EXECUTABLE_NAME		${GAME_TARGET}			# CFBundleExecutable - executable name inside the bundle
	MACOSX_BUNDLE_SHORT_VERSION_STRING	${GAME_VERSION}			# CFBundleShortVersionString
	MACOSX_BUNDLE_BUNDLE_VERSION		${APPLE_BUILD_NUMBER}	# CFBundleVersion
	MACOSX_BUNDLE_COPYRIGHT				${GAME_COPYRIGHT}		# NSHumanReadableCopyright (supersedes CFBundleGetInfoString (MACOSX_BUNDLE_INFO_STRING))
	MACOSX_BUNDLE_BUNDLE_NAME			${GAME_FULL_NAME}		# CFBundleName - user-visible short name for the bundle, up to 15 characters
	MACOSX_BUNDLE_GUI_IDENTIFIER		${GAME_IDENTIFIER}		# CFBundleIdentifier - unique bundle ID in reverse-DNS format

	# Bundle ID required for code signing - must match CFBundleIdentifier otherwise xcode will complain
	XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${GAME_IDENTIFIER}

	# Don't bother with universal builds when we're working on the debug version
	XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH[variant=Debug] "YES"

	XCODE_ATTRIBUTE_COPY_PHASE_STRIP[variant=Debug]	"NO"		# avoid "skipping copy phase strip" warning while working on Debug config
)

# Desktop macOS release signing is opt-in. Signed builds use the hardened runtime;
# unsigned local builds continue to avoid Xcode's implicit/ad-hoc signing behavior.
if(APPLE AND NOT BF_MOBILE)
	if(BF_MACOS_CODE_SIGN_IDENTITY)
		set_target_properties(${GAME_TARGET} PROPERTIES
			XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "${BF_MACOS_CODE_SIGN_IDENTITY}"
			XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Manual"
			XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "YES"
			XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME "YES"
			XCODE_ATTRIBUTE_CODE_SIGN_INJECT_BASE_ENTITLEMENTS "NO"
			XCODE_ATTRIBUTE_OTHER_CODE_SIGN_FLAGS "--options=runtime --timestamp"
			XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY[variant=Debug] ""
			XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED[variant=Debug] "NO"
			XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME[variant=Debug] "NO"
		)
	else()
		set_target_properties(${GAME_TARGET} PROPERTIES
			XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
			XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
			XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME "NO"
		)
	endif()
endif()

# A prebuilt Apple framework must be embedded. Source builds are static on Apple.
if(APPLE AND NOT BUILD_SDL_FROM_SOURCE AND NOT SDL_STATIC)
	set_target_properties(${GAME_TARGET} PROPERTIES
		XCODE_EMBED_FRAMEWORKS "extern/SDL3.framework"
		XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY "YES"
		XCODE_EMBED_FRAMEWORKS_REMOVE_HEADERS_ON_COPY "YES"
	)
endif()

# iOS/tvOS bundle properties
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
	if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
		set(_bf_apple_project_dir "${CMAKE_SOURCE_DIR}/iOSBuild/${GAME_TARGET}")
		set_target_properties(${GAME_TARGET} PROPERTIES
			XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"	# iPhone and iPad
			XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}"
			XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
	else()
		set(_bf_apple_project_dir "${CMAKE_SOURCE_DIR}/tvOSBuild/${GAME_TARGET}")
		set_target_properties(${GAME_TARGET} PROPERTIES
			XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "3"	# Apple TV
			XCODE_ATTRIBUTE_TVOS_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}"
			XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "App Icon & Top Shelf Image")
	endif()

	set_target_properties(${GAME_TARGET} PROPERTIES
		MACOSX_BUNDLE_INFO_PLIST "${_bf_apple_project_dir}/Info.plist"
		XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks"
		XCODE_ATTRIBUTE_INFOPLIST_KEY_UILaunchStoryboardName "LaunchScreen"
		XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${GAME_IDENTIFIER}
		XCODE_ATTRIBUTE_MARKETING_VERSION ${GAME_VERSION}
		XCODE_ATTRIBUTE_CURRENT_PROJECT_VERSION ${APPLE_BUILD_NUMBER}
		XCODE_ATTRIBUTE_DEAD_CODE_STRIPPING "YES"
		XCODE_ATTRIBUTE_DEPLOYMENT_POSTPROCESSING[variant=Release] "YES"
		XCODE_ATTRIBUTE_STRIP_INSTALLED_PRODUCT[variant=Release] "YES"
		XCODE_ATTRIBUTE_STRIP_STYLE[variant=Release] "all"
		XCODE_ATTRIBUTE_GCC_GENERATE_DEBUGGING_SYMBOLS[variant=Release] "YES"
		XCODE_ATTRIBUTE_DEBUG_INFORMATION_FORMAT[variant=Release] "dwarf-with-dsym"
	)
	target_compile_options(${GAME_TARGET} PRIVATE $<$<CONFIG:Release>:-g>)

	# Bundle resources: launch screen, asset catalog, licenses and the game data.
	set(_bf_apple_resources
		"${_bf_apple_project_dir}/LaunchScreen.storyboard"
		"${_bf_apple_project_dir}/Assets.xcassets"
		"${CMAKE_SOURCE_DIR}/LICENSE.md"
		"${CMAKE_SOURCE_DIR}/THIRD-PARTY-LICENSES.md"
		"${GAME_DATADIR}"
	)
	target_sources(${GAME_TARGET} PRIVATE ${_bf_apple_resources})
	set_source_files_properties(${_bf_apple_resources} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
endif()

#------------------------------------------------------------------------------
# POST-BUILD (COPY ASSETS, ETC.)
#------------------------------------------------------------------------------

if(APPLE AND NOT BF_MOBILE)
	set(GAME_DATA_TARGET_LOCATION "$<TARGET_FILE_DIR:${GAME_TARGET}>/../Resources")
else()
	set(GAME_DATA_TARGET_LOCATION "$<TARGET_FILE_DIR:${GAME_TARGET}>/Data")
endif()

if(NOT BF_MOBILE)
	add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAME_DATADIR}" "${GAME_DATA_TARGET_LOCATION}")
endif()

# macOS-specific post-build (skip for iOS/tvOS)
if(APPLE AND NOT BF_MOBILE)
	set(INFO_PLIST "${GAME_DATA_TARGET_LOCATION}/../Info.plist")

	add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
		# Billy Frontier note: low risk of accidentally triggering cmd+Q in this specific game, so no need to override menus in mainmenu.nib

		# Info.plist: high-DPI support, Game Mode
		COMMAND plutil -replace NSHighResolutionCapable -bool true ${INFO_PLIST}
		COMMAND plutil -replace LSApplicationCategoryType -string "public.app-category.games" ${INFO_PLIST}
	)
endif()

# Windows-specific libraries
if(WIN32)
	# Source-built SDL lives in a subdirectory. Put its runtime DLL beside every
	# executable so local runs, CTest, and packaging all use the same layout.
	add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			$<TARGET_RUNTIME_DLLS:${GAME_TARGET}> $<TARGET_FILE_DIR:${GAME_TARGET}>
		COMMAND_EXPAND_LISTS)
	# When installing (cmake --install), copy Visual Studio redistributable DLLs to install location
	include(InstallRequiredSystemLibraries)
endif()

# Copy documentation to output folder
configure_file(${CMAKE_SOURCE_DIR}/packaging/ReadMe.txt.in ${CMAKE_CURRENT_BINARY_DIR}/ReadMe.txt)

#------------------------------------------------------------------------------
# TESTS
#------------------------------------------------------------------------------

if(BUILD_TESTING AND NOT BF_MOBILE)
	function(bf_add_unit_test target test_name)
		add_executable(${target} ${ARGN})
		target_include_directories(${target} PRIVATE ${GAME_GENERATED_INCLUDE_DIR} ${GAME_SRCDIR}/Headers)
		target_link_libraries(${target} PRIVATE Pomme SDL3::SDL3)
		if(UNIX)
			target_link_libraries(${target} PRIVATE m)
		endif()
		if(MSVC)
			target_compile_definitions(${target} PRIVATE WIN32_LEAN_AND_MEAN NOGDI NOUSER)
		else()
			target_compile_options(${target} PRIVATE -Wno-multichar)	# Pomme's four-char codes, as for the game
		endif()
		if(SANITIZE)
			target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
			target_link_options(${target} PRIVATE -fsanitize=address,undefined)
		endif()
		if(WIN32)
			add_custom_command(TARGET ${target} POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different
					$<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
				COMMAND_EXPAND_LISTS)
		endif()
		add_test(NAME ${test_name} COMMAND ${target})
	endfunction()

	bf_add_unit_test(BillyFrontierTouchControlsTests touch_controls
		Tests/TouchControlsTests.c Source/System/TouchControls.c)

	find_package(Python3 REQUIRED COMPONENTS Interpreter)
	add_executable(BillyFrontierAssetExtractionTests Tests/AssetExtractionTests.cpp Source/System/AssetExtract.cpp)
	target_include_directories(BillyFrontierAssetExtractionTests PRIVATE ${GAME_SRCDIR}/Headers)
	target_link_libraries(BillyFrontierAssetExtractionTests PRIVATE Pomme SDL3::SDL3)
	if(SANITIZE)
		target_compile_options(BillyFrontierAssetExtractionTests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
		target_link_options(BillyFrontierAssetExtractionTests PRIVATE -fsanitize=address,undefined)
	endif()
	if(WIN32)
		add_custom_command(TARGET BillyFrontierAssetExtractionTests POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				$<TARGET_RUNTIME_DLLS:BillyFrontierAssetExtractionTests> $<TARGET_FILE_DIR:BillyFrontierAssetExtractionTests>
			COMMAND_EXPAND_LISTS)
	endif()
	add_test(NAME android_assets_and_wrappers COMMAND ${Python3_EXECUTABLE}
		${CMAKE_SOURCE_DIR}/Tests/AndroidBuildTests.py ${CMAKE_SOURCE_DIR}
		$<TARGET_FILE:BillyFrontierAssetExtractionTests> ${CMAKE_COMMAND})
	add_test(NAME release_workflow COMMAND ${Python3_EXECUTABLE}
		${CMAKE_SOURCE_DIR}/Tests/ReleaseWorkflowTests.py ${CMAKE_SOURCE_DIR})
	add_test(NAME version_metadata COMMAND ${Python3_EXECUTABLE}
		${CMAKE_SOURCE_DIR}/Tests/VersionMetadataTests.py ${CMAKE_SOURCE_DIR})
	add_test(NAME touch_sprites COMMAND ${Python3_EXECUTABLE}
		${CMAKE_SOURCE_DIR}/Tests/TouchSpriteTests.py ${CMAKE_SOURCE_DIR})
endif()

#------------------------------------------------------------------------------
# LINUX FHS INSTALL + deb/rpm PACKAGING (opt-in; no effect on other builds)
#------------------------------------------------------------------------------
# Enabled with -DBF_INSTALL=ON for the Linux native packages: deb/rpm via CPack,
# Arch via packaging/PKGBUILD, Flatpak via packaging/flatpak/io.jor.billyfrontier.yml.
# When OFF (the default) nothing below runs, so the AppImage / Windows / macOS /
# iOS / tvOS / Android builds are unaffected.
option(BF_INSTALL "Generate FHS install rules + deb/rpm (CPack) packaging" OFF)

# Copy SDL3 into the package's own private libdir. ON for self-contained packages that
# build the SDL submodule from source, including the official Arch package. Turn it OFF
# only when SDL is already installed into the package runtime (as Flatpak does) or when a
# third-party packager explicitly opts into a system SDL package.
option(BF_BUNDLE_SDL "Bundle SDL3 into the package's private libdir" ON)

if(BF_INSTALL)
	if(NOT UNIX OR APPLE)
		message(FATAL_ERROR "BF_INSTALL is only supported for Linux (FHS) packaging")
	endif()
	# A shared SDL built from source is never installed on its own, so the package would
	# ship without SDL and without a dependency on one.
	if(BUILD_SDL_FROM_SOURCE AND NOT SDL_STATIC AND NOT BF_BUNDLE_SDL)
		message(FATAL_ERROR "BF_INSTALL with BUILD_SDL_FROM_SOURCE and a shared SDL requires BF_BUNDLE_SDL=ON")
	endif()

	# Deliberately the literal "lib/billyfrontier", NOT GNUInstallDirs/CMAKE_INSTALL_LIBDIR:
	# on Fedora/Arch the latter is "lib64", but the launcher wrapper hard-codes "lib" and
	# the $ORIGIN rpath makes the lib-vs-lib64 distinction irrelevant for the private payload.
	set(BF_PRIVATE_LIBDIR "lib/billyfrontier")

	# The installed binary finds its sibling/bundled SDL via $ORIGIN. For an explicitly
	# selected system-SDL build, $ORIGIN is harmless and the loader falls through to the
	# standard paths.
	set_target_properties(${GAME_TARGET} PROPERTIES
		INSTALL_RPATH "$ORIGIN"
		INSTALL_RPATH_USE_LINK_PATH OFF		# don't bake the CI's from-source SDL path into the binary
		BUILD_WITH_INSTALL_RPATH OFF)		# keep the build-tree rpath so in-place runs still work

	# Executable (arch-dependent payload)
	install(TARGETS ${GAME_TARGET} RUNTIME DESTINATION ${BF_PRIVATE_LIBDIR})

	# Bundled SDL3 (self-contained packages only). A source build exposes the real
	# SDL3-shared target; a system package exposes an imported SDL3::SDL3-shared target.
	if(BF_BUNDLE_SDL AND TARGET SDL3-shared)
		install(TARGETS SDL3-shared
			LIBRARY DESTINATION ${BF_PRIVATE_LIBDIR}
			RUNTIME DESTINATION ${BF_PRIVATE_LIBDIR})
	elseif(BF_BUNDLE_SDL AND TARGET SDL3::SDL3-shared)
		set(_sdl_so "")
		get_target_property(_sdl_cfgs SDL3::SDL3-shared IMPORTED_CONFIGURATIONS)
		if(_sdl_cfgs)
			foreach(_c IN LISTS _sdl_cfgs)
				get_target_property(_loc SDL3::SDL3-shared IMPORTED_LOCATION_${_c})
				if(_loc)
					set(_sdl_so "${_loc}")
					break()
				endif()
			endforeach()
		endif()
		if(NOT _sdl_so)
			get_target_property(_sdl_so SDL3::SDL3-shared IMPORTED_LOCATION)
		endif()
		if(_sdl_so)
			get_filename_component(_sdl_libdir "${_sdl_so}" DIRECTORY)
			install(DIRECTORY "${_sdl_libdir}/" DESTINATION ${BF_PRIVATE_LIBDIR}
				FILES_MATCHING PATTERN "libSDL3.so*")
		else()
			message(WARNING "BF_BUNDLE_SDL is ON but SDL3::SDL3-shared has no IMPORTED_LOCATION; SDL will not be bundled")
		endif()
	endif()

	# Launcher wrapper -> <prefix>/bin/billyfrontier
	install(PROGRAMS "${CMAKE_SOURCE_DIR}/packaging/billyfrontier-launcher"
		DESTINATION bin RENAME billyfrontier)

	# Game assets -> <prefix>/share/billyfrontier/Data (no trailing slash keeps the Data/ level,
	# which is exactly what the launcher's cwd-relative lookup expects). Normalize permissions
	# so packaged files are a clean 0644 / dirs 0755 regardless of the source tree.
	install(DIRECTORY "${GAME_DATADIR}" DESTINATION share/billyfrontier
		FILE_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
		DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

	# Desktop entry: patch Exec=BillyFrontier -> Exec=billyfrontier (the installed wrapper). Patch a
	# build-dir copy so the committed .desktop stays intact for the AppImage path in build.py.
	file(READ "${CMAKE_SOURCE_DIR}/packaging/${GAME_IDENTIFIER}.desktop" _bf_desktop)
	string(REPLACE "Exec=${GAME_TARGET}" "Exec=billyfrontier" _bf_desktop "${_bf_desktop}")
	file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/xdg/${GAME_IDENTIFIER}.desktop" CONTENT "${_bf_desktop}")
	install(FILES "${CMAKE_BINARY_DIR}/xdg/${GAME_IDENTIFIER}.desktop" DESTINATION share/applications)

	# AppStream metainfo (modern .metainfo.xml name)
	install(FILES "${CMAKE_SOURCE_DIR}/packaging/${GAME_IDENTIFIER}.appdata.xml"
		DESTINATION share/metainfo RENAME "${GAME_IDENTIFIER}.metainfo.xml")

	# Icon, installed under the app-id name so the desktop file's Icon= resolves via the hicolor theme.
	install(FILES "${CMAKE_SOURCE_DIR}/packaging/${GAME_IDENTIFIER}.png"
		DESTINATION share/icons/hicolor/128x128/apps)

	# Docs + licenses. Debian Policy requires a package copyright file under
	# /usr/share/doc/<package>; generate one containing both the primary license and every
	# bundled dependency notice. Keep separate copies under /usr/share/licenses for Arch
	# and for packagers that expose that convention.
	file(READ "${CMAKE_SOURCE_DIR}/LICENSE.md" _bf_primary_license)
	file(READ "${CMAKE_SOURCE_DIR}/THIRD-PARTY-LICENSES.md" _bf_third_party_licenses)
	file(GENERATE
		OUTPUT "${CMAKE_BINARY_DIR}/billyfrontier-copyright"
		CONTENT "Billy Frontier license and copyright notices\n\n===== Primary license =====\n\n${_bf_primary_license}\n\n===== Third-party notices =====\n\n${_bf_third_party_licenses}\n")
	install(FILES "${CMAKE_SOURCE_DIR}/CHANGELOG.md" "${CMAKE_SOURCE_DIR}/README.md"
		"${CMAKE_SOURCE_DIR}/Instructions.pdf"
		DESTINATION share/doc/billyfrontier)
	install(FILES "${CMAKE_BINARY_DIR}/billyfrontier-copyright"
		DESTINATION share/doc/billyfrontier RENAME copyright)
	install(FILES
		"${CMAKE_SOURCE_DIR}/LICENSE.md"
		"${CMAKE_SOURCE_DIR}/THIRD-PARTY-LICENSES.md"
		DESTINATION share/licenses/billyfrontier)		# Arch convention; harmless elsewhere

	#--------------------------------------------------------------------------
	# CPack: one config emits both .deb and .rpm (Arch/Flatpak don't use CPack)
	#--------------------------------------------------------------------------
	set(CPACK_PACKAGE_NAME "billyfrontier")
	set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
	set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Cowboys in space: duels, shootouts and stampedes")
	set(CPACK_PACKAGE_VENDOR "Pangea Software, Inc. / Billy Frontier contributors")
	set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/jm2/BillyFrontier")
	set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE.md")
	set(CPACK_STRIP_FILES ON)
	set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
	# DEB + RPM both require a non-empty maintainer/contact. Override at configure time with
	# -DCPACK_PACKAGE_CONTACT="Your Name <you@example.com>" when packaging from a fork.
	if(NOT CPACK_PACKAGE_CONTACT)
		set(CPACK_PACKAGE_CONTACT "Billy Frontier maintainers <https://github.com/jm2/BillyFrontier/issues>")
	endif()

	# ---- DEB ----
	set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
	set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
	set(CPACK_DEBIAN_PACKAGE_SECTION "games")
	set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
	set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "${CPACK_PACKAGE_HOMEPAGE_URL}")
	# An SDL built here and bundled dlopen()s its platform libraries, so keep manual
	# dependencies for it. Any other shared SDL comes from the distribution: let
	# dpkg-shlibdeps find its runtime package and version.
	set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
	if(NOT SDL_STATIC AND NOT (BF_BUNDLE_SDL AND BUILD_SDL_FROM_SOURCE))
		set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
	endif()
	set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libgcc-s1, libgl1, libglx0, libopengl0")
	# A source-built SDL dlopen()s these at runtime (not in DT_NEEDED), and only one of
	# X11/Wayland is needed on any given host, so they are Recommends rather than hard Depends.
	set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libx11-6, libxext6, libxcursor1, libxi6, libxrandr2, libxfixes3, libwayland-client0, libxkbcommon0, libasound2 | libasound2t64, libpulse0")

	# ---- RPM ----
	set(CPACK_RPM_FILE_NAME "RPM-DEFAULT")
	set(CPACK_RPM_PACKAGE_LICENSE
		"CC-BY-NC-SA-4.0 AND Zlib AND MIT AND LGPL-2.1-or-later AND BSD-3-Clause AND BSL-1.0 AND CC0-1.0 AND SunPro")
	set(CPACK_RPM_PACKAGE_GROUP "Amusements/Games")
	set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
	# Keep autoreqprov ON: the bundled libSDL3's self-Provides cancels the exe's self-Require,
	# and we still get correct libc/libstdc++/libGL auto-Requires for free. The dlopen'd sonames
	# aren't in DT_NEEDED, so append them by hand (the (64bit) marker covers x86_64 and aarch64).
	set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
	set(CPACK_RPM_PACKAGE_REQUIRES "libX11.so.6()(64bit), libwayland-client.so.0()(64bit), libxkbcommon.so.0()(64bit), libasound.so.2()(64bit), libpulse.so.0()(64bit)")

	set(CPACK_GENERATOR "DEB;RPM")
	include(CPack)
endif()
