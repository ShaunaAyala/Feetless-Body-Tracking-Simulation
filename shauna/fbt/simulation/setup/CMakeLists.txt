set(programs driver_shauna_fbt_simulation shauna_fbt_simulation_space_drag shauna_fbt_simulation_menu)
add_custom_command(OUTPUT ${SHAUNA_FBT_SIMULATION_PACKAGE}
	COMMAND ${CMAKE_COMMAND} -E tar czf ${SHAUNA_FBT_SIMULATION_PACKAGE} --format=gnutar shauna_fbt_simulation
	WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
	DEPENDS ${programs}
	VERBATIM
)
add_custom_target(shauna_fbt_simulation_package DEPENDS ${SHAUNA_FBT_SIMULATION_PACKAGE})

add_library(shauna_fbt_simulation_installer STATIC assistant.cpp install.cpp)
target_include_directories(shauna_fbt_simulation_installer SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_link_libraries(shauna_fbt_simulation_installer PUBLIC shauna_fbt_simulation_window)

add_executable(shauna_fbt_simulation_setup main.cpp)
if (WIN32)
	target_link_libraries(shauna_fbt_simulation_installer PUBLIC advapi32 ole32 shell32 uuid)
	target_sources(shauna_fbt_simulation_installer PRIVATE system_windows.cpp)
else()
	target_sources(shauna_fbt_simulation_installer PRIVATE system_linux.cpp)
	set_source_files_properties(system_linux.cpp PROPERTIES
		COMPILE_DEFINITIONS SHAUNA_FBT_SIMULATION_PACKAGE="${SHAUNA_FBT_SIMULATION_PACKAGE}"
		OBJECT_DEPENDS ${SHAUNA_FBT_SIMULATION_PACKAGE}
	)
	add_dependencies(shauna_fbt_simulation_installer shauna_fbt_simulation_package)
endif()
add_dependencies(shauna_fbt_simulation_setup shauna_fbt_simulation_package)
target_link_libraries(shauna_fbt_simulation_setup PRIVATE shauna_fbt_simulation_installer)
shauna_fbt_simulation_program(shauna_fbt_simulation_setup)
set_target_properties(shauna_fbt_simulation_setup PROPERTIES
	OUTPUT_NAME FBT-Simulation-Setup
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/setup$<0:>"
)
shauna_fbt_simulation_resources(shauna_fbt_simulation_setup "FBT Simulation Setup" "100 RCDATA \"${SHAUNA_FBT_SIMULATION_PACKAGE}\"")
if (WIN32)
	set_property(SOURCE ${CMAKE_CURRENT_BINARY_DIR}/shauna_fbt_simulation_setup.rc PROPERTY OBJECT_DEPENDS ${SHAUNA_FBT_SIMULATION_PACKAGE})
endif()
