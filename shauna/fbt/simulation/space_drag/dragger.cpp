#include "shauna/fbt/simulation/space_drag/dragger.h"

#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace shauna::fbt::simulation
{
namespace
{
constexpr int64_t together = 300'000'000;

constexpr int64_t second = 1'000'000'000;
}

dragger::dragger(vr::IVRSystem & system, vr::IVRInput & input, vr::IVROverlay & overlays, vr::IVRChaperoneSetup & setup, vr::IVRApplications & applications, vr::IVRDebug & driver, messenger & to_driver, const std::filesystem::path & manifest) :
        system(system), input(input), overlays(overlays), applications(applications), driver(driver), to_driver(to_driver), space(setup)
{
	auto check = [](vr::EVRInputError error) {
		if (error != vr::VRInputError_None)
			throw std::runtime_error(format_text("drag.buttons", int(error)));
	};
	const auto path = manifest.u8string();
	check(input.SetActionManifestPath(std::string(path.begin(), path.end()).c_str()));
	check(input.GetActionSetHandle("/actions/main", &set));
	for (size_t i = 0; i < actions.size(); ++i)
		check(input.GetActionHandle((std::string("/actions/main/in/") + button_names[i]).c_str(), &actions[i]));
	check(input.GetActionHandle("/actions/main/out/haptic", &haptic));
	check(input.GetInputSourceHandle("/user/hand/left", &sides[0]));
	check(input.GetInputSourceHandle("/user/hand/right", &sides[1]));
}

void dragger::start_over()
{
	stop_dragging();
	drag.clear();
	bed = {};
	space.restore();
	known = false;
}

bool dragger::know_room()
{
	known = space.read();
	universe = current_universe();
	if (not known)
		log_warning("drag.room");
	return known;
}

void dragger::place_room()
{
	const auto offset = drag.offset() + glm::vec3(0, bed.now, 0);
	if (offset == glm::vec3{})
		space.restore();
	else if (known)
		space.move(offset);
}

void dragger::move_bed(const settings & current, int64_t now)
{
	if (now < bed_wait)
		return;
	if (const float height = current.bed_raise(); height != bed.to)
	{
		if (not known and not know_room())
		{
			bed_wait = now + second;
			return;
		}
		if (height == 0)
			log_info("bed.off");
		else
			log_info("bed.on", height * 100);
		bed = {.from = bed.now, .to = height, .now = bed.now, .part = 0};
		bed_moved = now;
	}
	if (bed.now == bed.to)
		return;
	constexpr int64_t longest = second / 30;
	bed.part = std::min(bed.part + float(std::min(now - bed_moved, longest)) / (0.5f * second), 1.f);
	bed_moved = now;
	const float part = bed.part;
	bed.now = part < 1 ? std::lerp(bed.from, bed.to, part * part * (3 - 2 * part)) : bed.to;
	place_room();
}

void dragger::stop_dragging()
{
	drag.stop();
	drag_on = false;
	drag_turned.reset();
}

uint64_t dragger::current_universe()
{
	return system.GetUint64TrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_CurrentUniverseId_Uint64, nullptr);
}

std::optional<glm::vec3> dragger::hand()
{
	vr::InputOriginInfo_t origin{};
	if (input.GetOriginTrackedDeviceInfo(sides[held], &origin, sizeof(origin)) != vr::VRInputError_None or origin.trackedDeviceIndex >= vr::k_unMaxTrackedDeviceCount)
		return std::nullopt;
	vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
	system.GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseRawAndUncalibrated, 0, poses, vr::k_unMaxTrackedDeviceCount);
	const auto & pose = poses[origin.trackedDeviceIndex];
	if (not pose.bPoseIsValid or not pose.bDeviceIsConnected)
		return std::nullopt;
	const auto & m = pose.mDeviceToAbsoluteTracking.m;
	return glm::vec3(m[0][3], m[1][3], m[2][3]);
}

void dragger::pulse(float duration, int side)
{
	input.TriggerHapticVibrationAction(haptic, 0, duration, 100, 0.6f, sides[side]);
}

