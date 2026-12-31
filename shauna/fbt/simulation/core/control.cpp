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

std::string unknown_key(const json & patch, const json & known, const std::string & where = {})
{
	for (const auto & [key, value]: patch.items())
	{
		const auto it = known.find(key);
		if (it == known.end())
			return where + key;
		if (value.is_object() and it->is_object())
		{
			if (auto res = unknown_key(value, *it, where + key + "."); not res.empty())
				return res;
		}
	}
	return {};
}

std::string file_name(const std::string & title)
{
	std::string res;
	for (unsigned char c: title)
	{
		if (std::isalnum(c) and c < 128)
			res += char(std::tolower(c));
		else if (not res.empty() and res.back() != '-')
			res += '-';
	}
	while (not res.empty() and res.back() == '-')
		res.pop_back();
	return "pose-" + (res.empty() ? "1" : res.substr(0, 40));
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
	        {"controllers", {{"left", now.controllers[0]}, {"right", now.controllers[1]}}},
	});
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
	const auto changes = json::parse(patch, nullptr, false);
	if (not changes.is_object())
		return error(400, text("settings.not_object"));
	auto known = json::parse(settings{}.to_json());
	for (auto posture: magic_enum::enum_values<body_posture>())
		known["poses"][std::string(magic_enum::enum_name(posture))] = "";
	if (const auto key = unknown_key(changes, known); not key.empty())
		return error(400, format_text("connection.unknown", key));

	settings current;
	try
	{
		std::error_code ec;
		if (fs::exists(settings_path, ec))
			current = settings::parse(read_file(settings_path));
	}
	catch (const std::exception & e)
	{
		return error(409, format_text("settings.wrong", std::string(e.what())));
	}
	auto merged = json::parse(current.to_json());
	merged.merge_patch(changes);
	const auto next = settings::parse(merged.dump());
	if (not(next == current) and not platform::replace_file(settings_path, next.to_text(), false))
		return error(500, format_text("settings.unwritable", platform::to_show(settings_path)));
	changed = true;
	return good(json::parse(next.to_json()));
}

http_response control::add_poses(const std::string & content)
{
	const auto found = custom_pose::read(content);
	std::error_code ec;
	fs::create_directories(poses_path, ec);
	const auto first = content.find_first_not_of(" \t\r\n");
	const std::string extension = first != std::string::npos and (content[first] == '{' or content[first] == '[') ? ".json" : ".txt";
	const auto name = file_name(found.at(0).title);
	for (int i = 1; i < 1000; ++i)
	{
		const auto path = poses_path / (name + (i > 1 ? "-" + std::to_string(i) : "") + extension);
		if (fs::exists(path, ec))
		{
			if (read_file(path) != content)
				continue;
		}
		else if (not platform::replace_file(path, content, false))
			return error(500, format_text("settings.unwritable", platform::to_show(path)));
		changed = true;
		json added = json::array();
		for (const auto & pose: found)
			added.push_back({{"title", pose.title}, {"posture", magic_enum::enum_name(pose.posture)}, {"frames", pose.frames.size()}});
		return good({{"added", added}});
	}
	return error(409, name);
}
}
