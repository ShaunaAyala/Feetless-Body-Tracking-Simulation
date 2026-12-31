#include "shauna/fbt/simulation/core/control.h"

#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <random>

namespace fs = std::filesystem;
using nlohmann::json;

namespace shauna::fbt::simulation
{
namespace
{
std::string new_key()
{
	std::random_device random;
	std::string res;
	for (int i = 0; i < 32; ++i)
		res += "0123456789abcdef"[random() & 15];
	return res;
}

bool same(std::string_view a, std::string_view b)
{
	unsigned char difference = a.size() != b.size();
	for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
		difference |= static_cast<unsigned char>(a[i] ^ b[i]);
	return difference == 0;
}

http_response error(int status, const std::string & message)
{
	return {.status = status, .body = json{{"error", message}}.dump(-1, ' ', false, json::error_handler_t::replace)};
}

http_response good(const json & body)
{
	return {.status = 200, .body = body.dump(-1, ' ', false, json::error_handler_t::replace)};
}

std::string read_file(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

double centimeters(float meters)
{
	return std::round(meters * 1000.) / 10;
}

}

control::control(fs::path settings, fs::path poses, fs::path data) :
        settings_path(std::move(settings)), poses_path(std::move(poses)), connection_path(data / "connection.json"), key(new_key())
{
	server = std::make_unique<local_server>([this](const http_request & request) { return answer(request); });
	port = server->port();
	const json connection{{"url", "http://127.0.0.1:" + std::to_string(port) + "/v1/"}, {"key", key}};
	if (not platform::replace_file(connection_path, connection.dump() + "\n", true))
		throw std::runtime_error(platform::to_show(connection_path));
}

control::~control()
{
	server.reset();
	std::error_code ec;
	fs::remove(connection_path, ec);
}

void control::set_status(const status & next)
{
	std::lock_guard lock(mutex);
	now = next;
}

void control::set_poses(std::map<body_posture, pose_list> next)
{
	std::lock_guard lock(mutex);
	poses = std::move(next);
}

http_response control::answer(const http_request & r)
{
	if (r.method == "OPTIONS")
		return {.status = 204, .body = {}};

	const auto host = r.headers.find("host");
	if (host == r.headers.end() or (host->second != "127.0.0.1:" + std::to_string(port) and host->second != "localhost:" + std::to_string(port)))
		return error(403, "host");
	const auto given = r.headers.find("authorization");
	if (given == r.headers.end() or not same(given->second, "Bearer " + key))
		return error(401, "key");

	struct route
	{
		const char * method;
		const char * path;
		std::function<http_response()> action;
	};
	const route routes[]{
	        {"GET", "/v1/state", [&] { return state(); }},
	        {"GET", "/v1/settings", [&] { return good(json::parse(settings::parse(read_file(settings_path)).to_json())); }},
	        {"PATCH", "/v1/settings", [&] { return change_settings(r.body); }},
	        {"GET", "/v1/poses", [&] { return list_poses(); }},
	        {"POST", "/v1/poses", [&] { return add_poses(r.body); }},
	        {"POST", "/v1/buttons", [&] { return set_buttons(r.body); }},
	        {"POST", "/v1/calibrate", [&] {
		         {
			         std::lock_guard lock(mutex);
			         if (not now.tracked)
				         return error(409, text("connection.no_headset"));
		         }
		         calibration = true;
		         return good(json::object());
	         }},
	};
	bool exists = false;
	for (const auto & i: routes)
	{
		if (r.path != i.path)
			continue;
		exists = true;
		if (r.method != i.method)
			continue;
		try
		{
			return i.action();
		}
		catch (const std::exception & e)
		{
			return error(400, e.what());
		}
	}
	return exists ? error(405, r.method) : error(404, r.path);
}

http_response control::state()
{
	std::lock_guard lock(mutex);
	auto hands = buttons;
	if (std::chrono::steady_clock::now() - buttons_told > std::chrono::milliseconds(1500))
		hands = {.connected = false, .paused = false, .error = buttons.error};
	return good({
	        {"name", names::id},
	        {"version", SHAUNA_FBT_SIMULATION_VERSION},
	        {"tracked", now.tracked},
	        {"posture", now.posture == body_posture::automatic ? json(nullptr) : json(magic_enum::enum_name(now.posture))},
	        {"height_cm", centimeters(now.height)},
	        {"floor_cm", now.floor ? json(centimeters(*now.floor)) : json(nullptr)},
	        {"calibrating", now.calibrating},
	        {"calibrations", now.calibrations},
	        {"headset", now.headset},
	        {"headset_unsure", now.headset_unsure},
	        {"controllers", {{"left", now.controllers[0]}, {"right", now.controllers[1]}}},
	        {"legs_by_hand", {{"left", bool(now.legs & 1)}, {"right", bool(now.legs & 2)}}},
	        {"buttons", json::parse(hands.to_text())},
	});
}

http_response control::set_buttons(const std::string & text)
{
	const auto next = buttons_status::parse(text);
	std::lock_guard lock(mutex);
	buttons = next;
	buttons_told = std::chrono::steady_clock::now();
	new_buttons = next;
	return good(json::object());
}

http_response control::list_poses()
{
	std::lock_guard lock(mutex);
	json res = json::object();
	for (const auto & [posture, list]: poses)
		res[std::string(magic_enum::enum_name(posture))] = {{"titles", list.titles}, {"chosen", list.chosen}};
	return good(res);
}

http_response control::change_settings(const std::string & patch)
{
	try
	{
		const auto next = simulation::change_settings(settings_path, patch);
		changed = true;
		return good(json::parse(next.to_json()));
	}
	catch (const settings_unfinished & e)
	{
		return error(409, e.what());
	}
	catch (const settings_unwritable & e)
	{
		return error(500, e.what());
	}
}

http_response control::add_poses(const std::string & content)
{
	json added = json::array();
	for (const auto & pose: custom_pose::save(content, poses_path))
		added.push_back({{"title", pose.title}, {"posture", magic_enum::enum_name(pose.posture)}, {"frames", pose.frames.size()}});
	changed = true;
	return good({{"added", added}});
}
}
