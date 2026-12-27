cmake_minimum_required(VERSION 3.25)
project(winpointer4linux VERSION 0.1.0 LANGUAGES CXX)

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
	set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/.local" CACHE PATH "Per-user installation" FORCE)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(CTest)

set(FORMAT_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/scripts/format.sh")
add_custom_target(format COMMAND "${FORMAT_SCRIPT}" VERBATIM)
add_custom_target(format-check COMMAND "${FORMAT_SCRIPT}" --check VERBATIM)

find_package(PkgConfig REQUIRED)
pkg_check_modules(INPUT REQUIRED IMPORTED_TARGET libinput libudev gobject-2.0)

set(WINDOWS_POINTER_BUILD_PLUGIN OFF CACHE BOOL "" FORCE)
set(WINDOWS_POINTER_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/windows-pointer-linux)

add_library(core STATIC src/motion.cpp src/config.cpp src/compatibility.cpp)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC windows_pointer::engine PkgConfig::INPUT)

add_library(winpointer4linux-gnome SHARED src/adapter.cpp)
target_link_libraries(winpointer4linux-gnome PRIVATE core ${CMAKE_DL_LIBS})
target_link_options(winpointer4linux-gnome PRIVATE
	"LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/exports.map"
	"LINKER:-z,defs"
	"LINKER:-z,now"
)

configure_file(scripts/check-gnome.sh check-gnome.sh COPYONLY)
add_executable(winpointer4linux src/cli.cpp)
target_link_libraries(winpointer4linux PRIVATE core)

foreach(t core winpointer4linux winpointer4linux-gnome)
	target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endforeach()

install(TARGETS winpointer4linux winpointer4linux-gnome
	RUNTIME DESTINATION bin LIBRARY DESTINATION lib/winpointer4linux)
install(PROGRAMS scripts/check-gnome.sh DESTINATION lib/winpointer4linux)
install(FILES third_party/windows-pointer-linux/LICENSE DESTINATION lib/winpointer4linux
	RENAME LICENSE.windows-pointer-linux)

if(BUILD_TESTING)
	find_package(GTest REQUIRED)
	find_path(SDL3_INCLUDE_DIR SDL3/SDL.h)
	find_library(SDL3_LIB NAMES libSDL3.so.0 SDL3)
	if(SDL3_INCLUDE_DIR AND SDL3_LIB)
		add_executable(relative-test tests/relative.cpp)
		target_include_directories(relative-test PRIVATE ${SDL3_INCLUDE_DIR})
		target_link_libraries(relative-test PRIVATE ${SDL3_LIB})
	endif()

	add_library(headless-fixture SHARED tests/fixture.cpp)
	target_link_libraries(headless-fixture PRIVATE core ${CMAKE_DL_LIBS})

	add_executable(motion_test tests/motion_test.cpp tests/compatibility_test.cpp)
	target_link_libraries(motion_test PRIVATE core GTest::gtest_main)
	include(GoogleTest)
	gtest_discover_tests(motion_test)
endif()
