add_library(shauna_fbt_simulation_dragger STATIC dragger.cpp room.cpp)
target_include_directories(shauna_fbt_simulation_dragger SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/third_party/openvr)
target_link_libraries(shauna_fbt_simulation_dragger PUBLIC shauna_fbt_simulation_core)

add_executable(shauna_fbt_simulation_space_drag main.cpp vr_client.cpp)
target_link_libraries(shauna_fbt_simulation_space_drag PRIVATE shauna_fbt_simulation_dragger ${CMAKE_DL_LIBS})
set_target_properties(shauna_fbt_simulation_space_drag PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/bin/${SHAUNA_FBT_SIMULATION_DRIVER_PLATFORM}$<0:>"
	WIN32_EXECUTABLE ON
)
if (MSVC)
	target_link_options(shauna_fbt_simulation_space_drag PRIVATE /ENTRY:mainCRTStartup)
elseif (MINGW)
	target_link_options(shauna_fbt_simulation_space_drag PRIVATE -static)
else()
	target_link_options(shauna_fbt_simulation_space_drag PRIVATE -static-libstdc++ -static-libgcc)
endif()
add_custom_command(TARGET shauna_fbt_simulation_space_drag POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/resources ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/space_drag
	VERBATIM
)
