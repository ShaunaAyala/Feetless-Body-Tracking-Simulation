#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace shauna::fbt::simulation::vrchat_options
{
enum class state
{
	unsupported,
	not_installed,
	missing,
	ready,
};

struct option
{
	const char * name;
	const char * title;
};
const std::vector<option> & needed();

std::string registry_name(std::string_view name);

inline constexpr const char * default_key = "Software\\VRChat\\VRChat";

struct result
{
	state now = state::unsupported;
	std::vector<std::string> off;
};
result read(const char * key = default_key);
void prepare(const char * key = default_key);
bool vrchat_is_open();
}
