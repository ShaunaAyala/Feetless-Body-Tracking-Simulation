#pragma once

#include "shauna/fbt/simulation/core/body_posture.h"
#include "shauna/fbt/simulation/core/control.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/vrchat_options.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace shauna::fbt::simulation::menu
{
struct snapshot
{
	bool connected = false;
	control::status status;
	settings current;
	std::map<body_posture, control::pose_list> poses;
	vrchat_options::state vrchat = vrchat_options::state::unsupported;
	bool vrchat_waiting = false;
	std::string message;
	bool failed = false;
	int messages = 0;
};

class link
{
	const std::filesystem::path config, data;
	const std::filesystem::path settings_path, poses_path, connection_path;

	mutable std::mutex mutex;
	std::condition_variable_any wake;
	snapshot now;
	std::string patch;
	std::string new_poses;
	bool calibration = false;
	bool vrchat_wanted = false;
	std::chrono::steady_clock::time_point last_change{};

	std::jthread thread;

	void run(std::stop_token);
	void tell(std::string message, bool failed);
	void look_at_vrchat();

public:
	link(const std::filesystem::path & config, const std::filesystem::path & data);

	snapshot get() const;
	void change(const std::string & json);
	void add_poses(std::string content);
	void calibrate();
	void prepare_vrchat(bool wanted = true);
	std::filesystem::path save_report();
};
}
