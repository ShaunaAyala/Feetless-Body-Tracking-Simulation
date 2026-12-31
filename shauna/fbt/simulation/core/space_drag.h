#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <optional>

namespace shauna::fbt::simulation
{
class space_drag
{
public:
	struct settings
	{
		float speed = 1;
		bool invert = false;
		bool vertical = true;
	};

	struct input
	{
		bool drag;
		bool reset;
		std::optional<glm::vec3> hand;
	};

	static constexpr int64_t reset_delay = 150'000'000;

	static constexpr float max_step = 0.4;

	std::optional<glm::vec3> update(const input & in, const settings & cfg, int64_t now)
	{
		const glm::vec3 previous = offset_;

		if (in.drag and not drag_down)
			dragging_ = true;
		else if (not in.drag)
			dragging_ = false;
		drag_down = in.drag;

		if (in.reset and not reset_down)
			reset_time = now + reset_delay;
		reset_down = in.reset;

		if (dragging_)
		{
			reset_time.reset();

			if (in.hand and last_hand)
			{
				glm::vec3 step = *in.hand - *last_hand;
				if (glm::length(step) < max_step)
				{
					if (not cfg.vertical)
						step.y = 0;
					offset_ += step * (cfg.invert ? -cfg.speed : cfg.speed);
				}
			}
			last_hand = in.hand;
		}
		else
			last_hand.reset();

		if (reset_time and now >= *reset_time)
		{
			reset_time.reset();
			offset_ = {};
		}

		if (offset_ == previous)
			return std::nullopt;
		return offset_;
	}

	void stop()
	{
		dragging_ = false;
		drag_down = true;
		reset_down = true;
		last_hand.reset();
		reset_time.reset();
	}

	void clear()
	{
		stop();
		offset_ = {};
	}

	bool dragging() const
	{
		return dragging_;
	}

	const glm::vec3 & offset() const
	{
		return offset_;
	}

private:
	glm::vec3 offset_{};
	bool dragging_ = false;
	bool drag_down = true;
	bool reset_down = true;
	std::optional<glm::vec3> last_hand;
	std::optional<int64_t> reset_time;
};
}
