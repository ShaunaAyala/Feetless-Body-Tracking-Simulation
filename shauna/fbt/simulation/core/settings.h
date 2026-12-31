#pragma once

#include "shauna/fbt/simulation/core/body_posture.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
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
	float leg_stretch = 0.5;
	float feet_reach = 1.5;
	leg_control legs = leg_control::mixed;
	bool push_body = true;
	bool twerk = false;
	bool detect_all_fours = true;
	bool detect_lying_front = true;
	bool tpose_calibration = true;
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
	bool wants_space_drag() const
	{
		return enabled and space_drag.enabled;
	}

	bool local_connection = true;

	float rate = 90;
	float prediction = 20;
	std::array<std::optional<grip_offset>, 2> grip;

	bool operator==(const settings &) const = default;

	static settings parse(std::string_view json);
	static std::string example();
	std::string to_text() const;
	std::string to_json() const;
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
