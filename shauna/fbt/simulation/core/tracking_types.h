#pragma once

#include <cstdint>

namespace shauna::fbt::simulation
{
struct vector3f
{
	float x, y, z;
};

struct quaternionf
{
	float x, y, z, w;
};

enum class device_id : uint8_t
{
	HEAD,
	LEFT_GRIP,
	LEFT_AIM,
	LEFT_PALM,
	LEFT_PINCH_POSE,
	LEFT_POKE,
	RIGHT_GRIP,
	RIGHT_AIM,
	RIGHT_PALM,
	RIGHT_PINCH_POSE,
	RIGHT_POKE,
};

enum pose_flags : uint8_t
{
	orientation_valid = 1 << 0,
	position_valid = 1 << 1,
};

struct tracking_pose
{
	struct
	{
		quaternionf orientation;
		vector3f position;
	} pose;
	vector3f linear_velocity;
	vector3f angular_velocity;
	device_id device;
	uint8_t flags;
};
}
