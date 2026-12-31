#pragma once

#include "shauna/fbt/simulation/core/tracking_types.h"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <optional>
#include <vector>

namespace shauna::fbt::simulation
{
class hand_to_foot
{
public:
	using device_id = shauna::fbt::simulation::device_id;
	using pose = tracking_pose;
	using flags = pose_flags;

	struct transform
	{
		glm::vec3 position{};
		glm::quat orientation{1, 0, 0, 0};
	};

	void set_active(uint8_t active)
	{
		for (int i = 0; i < 2; ++i)
		{
			const bool state = active & (1 << i);
			if (state != hands[i].active)
				hands[i] = {.active = state};
		}
	}

	bool active() const
	{
		return hands[0].active or hands[1].active;
	}

	bool process(std::vector<pose> & poses, bool freeze)
	{
		for (const auto & i: poses)
		{
			if (i.device == device_id::HEAD and i.flags & flags::position_valid)
				head = to_vec(i.pose.position);
		}

		if (not active() or not head)
			return false;

		bool updated = false;
		for (auto & i: poses)
		{
			const int side = hand_of(i.device);
			if (side < 0 or not hands[side].active)
				continue;
			if (not(i.flags & flags::position_valid) or not(i.flags & flags::orientation_valid))
				continue;

			auto & hand = hands[side];
			if (not hand.start_head)
				hand.start_head = *head;

			const glm::vec3 body = *head - *hand.start_head;
			const transform current{to_vec(i.pose.position), to_quat(i.pose.orientation)};
			const transform & start = hand.start.try_emplace(i.device, transform{current.position - body, current.orientation}).first->second;

			if (is_grip(i.device))
			{
				hand.known = true;
				hand.from_head = {
				        transform{start.position - *hand.start_head, start.orientation},
				        transform{current.position - *head, current.orientation},
				};
				hand.freeze.orientation = glm::normalize(start.orientation * glm::conjugate(current.orientation));
				hand.freeze.position = start.position + body - hand.freeze.orientation * current.position;
				updated = true;
			}

			if (freeze)
			{
				const glm::vec3 p = start.position + body;
				i.pose = {
				        .orientation = {start.orientation.x, start.orientation.y, start.orientation.z, start.orientation.w},
				        .position = {p.x, p.y, p.z},
				};
				i.linear_velocity = {};
				i.angular_velocity = {};
			}
		}
		return updated;
	}

	const transform & start(int side) const
	{
		return hands[side].from_head[0];
	}

	const transform & current(int side) const
	{
		return hands[side].from_head[1];
	}

	bool is_active(int side) const
	{
		return hands[side].active and hands[side].known;
	}

	std::optional<transform> freeze_transform(int side) const
	{
		if (hands[side].active and not hands[side].start.empty())
			return hands[side].freeze;
		return std::nullopt;
	}

	static glm::vec3 to_vec(const vector3f & v)
	{
		return {v.x, v.y, v.z};
	}

	static glm::quat to_quat(const quaternionf & q)
	{
		return {q.w, q.x, q.y, q.z};
	}

private:
	struct hand
	{
		bool active = false;
		bool known = false;
		std::optional<glm::vec3> start_head;
		std::map<device_id, transform> start;
		std::array<transform, 2> from_head;
		transform freeze;
	};
	std::array<hand, 2> hands;
	std::optional<glm::vec3> head;

	static bool is_grip(device_id id)
	{
		return id == device_id::LEFT_GRIP or id == device_id::RIGHT_GRIP;
	}

	static int hand_of(device_id id)
	{
		switch (id)
		{
			case device_id::LEFT_GRIP:
			case device_id::LEFT_AIM:
			case device_id::LEFT_PALM:
			case device_id::LEFT_PINCH_POSE:
			case device_id::LEFT_POKE:
				return 0;
			case device_id::RIGHT_GRIP:
			case device_id::RIGHT_AIM:
			case device_id::RIGHT_PALM:
			case device_id::RIGHT_PINCH_POSE:
			case device_id::RIGHT_POKE:
				return 1;
			default:
				return -1;
		}
	}
};
}
