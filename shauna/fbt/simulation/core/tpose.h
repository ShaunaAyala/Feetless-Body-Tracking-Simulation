#pragma once

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <utility>

namespace shauna::fbt::simulation
{
class tpose_detector
{
public:
	using pose = std::pair<glm::vec3, glm::quat>;

	enum class phase
	{
		none,
		started,
		held,
	};

	struct input
	{
		std::optional<pose> head;
		std::optional<glm::vec3> left;
		std::optional<glm::vec3> right;
	};

	static constexpr int64_t recognition_time = 250'000'000;
	static constexpr int64_t hold_time = 2'500'000'000;
	static constexpr int64_t grace_time = 250'000'000;

	std::optional<phase> update(const input & in, int64_t now)
	{
		if (is_tpose(in))
		{
			last_seen = now;
			if (not start)
			{
				start = now;
				reference = in;
			}
			else if (moved(in))
			{
				if (current != phase::held)
				{
					hold_start = now;
					reference = in;
				}
			}
			if (not hold_start)
				hold_start = now;

			if (current == phase::none and now - *start >= recognition_time)
				return current = phase::started;
			if (current == phase::started and now - *hold_start >= hold_time)
				return current = phase::held;
			return std::nullopt;
		}

		if (start and now - last_seen > grace_time)
			return reset();
		return std::nullopt;
	}

	std::optional<phase> reset()
	{
		start.reset();
		hold_start.reset();
		if (current == phase::none)
			return std::nullopt;
		return current = phase::none;
	}

	static bool is_tpose(const input & in)
	{
		if (not in.head or not in.left or not in.right)
			return false;

		const glm::vec3 up{0, 1, 0};
		const auto & [head, orientation] = *in.head;
		const glm::vec3 look = orientation * glm::vec3{0, 0, -1};
		const glm::vec3 side = orientation * glm::vec3{1, 0, 0};
		if (std::abs(look.y) > 0.4 or std::abs(side.y) > 0.3)
			return false;

		const glm::vec3 forward = glm::normalize(glm::vec3{look.x, 0, look.z});
		const glm::vec3 right = glm::cross(forward, up);

		auto is_open = [&](const glm::vec3 & hand, float sign) {
			const glm::vec3 d = hand - head;
			return sign * glm::dot(d, right) > 0.45 and std::abs(glm::dot(d, forward)) < 0.35 and d.y > -0.5 and d.y < 0.12;
		};

		return is_open(*in.left, -1) and is_open(*in.right, 1) and
		       std::abs(in.left->y - in.right->y) < 0.25 and
		       glm::distance(*in.left, *in.right) > 1.1;
	}

private:
	phase current = phase::none;
	std::optional<int64_t> start;
	std::optional<int64_t> hold_start;
	int64_t last_seen = 0;
	input reference;

	bool moved(const input & in) const
	{
		return glm::distance(in.head->first, reference.head->first) > 0.08 or
		       glm::distance(*in.left, *reference.left) > 0.15 or
		       glm::distance(*in.right, *reference.right) > 0.15;
	}
};
}
