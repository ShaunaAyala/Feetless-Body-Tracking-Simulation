#pragma once

#include "shauna/fbt/simulation/core/body_solver.h"
#include "shauna/fbt/simulation/core/settings.h"

#include <optional>
#include <string_view>

namespace shauna::fbt::simulation
{
std::optional<grip_offset> grip_from_model(std::string_view json, std::string_view component);

std::optional<grip_offset> known_grip(std::string_view controller_type, int side);

grip_offset general_grip();

body_solver::pose to_grip(const body_solver::pose & raw, const grip_offset &);

std::optional<float> height_from_floor(std::string_view json, uint64_t universe);
}
