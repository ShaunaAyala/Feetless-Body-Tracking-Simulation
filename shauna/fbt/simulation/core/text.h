#pragma once

#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace shauna::fbt::simulation
{
void set_language(std::string_view code);
std::string_view language();
std::vector<std::string_view> languages();

const std::string & text(std::string_view key);
const std::string & text(std::string_view key, std::string_view language);

template <typename... Args>
std::string format_text(std::string_view key, const Args &... args)
{
	try
	{
		return std::vformat(text(key), std::make_format_args(args...));
	}
	catch (const std::format_error &)
	{
		return std::vformat(text(key, "en"), std::make_format_args(args...));
	}
}
}
