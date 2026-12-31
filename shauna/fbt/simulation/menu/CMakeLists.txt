add_library(shauna_fbt_simulation_widgets STATIC
	painter.cpp
	widgets.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_draw.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_tables.cpp
	${PROJECT_SOURCE_DIR}/third_party/imgui/imgui_widgets.cpp
)
target_include_directories(shauna_fbt_simulation_widgets SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/third_party/imgui PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_compile_definitions(shauna_fbt_simulation_widgets PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEFAULT_FONT IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)
target_link_libraries(shauna_fbt_simulation_widgets PUBLIC shauna_fbt_simulation_core)

add_library(shauna_fbt_simulation_panel STATIC link.cpp panel.cpp)
target_link_libraries(shauna_fbt_simulation_panel PUBLIC shauna_fbt_simulation_widgets)

if (WIN32)
	add_library(shauna_fbt_simulation_window STATIC window_windows.cpp update.cpp)
	target_link_libraries(shauna_fbt_simulation_window PUBLIC gdi32 shell32 user32 winhttp)
else()
	find_package(X11 REQUIRED)
	add_library(shauna_fbt_simulation_window STATIC window_linux.cpp update.cpp)
	target_link_libraries(shauna_fbt_simulation_window PUBLIC X11::X11)
endif()
target_link_libraries(shauna_fbt_simulation_window PUBLIC shauna_fbt_simulation_panel)

add_executable(shauna_fbt_simulation_menu main.cpp dashboard.cpp)
target_link_libraries(shauna_fbt_simulation_menu PRIVATE shauna_fbt_simulation_window shauna_fbt_simulation_client)
shauna_fbt_simulation_program(shauna_fbt_simulation_menu)
shauna_fbt_simulation_resources(shauna_fbt_simulation_menu "FBT Simulation" "")
file(GLOB_RECURSE SHAUNA_FBT_SIMULATION_MENU_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/*)
set_property(TARGET shauna_fbt_simulation_menu APPEND PROPERTY LINK_DEPENDS ${SHAUNA_FBT_SIMULATION_MENU_FILES})
add_custom_command(TARGET shauna_fbt_simulation_menu POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/resources ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/menu
	COMMAND ${CMAKE_COMMAND} -E make_directory ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/imgui/LICENSE.txt ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/imgui.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/stb/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/stb.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/inter/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/inter.txt
	VERBATIM
)
