#pragma once

#include "shauna/fbt/simulation/core/body_solver.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <openvr_driver.h>
#include <optional>

namespace shauna::fbt::simulation
{
std::optional<body_solver::pose> read_pose(const vr::DriverPose_t &, float seconds);

class still_hands
{
public:
	explicit still_hands(const std::filesystem::path & directory);
	~still_hands();
	still_hands(const still_hands &) = delete;

	void hold(const std::array<uint64_t, 2> & devices, const std::optional<body_solver::pose> & head);
	void correct(uint32_t device, std::optional<body_solver::pose> &, float seconds) const;
	uint8_t still() const;

private:
	void install();

	const std::filesystem::path mark;
	enum
	{
		waiting,
		trying,
		installed,
		failed,
	} state = waiting;
	int64_t since = 0;
	std::array<uint64_t, 2> wanted{};
	std::array<int64_t, 2> wanted_since{};
	std::array<bool, 2> told{};
};
}
