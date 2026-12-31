#pragma once

#include "shauna/fbt/simulation/core/buttons.h"

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>

namespace shauna::fbt::simulation
{
class messenger
{
	const std::filesystem::path connection;
	std::mutex mutex;
	std::condition_variable_any wake;
	buttons_status next;
	bool fresh = false;
	std::atomic<bool> heard_ = false;
	std::jthread thread;

	void run(std::stop_token);

public:
	explicit messenger(std::filesystem::path connection);

	void tell(const buttons_status &);
	bool heard() const
	{
		return heard_;
	}
};
}
