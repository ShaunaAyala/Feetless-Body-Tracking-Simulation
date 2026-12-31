#include "shauna/fbt/simulation/core/log.h"

#include <cstdio>
#include <mutex>
#include <utility>

namespace
{
std::mutex mutex;
std::function<void(shauna::fbt::simulation::log_level, std::string_view)> sink;
}

void shauna::fbt::simulation::set_log(std::function<void(log_level, std::string_view)> new_sink)
{
	std::lock_guard lock(mutex);
	sink = std::move(new_sink);
}

void shauna::fbt::simulation::write_log(log_level level, std::string_view text)
{
	std::lock_guard lock(mutex);
	if (sink)
		sink(level, text);
	else
		std::fprintf(stderr, "%.*s\n", int(text.size()), text.data());
}
