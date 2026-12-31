#pragma once

#include "shauna/fbt/simulation/core/vrchat_log.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
std::string osc_message(std::string_view address, int32_t value);

class vrchat_triggers
{
	using clock = std::chrono::steady_clock;
	struct connection;

	std::unique_ptr<connection> out;
	automatic_triggers triggers;
	std::atomic<bool> waiting = false;
	bool pulled = false;
	bool holding = false;

	void send(bool pull);

public:
	vrchat_triggers();
	~vrchat_triggers();

	void begin(clock::time_point now)
	{
		triggers.begin(now);
		waiting = true;
	}
	void end()
	{
		waiting = false;
		triggers.end();
	}
	bool update(clock::time_point now, bool enabled, uint16_t port);
};
}
