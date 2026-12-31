#include "shauna/fbt/simulation/space_drag/dragger.h"

#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/text.h"

#include <stdexcept>
#include <string>

namespace shauna::fbt::simulation
{
dragger::dragger(vr::IVRSystem & system, vr::IVRInput & input, vr::IVRChaperoneSetup & setup, const std::filesystem::path & actions) :
        system(system), input(input), space(setup)
{
	auto check = [](vr::EVRInputError error) {
		if (error != vr::VRInputError_None)
			throw std::runtime_error(format_text("drag.buttons", int(error)));
	};
	const auto path = actions.u8string();
	check(input.SetActionManifestPath(std::string(path.begin(), path.end()).c_str()));
	check(input.GetActionSetHandle("/actions/main", &set));
	check(input.GetActionHandle("/actions/main/in/drag", &pull));
	check(input.GetActionHandle("/actions/main/in/reset", &back));
	check(input.GetActionHandle("/actions/main/out/haptic", &haptic));
}

void dragger::start_over()
{
	drag.clear();
	space.restore();
	known = false;
}

uint64_t dragger::current_universe()
{
	return system.GetUint64TrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_CurrentUniverseId_Uint64, nullptr);
}

std::optional<vr::VRInputValueHandle_t> dragger::pressed(vr::VRActionHandle_t action)
{
	vr::InputDigitalActionData_t data{};
	if (input.GetDigitalActionData(action, &data, sizeof(data), vr::k_ulInvalidInputValueHandle) != vr::VRInputError_None or not data.bActive or not data.bState)
		return std::nullopt;
	return data.activeOrigin;
}

std::optional<glm::vec3> dragger::hand()
{
	vr::InputOriginInfo_t origin{};
	if (input.GetOriginTrackedDeviceInfo(held, &origin, sizeof(origin)) != vr::VRInputError_None or origin.trackedDeviceIndex >= vr::k_unMaxTrackedDeviceCount)
		return std::nullopt;
	vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
	system.GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseRawAndUncalibrated, 0, poses, vr::k_unMaxTrackedDeviceCount);
	const auto & pose = poses[origin.trackedDeviceIndex];
	if (not pose.bPoseIsValid or not pose.bDeviceIsConnected)
		return std::nullopt;
	const auto & m = pose.mDeviceToAbsoluteTracking.m;
	return glm::vec3(m[0][3], m[1][3], m[2][3]);
}

void dragger::pulse(float duration, vr::VRInputValueHandle_t where)
{
	input.TriggerHapticVibrationAction(haptic, 0, duration, 100, 0.6f, where);
}

bool dragger::update(const settings::drag & current, int64_t now)
{
	vr::VREvent_t event;
	while (system.PollNextEvent(&event, sizeof(event)))
	{
		switch (event.eventType)
		{
			case vr::VREvent_Quit:
				system.AcknowledgeQuit_Exiting();
				return false;
			case vr::VREvent_DashboardActivated:
				dashboard = true;
				break;
			case vr::VREvent_DashboardDeactivated:
				dashboard = false;
				break;
			case vr::VREvent_ChaperoneUniverseHasChanged:
				if (known and current_universe() != universe)
					start_over();
				break;
			case vr::VREvent_ChaperoneRoomSetupStarting:
			case vr::VREvent_ChaperoneRoomSetupCommitted:
			case vr::VREvent_StandingZeroPoseReset:
				start_over();
				break;
			default:
				break;
		}
	}

	vr::VRActiveActionSet_t active{};
	active.ulActionSet = set;
	if (input.UpdateActionState(&active, sizeof(active), 1) != vr::VRInputError_None or dashboard)
	{
		drag.stop();
		return true;
	}

	const auto pulling = pressed(pull);
	const auto resetting = pressed(back);
	if (pulling and not drag.dragging())
		held = *pulling;

	const bool was_dragging = drag.dragging();
	const auto offset = drag.update(
	        {.drag = pulling.has_value(), .reset = resetting.has_value(), .hand = pulling ? hand() : std::nullopt},
	        {.speed = current.speed, .invert = current.invert, .vertical = current.vertical},
	        now);

	if (drag.dragging() and not was_dragging)
	{
		if (drag.offset() == glm::vec3{} or not known)
		{
			known = space.read();
			universe = current_universe();
			if (not known)
				log_warning("drag.room");
		}
		pulse(0.02f, held);
	}
	if (offset and *offset == glm::vec3{})
	{
		space.restore();
		pulse(0.06f, resetting.value_or(vr::k_ulInvalidInputValueHandle));
	}
	else if (offset and known)
		space.move(*offset);
	return true;
}
}
