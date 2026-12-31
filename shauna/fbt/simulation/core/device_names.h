#pragma once

#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
enum class headset_choice
{
	automatic,
	quest_3,
	quest_3s,
};

struct device_info
{
	std::string model;
	std::string manufacturer;
	std::string system;
	std::string type;
	std::string render_model;

	bool operator==(const device_info &) const = default;
};

std::string headset_name(const device_info &, headset_choice = headset_choice::automatic);
std::string controller_name(const device_info &);

bool is_known_headset(const device_info &);

bool is_unsure_headset(const device_info &);

std::string headset_picture(std::string_view name);
}
