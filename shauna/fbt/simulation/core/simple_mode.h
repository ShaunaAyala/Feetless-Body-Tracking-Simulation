#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
enum class simple_games
{
	roblox,
	minecraft,
	both,
};

inline bool simple_mode_applies(simple_games games, std::string_view application)
{
	std::string name(application);
	std::ranges::transform(name, name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	if (name.ends_with(".exe"))
		name.resize(name.size() - 4);

	if (games != simple_games::minecraft and name.contains("roblox"))
		return true;
	return games != simple_games::roblox and
	       (name.contains("minecraft") or name.contains("vivecraft") or name == "java" or name == "javaw" or name.ends_with("_java"));
}
}
