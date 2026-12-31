#include "shauna/fbt/simulation/driver/device_finder.h"
#include "shauna/fbt/simulation/driver/helper.h"
#include "shauna/fbt/simulation/core/control.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/body_simulation.h"
#include "shauna/fbt/simulation/driver/tracker.h"
#include "shauna/fbt/simulation/core/vrchat_log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <openvr_driver.h>
#include <thread>

#ifdef _WIN32
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __declspec(dllexport)
#else
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace shauna::fbt::simulation
{
namespace
{
using clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

struct tracker_info
{
	tracker::description description;
	settings::tracker group;
};

constexpr tracker_info tracker_infos[]{
        {{body_solver::hip, "shauna_fbt_simulation_waist", "FBT Hip", "TrackerRole_Waist", "vive_tracker_waist"}, settings::hip},
        {{body_solver::chest, "shauna_fbt_simulation_chest", "FBT Chest", "TrackerRole_Chest", "vive_tracker_chest"}, settings::chest},
        {{body_solver::left_foot, "shauna_fbt_simulation_left_foot", "FBT Left Foot", "TrackerRole_LeftFoot", "vive_tracker_left_foot"}, settings::feet},
        {{body_solver::right_foot, "shauna_fbt_simulation_right_foot", "FBT Right Foot", "TrackerRole_RightFoot", "vive_tracker_right_foot"}, settings::feet},
        {{body_solver::left_knee, "shauna_fbt_simulation_left_knee", "FBT Left Knee", "TrackerRole_LeftKnee", "vive_tracker_left_knee"}, settings::knees},
        {{body_solver::right_knee, "shauna_fbt_simulation_right_knee", "FBT Right Knee", "TrackerRole_RightKnee", "vive_tracker_right_knee"}, settings::knees},
        {{body_solver::left_elbow, "shauna_fbt_simulation_left_elbow", "FBT Left Elbow", "TrackerRole_LeftElbow", "vive_tracker_left_elbow"}, settings::elbows},
        {{body_solver::right_elbow, "shauna_fbt_simulation_right_elbow", "FBT Right Elbow", "TrackerRole_RightElbow", "vive_tracker_right_elbow"}, settings::elbows},
};

class log_file
{
	std::FILE * file = nullptr;

public:
	explicit log_file(const std::filesystem::path & directory)
	{
		std::error_code ec;
		std::filesystem::create_directories(directory, ec);
		std::filesystem::rename(directory / "log.txt", directory / "log-previous.txt", ec);
		file = platform::open_to_write(directory / "log.txt");
	}
	log_file(const log_file &) = delete;
	~log_file()
	{
		if (file)
			std::fclose(file);
	}

	void write(log_level level, std::string_view text)
	{
		const char * mark = level == log_level::warning ? "! " : "  ";
		vr::VRDriverLog()->Log((std::string(level == log_level::warning ? "[!] " : "") + std::string(text) + "\n").c_str());
		if (not file)
			return;
		const auto now = platform::local_time(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
		std::fprintf(file, "%02d:%02d:%02d %s%.*s\n", now.tm_hour, now.tm_min, now.tm_sec, mark, int(text.size()), text.data());
		std::fflush(file);
	}
};

class provider : public vr::IServerTrackedDeviceProvider
{
	std::unique_ptr<log_file> file;
	std::vector<std::unique_ptr<tracker>> trackers;
	std::vector<bool> added;
	std::unique_ptr<device_finder> finder;
	clock::time_point next_search{};

	std::mutex mutex;
	devices found;

	std::atomic<uint8_t> wanted = 0;
	std::atomic<uint8_t> feet = 0;
	std::atomic<bool> dragging = false;
	std::optional<helper> drag_program;
	std::atomic<int> posture = 0;
	std::atomic<float> height = 0;
	std::atomic<bool> tracked = false;

	std::jthread thread;

	void run(std::stop_token);
	std::string debug(std::string_view request);

public:
	vr::EVRInitError Init(vr::IVRDriverContext *) override;
	void Cleanup() override;
	const char * const * GetInterfaceVersions() override
	{
		return vr::k_InterfaceVersions;
	}
	void RunFrame() override;
	bool ShouldBlockStandbyMode() override
	{
		return false;
	}
	void EnterStandby() override {}
	void LeaveStandby() override {}
};

vr::EVRInitError provider::Init(vr::IVRDriverContext * context)
{
	VR_INIT_SERVER_DRIVER_CONTEXT(context);
	try
	{
		file = std::make_unique<log_file>(platform::data_directory());
		set_log([this](log_level level, std::string_view text) { file->write(level, text); });

		for (const auto & info: tracker_infos)
			trackers.push_back(std::make_unique<tracker>(info.description, [this](std::string_view request) { return debug(request); }));
		added.assign(trackers.size(), false);
		finder = std::make_unique<device_finder>();
#ifdef _WIN32
		drag_program.emplace(platform::own_directory() / "shauna_fbt_simulation_space_drag.exe");
#else
		drag_program.emplace(platform::own_directory() / "shauna_fbt_simulation_space_drag");
#endif
		next_search = {};
		thread = std::jthread([this](std::stop_token stop) { run(stop); });
	}
	catch (const std::exception & e)
	{
		vr::VRDriverLog()->Log(e.what());
		return vr::VRInitError_Driver_Failed;
	}
	return vr::VRInitError_None;
}

void provider::Cleanup()
{
	if (thread.joinable())
	{
		thread.request_stop();
		thread.join();
	}
	log_info("driver.stop");
	set_log({});
	trackers.clear();
	added.clear();
	finder.reset();
	drag_program.reset();
	dragging = false;
	found = {};
	wanted = 0;
	feet = 0;
	tracked = false;
	file.reset();
	VR_CLEANUP_SERVER_DRIVER_CONTEXT();
}

void provider::RunFrame()
{
	const auto now = clock::now();
	if (now < next_search or not finder)
		return;
	next_search = now + 1s;
	try
	{
		auto current = finder->find();
		const bool ready = current.headset;
		if (drag_program)
			drag_program->keep(dragging and ready and not vr::VRServerDriverHost()->IsExiting());
		{
			std::lock_guard lock(mutex);
			found = std::move(current);
		}
		if (not ready)
			return;
		for (size_t i = 0; i < trackers.size(); ++i)
		{
			if (added[i] or not(wanted & tracker_infos[i].group))
				continue;
			added[i] = true;
			const auto & info = trackers[i]->info();
			if (vr::VRServerDriverHost()->TrackedDeviceAdded(info.serial, vr::TrackedDeviceClass_GenericTracker, trackers[i].get()))
				log_info("driver.added", info.name);
			else
				log_warning("driver.rejected", info.name);
		}
	}
	catch (const std::exception & e)
	{
		log_warning("driver.error", std::string(e.what()));
	}
}

std::string provider::debug(std::string_view request)
{
	if (request.starts_with("feet ") and request.size() == 6 and request[5] >= '0' and request[5] <= '3')
		feet = request[5] - '0';
	return "{\"tracked\": " + std::string(tracked ? "true" : "false") +
	       ", \"posture\": " + std::to_string(posture) +
	       ", \"height\": " + std::to_string(height) +
	       ", \"feet\": " + std::to_string(feet) + "}";
}

void provider::run(std::stop_token stop)
{
	platform::precise_timers timers;
	settings_file user_file(platform::config_directory() / "settings.json");
	user_file.create();
	const auto poses_directory = platform::config_directory() / "poses";
	settings current;
	std::unique_ptr<body_simulation> body;
	std::unique_ptr<control> menu;
	auto connect_menu = [&] {
		if (current.local_connection == bool(menu))
			return;
		menu.reset();
		if (not current.local_connection)
			return;
		try
		{
			menu = std::make_unique<control>(user_file.path(), poses_directory, platform::data_directory());
		}
		catch (const std::exception & e)
		{
			log_warning("connection.failed", std::string(e.what()));
			current.local_connection = false;
		}
	};
	auto tell_poses = [&] {
		if (not menu)
			return;
		std::map<body_posture, control::pose_list> list;
		using enum body_posture;
		for (auto posture: {chair, floor, lying_back, lying_front, lying_side, all_fours})
			list[posture] = {body->pose_titles(posture), body->pose_title(posture)};
		menu->set_poses(std::move(list));
	};
	try
	{
		if (auto next = user_file.poll())
			current = *next;
		set_language(current.language);
		log_info("driver.start", SHAUNA_FBT_SIMULATION_VERSION);
		log_info("driver.folder", platform::to_show(platform::data_directory()));
		body = std::make_unique<body_simulation>(platform::data_directory() / "recordings", body_poses::find_standable());
		std::error_code ec;
		std::filesystem::create_directories(poses_directory, ec);
		body->load_poses(poses_directory);
		body->apply(current);
		wanted = current.enabled ? current.trackers : 0;
		dragging = current.wants_space_drag();
		connect_menu();
		tell_poses();
	}
	catch (const std::exception & e)
	{
		log_warning("driver.error", std::string(e.what()));
		return;
	}
	vrchat_log vrchat([&](vrchat_log::event event) { body->set_application_calibrating(event != vrchat_log::event::finished); });

	devices known;
	std::array<std::optional<controller>, 2> logged_hands;
	std::array<uint32_t, 2> used{vr::k_unTrackedDeviceIndexInvalid, vr::k_unTrackedDeviceIndexInvalid};
	bool logged_head = false;
	bool logged_floor = false;
	bool lost = true;
	int64_t time = 0;
	auto next_frame = clock::now();
	auto next_poll = next_frame + 1s;
	auto last_head = next_frame - 1h;
	auto next_error = next_frame;
	auto next_status = next_frame;
	vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount];

	auto frame = [&](clock::time_point now) {
		const bool asked = menu and menu->take_changed();
		if (asked)
			user_file.forget();
		if (now >= next_poll or asked)
		{
			next_poll = now + 1s;
			body->load_poses(poses_directory);
			if (auto next = user_file.poll())
			{
				current = *next;
				body->apply(current);
				wanted = current.enabled ? current.trackers : 0;
				dragging = current.wants_space_drag();
				logged_hands = {};
				connect_menu();
			}
			tell_poses();
		}
		if (menu and menu->take_calibration())
			body->ask_calibration();
		{
			std::lock_guard lock(mutex);
			if (known != found)
			{
				if (found.headset and (known.headset_model != found.headset_model or known.headset_system != found.headset_system))
					log_info("driver.headset", found.headset_model, found.headset_system);
				if (found.headset and (not logged_floor or known.height_from_floor != found.height_from_floor))
				{
					logged_floor = true;
					if (found.height_from_floor)
						log_info("driver.floor", -*found.height_from_floor);
					else
						log_warning("driver.no_floor");
				}
				known = found;
			}
		}
		body->set_feet_active(feet);

		std::memset(poses, 0, sizeof(poses));
		vr::VRServerDriverHost()->GetRawTrackedDevicePoses(current.prediction / 1000, poses, vr::k_unMaxTrackedDeviceCount);

		const float up = known.height_from_floor.value_or(0);
		const auto elapsed = now.time_since_epoch() + std::chrono::duration_cast<clock::duration>(std::chrono::duration<float, std::milli>(current.prediction));
		time = std::max(time + 1, int64_t(std::chrono::nanoseconds(elapsed).count()));
		body_simulation::input in{.time = time, .head = read_pose(poses[vr::k_unTrackedDeviceIndex_Hmd]), .hands = {}};
		if (in.head)
		{
			in.head->position.y() += up;
			last_head = now;
			if (not std::exchange(logged_head, true))
				log_info("driver.head_height", in.head->position.y());
		}

		for (int side = 0; side < 2; ++side)
		{
			const controller * chosen = nullptr;
			for (const auto & i: known.hands[side])
			{
				if (read_pose(poses[i.index]) and (not chosen or i.index == used[side]))
					chosen = &i;
			}
			if (not chosen)
				continue;
			used[side] = chosen->index;
			const bool by_hand = current.grip[side].has_value();
			if (logged_hands[side] != *chosen)
			{
				logged_hands[side] = *chosen;
				log_info("driver.controller", text(side == 0 ? "driver.left" : "driver.right"), chosen->model, chosen->type, text(by_hand ? "driver.grip_settings" : chosen->grip_source));
			}
			auto grip = to_grip(*read_pose(poses[chosen->index]), by_hand ? *current.grip[side] : chosen->grip.value_or(grip_offset{}));
			grip.position.y() += up;
			in.hands[side] = grip;
		}

		if (const bool now_lost = now - last_head > 1s; now_lost != lost)
		{
			lost = now_lost;
			log_info(lost ? "driver.lost" : "driver.found");
		}
		std::optional<body_simulation::output> out;
		if (not lost)
			out = body->update(in);
		if (out)
			posture = int(out->posture);
		height = body->height();
		tracked = out.has_value();
		if (menu and now >= next_status)
		{
			next_status = now + 50ms;
			control::status status{
			        .tracked = out.has_value(),
			        .posture = out ? out->posture : body_posture::automatic,
			        .height = body->height(),
			        .floor = current.enabled ? std::optional(body->floor() - up) : std::nullopt,
			        .calibrating = body->calibrating(),
			        .calibrations = body->calibrations(),
			        .headset = known.headset ? known.headset_model : std::string(),
			        .controllers = {},
			};
			for (int side = 0; side < 2; ++side)
			{
				if (in.hands[side] and logged_hands[side])
					status.controllers[side] = logged_hands[side]->model;
			}
			menu->set_status(status);
		}

		for (size_t i = 0; i < trackers.size(); ++i)
		{
			if (not(wanted & tracker_infos[i].group))
				trackers[i]->update(tracker_state::disconnected, {});
			else if (not out)
				trackers[i]->update(tracker_state::lost, {});
			else
			{
				auto pose = out->joints[tracker_infos[i].description.joint];
				pose.position.y() -= up;
				trackers[i]->update(tracker_state::tracked, pose);
			}
		}
	};

	while (not stop.stop_requested())
	{
		const auto now = clock::now();
		try
		{
			frame(now);
		}
		catch (const std::exception & e)
		{
			if (now >= next_error)
				log_warning("driver.error", std::string(e.what()));
			next_error = now + 10s;
		}
		next_frame = std::max(next_frame + std::chrono::duration_cast<clock::duration>(std::chrono::duration<float>(1 / current.rate)), now);
		std::this_thread::sleep_until(next_frame);
	}
}
}
}

SHAUNA_FBT_SIMULATION_EXPORT void * HmdDriverFactory(const char * interface_name, int * return_code)
{
	static shauna::fbt::simulation::provider provider;
	if (std::strcmp(interface_name, vr::IServerTrackedDeviceProvider_Version) == 0)
		return static_cast<vr::IServerTrackedDeviceProvider *>(&provider);
	if (return_code)
		*return_code = vr::VRInitError_Init_InterfaceNotFound;
	return nullptr;
}
