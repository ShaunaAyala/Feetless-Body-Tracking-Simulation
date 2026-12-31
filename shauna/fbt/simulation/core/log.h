#pragma once

#include "shauna/fbt/simulation/core/text.h"

#include <functional>
#include <string_view>

namespace shauna::fbt::simulation
{
enum class log_level
{
	info,
	warning,
};

void set_log(std::function<void(log_level, std::string_view)>);
void write_log(log_level, std::string_view);

template <typename... Args>
void log(log_level level, std::string_view key, const Args &... args)
{
	write_log(level, format_text(key, args...));
}

template <typename... Args>
void log_info(std::string_view key, const Args &... args)
{
	log(log_level::info, key, args...);
}

template <typename... Args>
void log_warning(std::string_view key, const Args &... args)
{
	log(log_level::warning, key, args...);
}
}
