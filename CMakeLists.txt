cmake_minimum_required(VERSION 3.25)
project(shauna_fbt_simulation
	VERSION 0.11.0
	DESCRIPTION "Feetless Body Tracking Simulation (FBT Simulation)"
	LANGUAGES CXX
)
if (WIN32)
	enable_language(RC)
endif()

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(SHAUNA_FBT_SIMULATION_DRIVER "Build the SteamVR driver" ON)
option(SHAUNA_FBT_SIMULATION_TESTS "Build the tests" ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
find_package(Threads REQUIRED)

add_library(shauna_fbt_simulation_options INTERFACE)
if (MSVC)
	target_compile_options(shauna_fbt_simulation_options INTERFACE /utf-8 /permissive- /bigobj /W3 /fp:precise)
else()
	target_compile_options(shauna_fbt_simulation_options INTERFACE -Wall)
endif()
if (WIN32)
	target_compile_definitions(shauna_fbt_simulation_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
endif()

file(GLOB SHAUNA_FBT_SIMULATION_LOCALES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/locales/*.json)
set(SHAUNA_FBT_SIMULATION_LOCALES_SOURCE "#include <utility>\n\nnamespace\n{\n")
set(SHAUNA_FBT_SIMULATION_LOCALES_LIST "")
list(LENGTH SHAUNA_FBT_SIMULATION_LOCALES SHAUNA_FBT_SIMULATION_LOCALES_COUNT)
foreach (path IN LISTS SHAUNA_FBT_SIMULATION_LOCALES)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${path})
	get_filename_component(code ${path} NAME_WE)
	file(READ ${path} content HEX)
	string(REGEX REPLACE "(..)" "0x\\1," content "${content}")
	string(REGEX REPLACE "((0x..,)(0x..,)(0x..,)(0x..,)(0x..,)(0x..,)(0x..,)(0x..,)(0x..,))" "\\1\n" content "${content}")
	string(APPEND SHAUNA_FBT_SIMULATION_LOCALES_SOURCE "constexpr unsigned char ${code}[] = {\n${content}0};\n")
	string(APPEND SHAUNA_FBT_SIMULATION_LOCALES_LIST "{\"${code}\", ${code}},\n")
endforeach()
string(APPEND SHAUNA_FBT_SIMULATION_LOCALES_SOURCE "} // namespace\n\nnamespace shauna::fbt::simulation\n{\nextern const std::pair<const char *, const unsigned char *> embedded_locales[] = {\n${SHAUNA_FBT_SIMULATION_LOCALES_LIST}};\nextern const int embedded_locales_count = ${SHAUNA_FBT_SIMULATION_LOCALES_COUNT};\n} // namespace shauna::fbt::simulation\n")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/locales.cpp CONTENT "${SHAUNA_FBT_SIMULATION_LOCALES_SOURCE}" @ONLY)

add_library(shauna_fbt_simulation_core STATIC
	shauna/fbt/simulation/core/body_poses.cpp
	shauna/fbt/simulation/core/body_solver.cpp
	shauna/fbt/simulation/core/buttons.cpp
	shauna/fbt/simulation/core/control.cpp
	shauna/fbt/simulation/core/custom_pose.cpp
	shauna/fbt/simulation/core/device_names.cpp
	shauna/fbt/simulation/core/local_client.cpp
	shauna/fbt/simulation/core/local_server.cpp
	shauna/fbt/simulation/core/log.cpp
	shauna/fbt/simulation/core/platform.cpp
	shauna/fbt/simulation/core/presence.cpp
	shauna/fbt/simulation/core/report.cpp
	shauna/fbt/simulation/core/settings.cpp
	shauna/fbt/simulation/core/sound.cpp
	shauna/fbt/simulation/core/body_simulation.cpp
	shauna/fbt/simulation/core/text.cpp
	shauna/fbt/simulation/core/vrchat_log.cpp
	shauna/fbt/simulation/core/vrchat_options.cpp
	shauna/fbt/simulation/core/vrchat_triggers.cpp
	${CMAKE_CURRENT_BINARY_DIR}/locales.cpp
)
target_include_directories(shauna_fbt_simulation_core PUBLIC ${PROJECT_SOURCE_DIR})
target_include_directories(shauna_fbt_simulation_core SYSTEM PUBLIC third_party/eigen third_party/glm third_party/json third_party/magic_enum)
target_compile_definitions(shauna_fbt_simulation_core PUBLIC SHAUNA_FBT_SIMULATION_VERSION="${PROJECT_VERSION}")
target_link_libraries(shauna_fbt_simulation_core PUBLIC shauna_fbt_simulation_options Threads::Threads ${CMAKE_DL_LIBS})
if (WIN32)
	target_link_libraries(shauna_fbt_simulation_core PUBLIC advapi32 ole32 shell32 uuid winmm ws2_32)
endif()

if (SHAUNA_FBT_SIMULATION_DRIVER)
	set(SHAUNA_FBT_SIMULATION_DRIVER_DIR ${CMAKE_BINARY_DIR}/shauna_fbt_simulation)
	if (WIN32)
		set(SHAUNA_FBT_SIMULATION_DRIVER_PLATFORM win64)
	else()
		set(SHAUNA_FBT_SIMULATION_DRIVER_PLATFORM linux64)
	endif()
	set(SHAUNA_FBT_SIMULATION_PACKAGE ${CMAKE_BINARY_DIR}/package.tar.gz)
	add_subdirectory(shauna/fbt/simulation/driver)
	add_subdirectory(shauna/fbt/simulation/client)
	add_subdirectory(shauna/fbt/simulation/menu)
	add_subdirectory(shauna/fbt/simulation/space_drag)
	add_subdirectory(shauna/fbt/simulation/setup)
endif()
if (SHAUNA_FBT_SIMULATION_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()
