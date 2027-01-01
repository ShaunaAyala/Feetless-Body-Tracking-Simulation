#include "shauna/fbt/simulation/driver/device_finder.h"
#include "shauna/fbt/simulation/driver/helper.h"
#include "shauna/fbt/simulation/core/control.h"
#include "shauna/fbt/simulation/core/device_names.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/presence.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/sound.h"
#include "shauna/fbt/simulation/core/body_simulation.h"
#include "shauna/fbt/simulation/driver/still_hands.h"
#include "shauna/fbt/simulation/driver/tracker.h"
#include "shauna/fbt/simulation/core/vrchat_log.h"
#include "shauna/fbt/simulation/core/vrchat_options.h"
#include "shauna/fbt/simulation/core/vrchat_triggers.h"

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

const std::string & side_name(int side)
{
	return text(side == 0 ? "driver.left" : "driver.right");
}

class controller_watch
{
	enum
	{
		unknown,
		moving,
		frozen,
		lost,
	} state = unknown;
	Eigen::Vector3f last{};
	clock::time_point changed{};
	int lines = 0;

public:
	void look(const std::optional<body_simulation::pose> & pose, int side, clock::time_point now)
	{
		constexpr int most = 60;
		if (pose and (state == unknown or state == lost or pose->position != last))
		{
			if ((state == frozen or state == lost) and lines < most)
				log_info("driver.hand_back", side_name(side), std::chrono::duration<float>(now - changed).count());
			last = pose->position;
			state = moving;
			changed = now;
		}
		else if (state == moving and now - changed > 1s)
		{
			state = pose ? frozen : lost;
			if (++lines < most)
				log_info(pose ? "driver.hand_frozen" : "driver.hand_lost", side_name(side));
		}
	}
};

class leg_watch
{
	bool active = false;
	std::optional<Eigen::Vector3f> hand_start, foot_start;
	float hand_far = 0, foot_far = 0;
	int frames = 0, without_hand = 0;

public:
	void look(bool moves, int side, const body_simulation::input & in, const std::optional<body_simulation::output> & out)
	{
		if (not moves)
		{
			if (active)
				log_info("legs.moved", side_name(side), hand_far * 100, foot_far * 100, frames ? 100.f * float(without_hand) / float(frames) : 0.f);
			*this = {};
			return;
		}
		active = true;
		if (not in.head or not out)
			return;
		++frames;
		auto measure = [&](const Eigen::Vector3f & position, std::optional<Eigen::Vector3f> & start, float & most) {
			const Eigen::Vector3f from_head = position - in.head->position;
			if (not start)
				start = from_head;
			most = std::max(most, (from_head - *start).norm());
		};
		if (in.hands[side])
			measure(in.hands[side]->position, hand_start, hand_far);
		else
			++without_hand;
		measure(out->joints[side == 0 ? body_solver::left_foot : body_solver::right_foot].position, foot_start, foot_far);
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
	std::optional<std::string> told_game;

	std::atomic<uint8_t> wanted = 0;
	std::atomic<uint8_t> feet = 0;
	std::atomic<clock::rep> feet_told = 0;
	std::atomic<bool> buttons_wanted = false;
	std::atomic<bool> menu_wanted = false;
	std::optional<helper> buttons_program;
	std::optional<helper> menu_program;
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
		buttons_program.emplace(platform::own_directory() / "shauna_fbt_simulation_space_drag.exe", text("driver.buttons_program"));
		menu_program.emplace(platform::own_directory() / "shauna_fbt_simulation_menu.exe", names::display);
#else
		buttons_program.emplace(platform::own_directory() / "shauna_fbt_simulation_space_drag", text("driver.buttons_program"));
		menu_program.emplace(platform::own_directory() / "shauna_fbt_simulation_menu", names::display);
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
	buttons_program.reset();
	menu_program.reset();
	buttons_wanted = false;
	menu_wanted = false;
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
		const bool ready = current.headset.has_value();
		if (buttons_program)
			buttons_program->keep(buttons_wanted and ready and not vr::VRServerDriverHost()->IsExiting());
		if (menu_program)
			menu_program->keep(menu_wanted and ready and not vr::VRServerDriverHost()->IsExiting());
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
	{
		feet = request[5] - '0';
		feet_told = clock::now().time_since_epoch().count();
	}
	if (request.starts_with("game "))
	{
		std::lock_guard lock(mutex);
		told_game = request.substr(5);
	}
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
		buttons_wanted = current.wants_buttons();
		menu_wanted = current.steamvr_menu;
		connect_menu();
		tell_poses();
	}
	catch (const std::exception & e)
	{
		log_warning("driver.error", std::string(e.what()));
		return;
	}
	calibration_sound sound(platform::data_directory());
	presence discord(names::discord_application);
	vrchat_triggers triggers;
	std::atomic<bool> vrchat_calibrated = false;
	vrchat_log vrchat([&](vrchat_log::event event) {
		body->set_application_calibrating(event != vrchat_log::event::finished);
		if (event == vrchat_log::event::started)
			triggers.begin(clock::now());
		else
			triggers.end();
		if (event == vrchat_log::event::calibrated)
			vrchat_calibrated = true;
	});
	int calibrations = body->calibrations();
	bool sound_failed = false;
	std::optional<vrchat_options::result> vrchat_now;
	auto look_at_vrchat = [&] {
		const auto next = vrchat_options::read();
		if (vrchat_now and vrchat_now->off == next.off and vrchat_now->now == next.now)
			return;
		vrchat_now = next;
		if (next.now == vrchat_options::state::ready)
			log_info("vrchat.ready");
		else if (next.now == vrchat_options::state::missing)
		{
			std::string off;
			for (const auto & i: next.off)
				off += (off.empty() ? "" : ", ") + i;
			log_warning("vrchat.off", off);
		}
	};
	auto next_look = clock::now();

