#pragma once

#include "shauna/fbt/simulation/driver/devices.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <openvr_driver.h>
#include <optional>
#include <string>
#include <vector>

namespace shauna::fbt::simulation
{
struct controller
{
	uint32_t index;
	std::string type;
	std::string model;
	std::optional<grip_offset> grip;
	const char * grip_source = "driver.grip_unknown";

	bool operator==(const controller &) const = default;
};

struct devices
{
	bool headset = false;
	std::string headset_model;
	std::string headset_system;
	std::optional<float> height_from_floor;
	std::array<std::vector<controller>, 2> hands;

	bool operator==(const devices &) const = default;
};

class device_finder
{
	std::map<std::string, std::pair<std::optional<grip_offset>, const char *>> grips;
	std::map<uint32_t, int> guessed_sides;
	int crossed = 0;

	std::filesystem::file_time_type rooms_time{};
	uint64_t rooms_universe = 0;
	std::optional<float> rooms_height;

	std::pair<std::optional<grip_offset>, const char *> find_grip(const std::string & type, const std::string & render_model, int side);
	std::optional<float> find_floor(vr::PropertyContainerHandle_t headset);
	void guess_sides(const std::vector<uint32_t> & unknown);

public:
	devices find();
};

std::optional<body_solver::pose> read_pose(const vr::TrackedDevicePose_t &);
}
