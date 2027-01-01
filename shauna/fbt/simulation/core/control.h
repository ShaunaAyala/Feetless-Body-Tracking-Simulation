#pragma once

#include "shauna/fbt/simulation/core/body_posture.h"
#include "shauna/fbt/simulation/core/buttons.h"
#include "shauna/fbt/simulation/core/local_server.h"
#include "shauna/fbt/simulation/core/settings.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace shauna::fbt::simulation
{
class control
{
public:
	struct status
	{
		bool tracked = false;
		body_posture posture = body_posture::automatic;
		float height = 0;
		std::optional<float> floor;
		bool calibrating = false;
		int calibrations = 0;
		std::string headset;
		bool headset_unsure = false;
		std::array<std::string, 2> controllers;
		uint8_t legs = 0;
		bool simple = false;
		buttons_status buttons;
	};
	struct pose_list
	{
		std::vector<std::string> titles;
		std::string chosen;
	};

	control(std::filesystem::path settings, std::filesystem::path poses, std::filesystem::path data);
	~control();

	void set_status(const status &);
	void set_poses(std::map<body_posture, pose_list>);
	bool take_changed()
	{
		return changed.exchange(false);
	}
	bool take_calibration()
	{
		return calibration.exchange(false);
	}
	std::optional<buttons_status> take_buttons()
	{
		std::lock_guard lock(mutex);
		return std::exchange(new_buttons, std::nullopt);
	}

private:
	const std::filesystem::path settings_path, poses_path, connection_path;
	const std::string key;
	std::mutex mutex;
	status now;
	std::map<body_posture, pose_list> poses;
	buttons_status buttons;
	std::chrono::steady_clock::time_point buttons_told{};
	std::optional<buttons_status> new_buttons;
	std::atomic<bool> changed = false;
	std::atomic<bool> calibration = false;
	std::atomic<uint16_t> port = 0;
	std::unique_ptr<local_server> server;

	http_response answer(const http_request &);
	http_response state();
	http_response list_poses();
	http_response change_settings(const std::string & patch);
	http_response add_poses(const std::string & text);
	http_response set_buttons(const std::string & text);
};
}
