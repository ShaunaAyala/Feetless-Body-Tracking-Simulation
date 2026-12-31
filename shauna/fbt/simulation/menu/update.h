#pragma once

#include "shauna/fbt/simulation/menu/panel.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace shauna::fbt::simulation::menu
{
inline constexpr std::string_view releases_page = "https://github.com/ShaunaAyala/Feetless-Body-Tracking-Simulation/releases";
inline constexpr std::string_view releases_list = "https://api.github.com/repos/ShaunaAyala/Feetless-Body-Tracking-Simulation/releases?per_page=10";
inline constexpr std::string_view setup_name = "FBT-Simulation-Setup.exe";

struct release
{
	std::string version;
	std::string url;
	std::string digest;
	uint64_t size = 0;
};

bool is_newer(std::string_view version, std::string_view than);
std::optional<release> newest_release(const std::string & json, std::string_view own_version);
std::string sha256(std::string_view content);
std::string download(std::string_view url, uint64_t limit, const std::function<bool(float)> & progress);

class updater
{
	mutable std::mutex mutex;
	update_state now;
	std::optional<release> found;
	std::atomic<bool> finished = false;
	std::jthread thread;

public:
	update_state get() const
	{
		std::lock_guard lock(mutex);
		return now;
	}
	void look();
	void start();
	bool must_close() const
	{
		return finished;
	}
};
}
