#pragma once

#include "shauna/fbt/simulation/space_drag/room.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/space_drag.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace shauna::fbt::simulation
{
class dragger
{
	vr::IVRSystem & system;
	vr::IVRInput & input;
	room space;
	space_drag drag;
	vr::VRActionSetHandle_t set = vr::k_ulInvalidActionSetHandle;
	vr::VRActionHandle_t pull = vr::k_ulInvalidActionHandle;
	vr::VRActionHandle_t back = vr::k_ulInvalidActionHandle;
	vr::VRActionHandle_t haptic = vr::k_ulInvalidActionHandle;
	vr::VRInputValueHandle_t held = vr::k_ulInvalidInputValueHandle;
	bool dashboard = false;
	bool known = false;
	uint64_t universe = 0;

	void start_over();
	uint64_t current_universe();
	std::optional<vr::VRInputValueHandle_t> pressed(vr::VRActionHandle_t);
	std::optional<glm::vec3> hand();
	void pulse(float duration, vr::VRInputValueHandle_t = vr::k_ulInvalidInputValueHandle);

public:
	dragger(vr::IVRSystem &, vr::IVRInput &, vr::IVRChaperoneSetup &, const std::filesystem::path & actions);

	bool update(const settings::drag &, int64_t now);
};
}