void dragger::read(int side)
{
	const uint8_t before = pressed[side];
	uint8_t now = 0, given = 0;
	for (size_t i = 0; i < actions.size(); ++i)
	{
		const uint8_t bit = uint8_t(1 << i);
		if (bit & (trigger | grip))
		{
			vr::InputAnalogActionData_t data{};
			if (input.GetAnalogActionData(actions[i], &data, sizeof(data), sides[side]) != vr::VRInputError_None or not data.bActive)
				continue;
			given |= bit;
			if (data.x > (before & bit ? 0.3f : 0.6f))
				now |= bit;
		}
		else
		{
			vr::InputDigitalActionData_t data{};
			if (input.GetDigitalActionData(actions[i], &data, sizeof(data), sides[side]) != vr::VRInputError_None or not data.bActive)
				continue;
			given |= bit;
			if (data.bState)
				now |= bit;
		}
	}
	pressed[side] = now;

	constexpr int most = 300;
	const std::string & name = text(side == 0 ? "driver.left" : "driver.right");
	if (std::exchange(available[side], given) != given and lines < most)
	{
		++lines;
		if (given)
			log_info("buttons.given", name, combination{.held = given, .hand = {}}.to_text());
		else
			log_info("buttons.none", name);
	}
	if ((now & ~before) and (now & ~(trigger | grip) or now == (trigger | grip)) and lines < most)
	{
		++lines;
		log_info("buttons.pressed", name, combination{.held = now, .hand = {}}.to_text());
	}
}

void dragger::look_for_game(const settings & current, int64_t now)
{
	if (not current.wants_simple_mode())
	{
		game.clear();
		game_id = 0;
		next_game = 0;
		return;
	}
	if (now < next_game)
		return;
	next_game = now + 250'000'000;
	const uint32_t id = applications.GetCurrentSceneProcessId();
	if (id == game_id and (id == 0 or not game.empty()))
		return;
	game_id = id;
	const auto next = platform::process_name(id);
	if (std::exchange(game, next) == next)
		return;
	constexpr int most = 300;
	if (lines < most)
	{
		++lines;
		log_info(game.empty() ? "simple.no_game" : "simple.game", game);
	}
}

std::string dragger::ask_driver(const std::string & request)
{
	char answer[256]{};
	for (vr::TrackedDeviceIndex_t i = 0; i < vr::k_unMaxTrackedDeviceCount; ++i)
	{
		char serial[64]{};
		if (system.GetTrackedDeviceClass(i) != vr::TrackedDeviceClass_GenericTracker)
			continue;
		system.GetStringTrackedDeviceProperty(i, vr::Prop_SerialNumber_String, serial, sizeof(serial), nullptr);
		if (not std::string_view(serial).starts_with("shauna_fbt_simulation_"))
			continue;
		driver.DriverDebugRequest(i, request.c_str(), answer, sizeof(answer) - 1);
		break;
	}
	return answer;
}

void dragger::move_legs(const settings & current, int64_t now)
{
	const auto & wanted = current.buttons.legs;
	const bool dragging = drag.dragging() and now - held_since > together;
	const std::array busy{dragging and held == 0, dragging and held == 1};
	const auto changed = legs.update({wanted.in(pressed[0]), wanted.in(pressed[1])}, {not busy[0], not busy[1]}, current.wants_legs_by_hand() and not current.simple_in(game), current.buttons.legs_mode, {bool(pressed[0] & wanted.held), bool(pressed[1] & wanted.held)});
	for (int side = 0; side < 2; ++side)
	{
		if (not(changed & (1 << side)))
			continue;
		if (not drag.dragging() or held == side)
			drag.stop();
		const bool on = legs.active() & (1 << side);
		pulse(on ? 0.12f : 0.04f, side);
		log_info(on ? "legs.on" : "legs.off", text(side == 0 ? "driver.left" : "driver.right"));
	}
}

void dragger::tell_driver(int64_t now, bool paused, const std::string & error)
{
	const uint8_t active = legs.active();
	to_driver.tell({
	        .connected = error.empty(),
	        .paused = paused,
	        .error = error,
	        .legs = active,
	        .given = {available[0].value_or(0), available[1].value_or(0)},
	        .pressed = pressed,
	        .game = game,
	});
	if (to_driver.heard())
	{
		told = asked = active;
		game_asked = game;
		return;
	}
	if (game != game_asked or (not game.empty() and now >= next_game_tell))
	{
		game_asked = game;
		next_game_tell = now + 1'000'000'000;
		ask_driver("game " + game);
	}
	if ((active == 0 and told == 0) or (active == asked and now < next_tell))
		return;
	asked = active;
	next_tell = now + 250'000'000;

	const auto answer = ask_driver("feet " + std::to_string(active));
	if (answer.contains("\"feet\": " + std::to_string(active)))
		told = active;
	else if (not std::exchange(no_answer, true))
		log_warning("legs.no_answer", answer);
}

