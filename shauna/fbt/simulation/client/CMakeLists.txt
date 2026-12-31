add_library(shauna_fbt_simulation_client STATIC program.cpp vr_client.cpp)
target_include_directories(shauna_fbt_simulation_client SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/third_party/openvr)
target_link_libraries(shauna_fbt_simulation_client PUBLIC shauna_fbt_simulation_core ${CMAKE_DL_LIBS})

function(shauna_fbt_simulation_program target)
	set_target_properties(${target} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/bin/${SHAUNA_FBT_SIMULATION_DRIVER_PLATFORM}$<0:>"
		WIN32_EXECUTABLE ON
	)
	if (MSVC)
		target_link_options(${target} PRIVATE /ENTRY:mainCRTStartup)
	elseif (MINGW)
		target_link_options(${target} PRIVATE -static)
	else()
		target_link_options(${target} PRIVATE -static-libstdc++ -static-libgcc)
	endif()
endfunction()

function(shauna_fbt_simulation_resources target FBT_ABOUT FBT_EXTRA)
	if (WIN32)
		string(REPLACE "." "," FBT_VERSION_LIST ${PROJECT_VERSION})
		get_target_property(FBT_FILE ${target} OUTPUT_NAME)
		if (NOT FBT_FILE)
			set(FBT_FILE ${target})
		endif()
		configure_file(${PROJECT_SOURCE_DIR}/shauna/fbt/simulation/client/program.rc.in ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc @ONLY)
		target_sources(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc)
	endif()
endfunction()
