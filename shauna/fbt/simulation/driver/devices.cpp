#include "shauna/fbt/simulation/driver/devices.h"

#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>
#include <string>

namespace
{
nlohmann::json parse(std::string_view json)
{
	return nlohmann::json::parse(json, nullptr, false, true);
}

std::optional<std::array<float, 3>> read_vector(const nlohmann::json & object, const char * key)
{
	const auto it = object.find(key);
	if (it == object.end() or not it->is_array() or it->size() != 3)
		return std::nullopt;
	std::array<float, 3> res;
	for (int i = 0; i < 3; ++i)
	{
		if (not(*it)[i].is_number())
			return std::nullopt;
		res[i] = (*it)[i].get<float>();
		if (not std::isfinite(res[i]))
			return std::nullopt;
	}
	return res;
}
}

namespace shauna::fbt::simulation
{
std::optional<grip_offset> grip_from_model(std::string_view text, std::string_view component)
{
	const auto json = parse(text);
	if (not json.is_object() or not json.contains("components"))
		return std::nullopt;
	const auto & components = json["components"];
	const auto it = components.find(std::string(component));
	if (not components.is_object() or it == components.end() or not it->is_object())
		return std::nullopt;
	const auto local = it->find("component_local");
	if (local == it->end() or not local->is_object())
		return std::nullopt;

	const auto origin = read_vector(*local, "origin");
	if (not origin)
		return std::nullopt;
	for (float v: *origin)
	{
		if (std::abs(v) > 0.5f)
			return std::nullopt;
	}
	return grip_offset{.position = *origin, .rotation = read_vector(*local, "rotate_xyz").value_or(std::array{0.f, 0.f, 0.f})};
}

std::optional<grip_offset> known_grip(std::string_view type, int side)
{
	const float outside = side == 0 ? 1 : -1;
	if (type == "oculus_touch")
		return grip_offset{{outside * 0.007f, -0.00182941f, 0.1019482f}, {20.6f, 0, 0}};
	if (type == "knuckles")
		return grip_offset{{0, -0.015f, 0.13f}, {15.392f, outside * -2.071f, outside * 0.303f}};
	if (type == "vive_controller")
		return grip_offset{{0, -0.015f, 0.097f}, {5.037f, 0, 0}};
	if (type == "holographic_controller" or type == "hpmotioncontroller")
		return grip_offset{{0, -0.00553f, 0.09689f}, {-5.037f, 0, 0}};
	return std::nullopt;
}

grip_offset general_grip()
{
	return {{0, -0.0093f, 0.1065f}, {9, 0, 0}};
}

body_solver::pose to_grip(const body_solver::pose & raw, const grip_offset & offset)
{
	constexpr float degree = std::numbers::pi_v<float> / 180;
	const auto & [x, y, z] = offset.rotation;
	const Eigen::Quaternionf rotation = Eigen::AngleAxisf(x * degree, Eigen::Vector3f::UnitX()) *
	                                    Eigen::AngleAxisf(y * degree, Eigen::Vector3f::UnitY()) *
	                                    Eigen::AngleAxisf(z * degree, Eigen::Vector3f::UnitZ());
	const Eigen::Vector3f position(offset.position[0], offset.position[1], offset.position[2]);
	return {
	        .position = raw.position + raw.orientation * position,
	        .orientation = (raw.orientation * rotation).normalized(),
	};
}

std::optional<float> height_from_floor(std::string_view text, uint64_t universe)
{
	const auto json = parse(text);
	if (not json.is_object() or not json.contains("universes") or not json["universes"].is_array())
		return std::nullopt;
	for (const auto & candidate: json["universes"])
	{
		if (not candidate.is_object())
			continue;
		const auto id = candidate.find("universeID");
		if (id == candidate.end())
			continue;
		const bool same = id->is_string() ? id->get<std::string>() == std::to_string(universe) : (id->is_number_unsigned() and id->get<uint64_t>() == universe);
		const auto standing = candidate.find("standing");
		if (not same or standing == candidate.end() or not standing->is_object())
			continue;
		if (const auto translation = read_vector(*standing, "translation"))
			return (*translation)[1];
	}
	return std::nullopt;
}
}
