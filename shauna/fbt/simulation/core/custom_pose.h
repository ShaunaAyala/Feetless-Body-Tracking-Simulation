#pragma once

#include "shauna/fbt/simulation/core/body_poses.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace shauna::fbt::simulation
{
struct custom_pose
{
	static constexpr size_t max_frames = 24;

	struct frame
	{
		float duration = 0;
		body_pose pose;
	};

	std::string title;
	std::string author;
	body_posture posture = body_posture::chair;
	std::vector<frame> frames;

	bool animated() const
	{
		return frames.size() > 1;
	}
	float duration() const;
	body_pose at(float seconds) const;

	static custom_pose from_json(std::string_view);
	static custom_pose from_code(std::string_view);
	static std::vector<custom_pose> read(std::string_view);
	std::string code() const;
	static std::vector<custom_pose> save(std::string_view content, const std::filesystem::path & directory);

	static constexpr std::string_view prefix = "FBT1-";
	static bool has_code(std::string_view text)
	{
		return text.find(prefix) != std::string_view::npos;
	}
};
}
