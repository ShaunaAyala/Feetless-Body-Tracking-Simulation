add_library(shauna_fbt_simulation_devices STATIC devices.cpp)
target_link_libraries(shauna_fbt_simulation_devices PUBLIC shauna_fbt_simulation_core)

add_library(driver_shauna_fbt_simulation MODULE device_finder.cpp driver.cpp helper.cpp still_hands.cpp tracker.cpp)
target_include_directories(driver_shauna_fbt_simulation SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/openvr)
target_link_libraries(driver_shauna_fbt_simulation PRIVATE shauna_fbt_simulation_devices)
set_target_properties(driver_shauna_fbt_simulation PROPERTIES
	PREFIX ""
	LIBRARY_OUTPUT_DIRECTORY "${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/bin/${SHAUNA_FBT_SIMULATION_DRIVER_PLATFORM}$<0:>"
)
if (MINGW)
	target_link_options(driver_shauna_fbt_simulation PRIVATE -static)
elseif (UNIX)
	target_link_options(driver_shauna_fbt_simulation PRIVATE -static-libstdc++ -static-libgcc -Wl,--no-undefined
		-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/symbols.map)
	set_property(TARGET driver_shauna_fbt_simulation APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/symbols.map)
endif()

file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/version.txt CONTENT "${PROJECT_VERSION}\n")
file(GLOB_RECURSE SHAUNA_FBT_SIMULATION_DRIVER_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/*)
set_property(TARGET driver_shauna_fbt_simulation APPEND PROPERTY LINK_DEPENDS ${SHAUNA_FBT_SIMULATION_DRIVER_FILES}
	${CMAKE_CURRENT_SOURCE_DIR}/LEEME-README.txt ${CMAKE_CURRENT_SOURCE_DIR}/driver.vrdrivermanifest)
add_custom_command(TARGET driver_shauna_fbt_simulation POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_BINARY_DIR}/version.txt ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/version.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/driver.vrdrivermanifest ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/driver.vrdrivermanifest
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/resources ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/resources
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/LEEME-README.txt ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/LEEME-README.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/LICENSE.txt
	COMMAND ${CMAKE_COMMAND} -E make_directory ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/eigen/COPYING.MPL2 ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/eigen.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/glm/copying.txt ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/glm.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/json/LICENSE.MIT ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/nlohmann-json.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/magic_enum/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/magic-enum.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/openvr/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/openvr.txt
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/third_party/webxr-input-profiles/LICENSE ${SHAUNA_FBT_SIMULATION_DRIVER_DIR}/licenses/webxr-input-profiles.txt
	VERBATIM
)
