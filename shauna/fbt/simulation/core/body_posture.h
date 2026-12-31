#pragma once

#include <cstdint>

namespace shauna::fbt::simulation
{
enum class body_posture : uint8_t
{
	automatic,
	standing,
	chair,
	floor,
	lying_back,
	lying_front,
	lying_side,
	all_fours,
	lying_any,
};

enum class leg_control : uint8_t
{
	knee,
	foot,
	mixed,
};
}
