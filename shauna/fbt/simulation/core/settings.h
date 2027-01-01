#pragma once

#include "shauna/fbt/simulation/core/body_posture.h"
#include "shauna/fbt/simulation/core/buttons.h"
#include "shauna/fbt/simulation/core/device_names.h"
#include "shauna/fbt/simulation/core/simple_mode.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
struct grip_offset
{
	std::array<float, 3> position{};
	std::array<float, 3> rotation{};
	bool operator==(const grip_offset &) const = default;
};

struct settings
{
	enum tracker : uint8_t
	{
		hip = 1 << 0,
		chest = 1 << 1,
		knees = 1 << 2,
		feet = 1 << 3,
		elbows = 1 << 4,
	};

	bool enabled = true;
	std::string language = "auto";
	float user_height = 0;
	body_posture posture = body_posture::automatic;
	std::map<body_posture, std::string> poses;
	float hip_motion = 1.5;
	float body_smoothing = 0;
	float leg_smoothing = 0.5;
	float leg_stretch = 0.5;
	float feet_reach = 1.5;
	bool legs_by_hand = true;
	bool hands_with_legs = false;
	leg_control legs = leg_control::mixed;
	bool push_body = true;
	bool twerk = false;
	bool detect_all_fours = true;
	bool detect_lying_front = true;
	bool tpose_calibration = true;
	bool calibration_sound = true;
	bool vrchat_calibration = true;
	std::optional<float> floor;
	uint8_t trackers = hip | chest | knees | feet | elbows;
	bool record = false;

	struct drag
	{
		bool enabled = false;
		float speed = 1;
		bool invert = false;
		bool vertical = true;
		bool operator==(const drag &) const = default;
	} space_drag;
	struct button_choices
	{
		combination legs{.held = trigger | stick, .hand = {}};
		press_mode legs_mode = press_mode::toggle;
		combination drag{.held = stick, .hand = 1};
		press_mode drag_mode = press_mode::hold;
		combination drag_back{.held = stick, .hand = 0};
		bool operator==(const button_choices &) const = default;
	} buttons;
	struct in_bed
	{
		bool enabled = false;
		float height = 0.5;
		bool operator==(const in_bed &) const = default;
	} bed;
	float bed_raise() const
	{
		return enabled and bed.enabled ? bed.height : 0;
	}
	struct simple
	{
		bool enabled = false;
		simple_games games = simple_games::both;
		bool operator==(const simple &) const = default;
	} simple_mode;
	bool wants_simple_mode() const
	{
		return enabled and simple_mode.enabled;
	}
	bool simple_in(std::string_view application) const
	{
		return wants_simple_mode() and simple_mode_applies(simple_mode.games, application);
	}
	bool wants_space_drag() const
	{
		return enabled and space_drag.enabled;
	}
	bool wants_legs_by_hand() const
	{
		return enabled and legs_by_hand;
	}
	bool wants_buttons() const
	{
		return wants_space_drag() or wants_legs_by_hand() or wants_simple_mode() or bed_raise() > 0;
	}

	headset_choice headset = headset_choice::automatic;

	bool local_connection = true;
	bool steamvr_menu = true;
	bool check_updates = true;
	bool show_in_discord = true;

	uint16_t vrchat_port = 9000;

	float rate = 90;
	float prediction = 20;
	std::array<std::optional<grip_offset>, 2> grip;

	bool operator==(const settings &) const = default;

	static settings parse(std::string_view json);
	static std::string example();
	std::string to_text() const;
	std::string to_json() const;
};

settings change_settings(const std::filesystem::path &, std::string_view patch);
struct settings_unfinished : std::runtime_error
{
	using std::runtime_error::runtime_error;
};
struct settings_unwritable : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

const std::string & posture_name(body_posture);

class settings_file
{
	std::filesystem::path path_;
	std::filesystem::file_time_type read_time{};
	bool missing = false;

public:
	explicit settings_file(std::filesystem::path path) :
	        path_(std::move(path)) {}

	const std::filesystem::path & path() const
	{
		return path_;
	}
	void create();
	void forget()
	{
		read_time = {};
	}
	std::optional<settings> poll();
};
}
