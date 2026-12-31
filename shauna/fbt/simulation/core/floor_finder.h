#pragma once

#include "shauna/fbt/simulation/core/body_solver.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace shauna::fbt::simulation
{
class floor_finder
{
	static constexpr int64_t second = 1'000'000'000;

	float current = 0;
	bool known = false;
	bool by_hand = false;
	int64_t kept = 0;
	int64_t impossible_since = 0;
	float impossible_height = 0;

public:
	enum class outcome
	{
		unknown_height,
		moved,
		kept,
	};

	float floor() const
	{
		return current;
	}

	void set(float floor)
	{
		current = floor;
	}

	void set_by_hand()
	{
		known = false;
		by_hand = true;
	}

	void forget()
	{
		known = false;
		by_hand = false;
	}

	outcome calibrate(float head, float user_height, int64_t now)
	{
		const auto found = user_height > 0 ? body_solver::find_floor(head, user_height) : std::nullopt;
		if (not found)
			return outcome::unknown_height;

		const float relative = (head - current) / body_solver::standing_eyes(user_height);
		const bool insists = kept != 0 and now - kept < 20 * second;
		if (known and not insists and relative > 0.3 and relative < 0.86)
		{
			kept = now;
			return outcome::kept;
		}
		kept = 0;
		by_hand = false;
		known = *found > current - 0.2 or std::abs(*found) < 0.2;
		current = *found;
		return outcome::moved;
	}

	std::optional<float> watch(float head, float forward, float right, float user_height, int64_t now)
	{
		if (user_height <= 0)
			return std::nullopt;

		const float eyes = head - current;
		const float excess = eyes - body_solver::standing_eyes(user_height);
		const bool upright = std::abs(forward) < 0.6 and std::abs(right) < 0.5;

		const bool too_high = excess > (by_hand ? 1.1 : (known ? 0.6 : 0.25));
		const bool too_low = eyes < 0.05 and not by_hand;
		if (not upright or not(too_high or too_low))
		{
			impossible_since = 0;
			return std::nullopt;
		}
		if (impossible_since == 0 or std::abs(head - impossible_height) > 0.12)
		{
			impossible_since = now;
			impossible_height = head;
			return std::nullopt;
		}
		if (now - impossible_since < 2 * second)
			return std::nullopt;

		impossible_since = 0;
		const auto found = body_solver::find_floor(head, user_height);
		if (found)
		{
			current = *found;
			by_hand = false;
		}
		return found;
	}
};
}