bool dragger::update(const settings & current, int64_t now)
{
	vr::VREvent_t event;
	while (system.PollNextEvent(&event, sizeof(event)))
	{
		switch (event.eventType)
		{
			case vr::VREvent_Quit:
				system.AcknowledgeQuit_Exiting();
				return false;
			case vr::VREvent_ChaperoneUniverseHasChanged:
				if (known and current_universe() != universe)
					start_over();
				break;
			case vr::VREvent_ChaperoneRoomSetupStarting:
				start_over();
				bed_wait = now + 120 * second;
				break;
			case vr::VREvent_ChaperoneRoomSetupCommitted:
			case vr::VREvent_StandingZeroPoseReset:
				if (event.eventType == vr::VREvent_StandingZeroPoseReset and bed_moved >= 0 and now - bed_moved < second and drag.offset() == glm::vec3{})
					break;
				start_over();
				bed_wait = 0;
				break;
			default:
				break;
		}
	}

	look_for_game(current, now);
	move_bed(current, now);

	vr::VRActiveActionSet_t active{};
	active.ulActionSet = set;
	const auto error = input.UpdateActionState(&active, sizeof(active), 1);
	if (error != update_error and error != vr::VRInputError_None)
		log_warning("drag.buttons", int(error));
	update_error = error;
	if (const bool menu = overlays.IsDashboardVisible(); error != vr::VRInputError_None or menu)
	{
		stop_dragging();
		legs.stop();
		pressed = {};
		tell_driver(now, menu, error != vr::VRInputError_None ? format_text("drag.buttons", int(error)) : std::string());
		return true;
	}

	read(0);
	read(1);
	move_legs(current, now);
	tell_driver(now, false);

	const bool drags = current.wants_space_drag() and not current.simple_in(game);
	if (drags)
		move_room(current, now);
	else if (dragged)
	{
		stop_dragging();
		drag.clear();
		place_room();
	}
	dragged = drags;
	return true;
}

bool dragger::asks(const combination & wanted, bool & blocked) const
{
	const int side = wanted.hand.value_or(1);
	const bool down = wanted.in(pressed[side]);
	blocked = down and (blocked or legs.used(side));
	return down and not blocked;
}

bool dragger::wants_to_drag(const settings & current, int64_t now)
{
	const bool down = asks(current.buttons.drag, drag_blocked);
	const bool was_down = std::exchange(drag_down, down);
	if (current.buttons.drag_mode == press_mode::hold)
	{
		drag_on = false;
		const int side = current.buttons.drag.hand.value_or(1);
		return down or (drag.dragging() and held == side and pressed[side] & current.buttons.drag.held and not legs.used(side));
	}
	if (down and not was_down)
	{
		drag_on = not drag_on;
		drag_turned = now;
	}
	else if (drag_blocked and drag_turned)
	{
		if (now - *drag_turned <= together)
			drag_on = not drag_on;
		drag_turned.reset();
	}
	else if (not down)
		drag_turned.reset();
	return drag_on;
}

void dragger::move_room(const settings & current, int64_t now)
{
	const bool pulling = wants_to_drag(current, now);
	const bool resetting = asks(current.buttons.drag_back, back_blocked);
	if (not drag.dragging())
		held = current.buttons.drag.hand.value_or(1);

	const bool was_dragging = drag.dragging();
	const auto offset = drag.update(
	        {.drag = pulling, .reset = resetting, .hand = pulling ? hand() : std::nullopt},
	        {.speed = current.space_drag.speed, .invert = current.space_drag.invert, .vertical = current.space_drag.vertical},
	        now);

	if (drag.dragging() and not was_dragging)
	{
		held_since = now;
		if ((drag.offset() == glm::vec3{} and bed.now == 0) or not known)
			know_room();
		pulse(0.02f, held);
	}
	else if (was_dragging and not drag.dragging() and current.buttons.drag_mode == press_mode::toggle)
		pulse(0.02f, held);
	if (offset and *offset == glm::vec3{})
	{
		place_room();
		pulse(0.06f, current.buttons.drag_back.hand.value_or(0));
	}
	else if (offset)
		place_room();
}
}
