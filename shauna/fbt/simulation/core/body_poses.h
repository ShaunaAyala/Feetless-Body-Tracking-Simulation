#pragma once

#include "shauna/fbt/simulation/core/body_posture.h"

#include <Eigen/Core>
#include <Eigen/Geometry>
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace shauna::fbt::simulation
{
struct body_pose
{
	static constexpr float hip_half_width = 0.05;
	static constexpr float thigh_length = 0.245;
	static constexpr float shin_length = 0.24;
	static constexpr float leg_length = 0.51;

	struct foot
	{
		Eigen::Vector3f position;
		Eigen::Quaternionf orientation;
		std::optional<Eigen::Vector3f> knee{};
	};

	enum class motion
	{
		none,
		swing,
		kick,
	};

	std::string title;
	float hip_pitch = 0;
	std::array<foot, 2> feet;
	motion idle = motion::none;
	float hip_height = 0;

	bool has_knees() const
	{
		return feet[0].knee and feet[1].knee;
	}
};

class body_poses
{
	using posture = body_posture;

	std::map<posture, std::vector<body_pose>> poses;
	std::map<posture, size_t> selected;
	std::filesystem::path state_file;

	void add_builtin();
	void save_state() const;

public:
	std::optional<float> user_height;

	void load(const std::filesystem::path & saves, const std::filesystem::path & state_file);

	const body_pose & get(posture) const;
	size_t index(posture) const;
	size_t count(posture) const;
	std::vector<std::string> titles(posture) const;
	void select(posture, size_t index);

	void add(posture, body_pose);
	void replace(posture, size_t index, body_pose);
	void load_state();

	static std::filesystem::path find_standable();
};

}
