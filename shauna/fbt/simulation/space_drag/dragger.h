#pragma once

#include "shauna/fbt/simulation/core/buttons.h"
#include "shauna/fbt/simulation/space_drag/messenger.h"
#include "shauna/fbt/simulation/space_drag/room.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/space_drag.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace shauna::fbt::simulation
{
class dragger
{
	vr::IVRSystem & system;
	vr::IVRInput & input;
	vr::IVROverlay & overlays;
	vr::IVRApplications & applications;
	vr::IVRDebug & driver;
	messenger & to_driver;
	room space;
	space_drag drag;
	leg_buttons legs;
	vr::VRActionSetHandle_t set = vr::k_ulInvalidActionSetHandle;
	std::array<vr::VRActionHandle_t, button_names.size()> actions{};
	vr::VRActionHandle_t haptic = vr::k_ulInvalidActionHandle;
	std::array<vr::VRInputValueHandle_t, 2> sides{};
	int held = 0;
	int64_t held_since = 0;
	bool drag_on = false, drag_down = false;
	std::optional<int64_t> drag_turned;
	std::optional<vr::EVRInputError> update_error;
	bool known = false;
	uint64_t universe = 0;
	bool dragged = false;

	struct
	{
		float from = 0, to = 0, now = 0;
		int64_t start = 0;
	} bed;
	int64_t bed_wait = 0;
	int64_t bed_moved = -1;

	uint8_t told = 0;
	uint8_t asked = 0;
	int64_t next_tell = 0;
	bool no_answer = false;
	std::array<uint8_t, 2> pressed{};
	std::array<std::optional<uint8_t>, 2> available;
	bool drag_blocked = false, back_blocked = false;
	int lines = 0;
	std::string game, game_asked;
	uint32_t game_id = 0;
	int64_t next_game = 0, next_game_tell = 0;

	void start_over();
	bool know_room();
	void place_room();
	void move_bed(const settings &, int64_t now);
	uint64_t current_universe();
	void read(int side);
	void look_for_game(const settings &, int64_t now);
	void move_legs(const settings &, int64_t now);
	std::string ask_driver(const std::string & request);
	void tell_driver(int64_t now, bool paused, const std::string & error = {});
	bool asks(const combination &, bool & blocked) const;
	bool wants_to_drag(const settings &, int64_t now);
	void stop_dragging();
	void move_room(const settings &, int64_t now);
	std::optional<glm::vec3> hand();
	void pulse(float duration, int side);

public:
	dragger(vr::IVRSystem &, vr::IVRInput &, vr::IVROverlay &, vr::IVRChaperoneSetup &, vr::IVRApplications &, vr::IVRDebug &, messenger &, const std::filesystem::path & actions);

	bool update(const settings &, int64_t now);
};
}