	devices known;
	std::array<std::optional<controller>, 2> logged_hands;
	std::array<controller_watch, 2> hand_watch;
	std::array<leg_watch, 2> leg_moves;
	still_hands still(platform::data_directory());
	std::array<uint32_t, 2> used{vr::k_unTrackedDeviceIndexInvalid, vr::k_unTrackedDeviceIndexInvalid};
	std::string game;
	auto game_told = clock::now();
	bool simple = false;
	bool logged_head = false;
	bool logged_floor = false;
	bool lost = true;
	int64_t time = 0;
	auto next_frame = clock::now();
	auto next_poll = next_frame + 1s;
	auto last_head = next_frame - 1h;
	auto next_error = next_frame;
	auto next_status = next_frame;
	auto next_card = next_frame;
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
				buttons_wanted = current.wants_buttons();
				menu_wanted = current.steamvr_menu;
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
				if (found.headset and known.headset != found.headset)
				{
					const auto & h = *found.headset;
					log_info("driver.headset", headset_name(h), h.model, h.system);
					if (not is_known_headset(h))
						log_info("driver.headset_new", h.model, h.manufacturer, h.system, h.type);
				}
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
		if (const auto told = menu ? menu->take_buttons() : std::nullopt)
		{
			feet = told->legs;
			feet_told = now.time_since_epoch().count();
			game = told->game;
			game_told = now;
		}
		{
			std::lock_guard lock(mutex);
			if (told_game)
			{
				game = *std::exchange(told_game, std::nullopt);
				game_told = now;
			}
		}
		if (now - game_told > 3s)
			game.clear();
		if (const bool next = current.simple_in(game); next != simple)
		{
			simple = next;
			log_info(simple ? "simple.on" : "simple.off", game);
		}
		if (now >= next_card)
		{
			next_card = now + 1s;
			std::optional<presence::card> card;
			if (current.show_in_discord and current.enabled and not simple and known.headset)
				card = {
				        .title = names::display,
				        .details = text("discord.details"),
				        .state = headset_name(*known.headset, current.headset),
				        .first = {text("discord.download"), names::page},
				        .second = {text("discord.join"), "https://" + std::string(names::discord_invite)},
				        .picture = names::discord_picture,
				};
			discord.show(std::move(card));
		}
		wanted = current.enabled and not simple ? current.trackers : 0;
		if (feet and now.time_since_epoch() - clock::duration(feet_told) > 1s)
		{
			feet = 0;
			log_warning("legs.forgotten");
		}
		const uint8_t legs = feet;
		body->set_feet_active(legs);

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

		std::array<uint64_t, 2> to_hold{};
		for (int side = 0; side < 2; ++side)
		{
			if (not(legs >> side & 1) or current.hands_with_legs or not current.enabled)
				continue;
			for (const auto & i: known.hands[side])
				to_hold[side] |= i.index < 64 ? uint64_t(1) << i.index : 0;
		}
		still.hold(to_hold, read_pose(poses[vr::k_unTrackedDeviceIndex_Hmd]));
		body->set_hands_still(still.still());
		auto read_hand = [&](uint32_t index) {
			auto res = read_pose(poses[index]);
			still.correct(index, res, current.prediction / 1000);
			return res;
		};

		for (int side = 0; side < 2; ++side)
		{
			const controller * chosen = nullptr;
			for (const auto & i: known.hands[side])
			{
				if (read_hand(i.index) and (not chosen or i.index == used[side]))
					chosen = &i;
			}
			hand_watch[side].look(chosen ? read_hand(chosen->index) : std::nullopt, side, now);
			const auto hand = chosen ? read_hand(chosen->index) : std::nullopt;
			if (not hand)
				continue;
			used[side] = chosen->index;
			const bool by_hand = current.grip[side].has_value();
			if (logged_hands[side] != *chosen)
			{
				logged_hands[side] = *chosen;
				if (known.hands[side].size() > 1)
					log_info("driver.several_controllers", side_name(side), known.hands[side].size());
				log_info("driver.controller", text(side == 0 ? "driver.left" : "driver.right"), chosen->info.model, chosen->info.type, text(by_hand ? "driver.grip_settings" : chosen->grip_source));
				if (not chosen->known and not by_hand)
					log_info("driver.controller_new", chosen->info.model, chosen->info.manufacturer, chosen->info.system, chosen->info.type, chosen->info.render_model);
			}
			auto grip = to_grip(*hand, by_hand ? *current.grip[side] : chosen->grip);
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
		for (int side = 0; side < 2; ++side)
			leg_moves[side].look(legs & (1 << side), side, in, out);
		height = body->height();
		tracked = out.has_value();
		if (menu and now >= next_status)
		{
			next_status = now + 50ms;
			control::status status{
			        .tracked = out.has_value(),
			        .posture = out ? out->posture : body_posture::automatic,
			        .height = body->height(),
			        .floor = current.enabled ? std::optional(body->real_floor() - up) : std::nullopt,
			        .calibrating = body->calibrating(),
			        .calibrations = body->calibrations(),
			        .headset = known.headset ? headset_name(*known.headset, current.headset) : std::string(),
			        .headset_unsure = known.headset and is_unsure_headset(*known.headset),
			        .controllers = {},
			        .legs = legs,
			        .simple = simple,
			        .buttons = {},
			};
			for (int side = 0; side < 2; ++side)
			{
				if (in.hands[side] and logged_hands[side])
					status.controllers[side] = controller_name(logged_hands[side]->info);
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
		if (triggers.update(now, current.enabled and current.vrchat_calibration, current.vrchat_port))
			log_warning("vrchat.no_answer");
		const bool in_vrchat = vrchat_calibrated.exchange(false);
		if (const int count = body->calibrations(); in_vrchat or count != calibrations)
		{
			calibrations = count;
			if (current.calibration_sound and not sound.play() and not std::exchange(sound_failed, true))
				log_warning("sound.failed");
		}
		if (now >= next_look)
		{
			next_look = now + 5s;
			look_at_vrchat();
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
