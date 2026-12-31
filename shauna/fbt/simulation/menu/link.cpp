#include "shauna/fbt/simulation/menu/link.h"

#include "shauna/fbt/simulation/core/body_poses.h"
#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/report.h"
#include "shauna/fbt/simulation/core/text.h"

#include <fstream>
#include <iterator>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using nlohmann::json;
using namespace std::chrono_literals;

namespace shauna::fbt::simulation::menu
{
namespace
{
#ifdef _WIN32
using socket_type = SOCKET;
const socket_type no_socket = INVALID_SOCKET;
void close_socket(socket_type s)
{
	closesocket(s);
}
const DWORD patience = 2000;
struct sockets
{
	sockets()
	{
		WSADATA data;
		WSAStartup(MAKEWORD(2, 2), &data);
	}
	~sockets()
	{
		WSACleanup();
	}
};
#else
using socket_type = int;
const socket_type no_socket = -1;
void close_socket(socket_type s)
{
	::close(s);
}
const timeval patience{2, 0};
struct sockets
{
};
#endif

#ifdef MSG_NOSIGNAL
constexpr int quiet = MSG_NOSIGNAL;
#else
constexpr int quiet = 0;
#endif

std::string read_file(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

struct answer
{
	int status = 0;
	json body;
};

struct address
{
	uint16_t port = 0;
	std::string key;

	static address read(const fs::path & file)
	{
		const auto text = json::parse(read_file(file), nullptr, false);
		address res;
		if (not text.is_object() or not text.contains("url") or not text["url"].is_string() or not text.contains("key") or not text["key"].is_string())
			return res;
		constexpr std::string_view start = "http://127.0.0.1:";
		const auto url = text["url"].get<std::string>();
		if (url.starts_with(start))
			res.port = uint16_t(std::atoi(url.c_str() + start.size()));
		res.key = text["key"];
		return res;
	}

	answer ask(const std::string & method, const std::string & what, const std::string & body = {}) const
	{
		if (not port)
			return {};
		const auto s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (s == no_socket)
			return {};
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&patience), sizeof(patience));
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&patience), sizeof(patience));
		sockaddr_in to{};
		to.sin_family = AF_INET;
		to.sin_port = htons(port);
		to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		std::string text;
		if (connect(s, reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0)
		{
			const std::string request = method + " /v1/" + what + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\nAuthorization: Bearer " + key + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
			size_t sent = 0;
			while (sent < request.size())
			{
				const auto n = send(s, request.data() + sent, int(request.size() - sent), quiet);
				if (n <= 0)
					break;
				sent += size_t(n);
			}
			char buffer[8192];
			for (int n; text.size() < (1 << 20) and (n = int(recv(s, buffer, sizeof(buffer), 0))) > 0;)
				text.append(buffer, size_t(n));
		}
		close_socket(s);
		const auto end = text.find("\r\n\r\n");
		if (end == std::string::npos or not text.starts_with("HTTP/1.1 "))
			return {};
		return {std::atoi(text.c_str() + 9), json::parse(text.substr(end + 4), nullptr, false)};
	}
};

std::string reason(const answer & a)
{
	const auto it = a.body.is_object() ? a.body.find("error") : a.body.end();
	return a.body.is_object() and it != a.body.end() and it->is_string() ? it->get<std::string>() : std::to_string(a.status);
}

constexpr std::array with_poses{body_posture::chair, body_posture::floor, body_posture::lying_back, body_posture::lying_front, body_posture::lying_side, body_posture::all_fours};

std::map<body_posture, control::pose_list> poses_without_driver(const fs::path & directory, const settings & current)
{
	std::map<body_posture, control::pose_list> res;
	body_poses included;
	included.load({}, {});
	for (auto i: with_poses)
		res[i] = {included.titles(i), included.get(i).title};
	std::error_code ec;
	std::set<fs::path> files;
	for (const auto & i: fs::directory_iterator(directory, ec))
		files.insert(i.path());
	for (const auto & file: files)
	{
		try
		{
			for (const auto & pose: custom_pose::read(read_file(file)))
				res[pose.posture].titles.push_back(pose.title);
		}
		catch (const std::exception &)
		{
		}
	}
	for (const auto & [posture, title]: current.poses)
	{
		if (const auto it = res.find(posture); it != res.end() and std::ranges::find(it->second.titles, title) != it->second.titles.end())
			it->second.chosen = title;
	}
	return res;
}
}

link::link(const fs::path & config, const fs::path & data) :
        config(config), data(data), settings_path(config / "settings.json"), poses_path(config / "poses"), connection_path(data / "connection.json")
{
	settings_file file(settings_path);
	file.create();
	if (auto first = file.poll())
		now.current = *first;
	now.poses = poses_without_driver(poses_path, now.current);
	thread = std::jthread([this](std::stop_token stop) { run(stop); });
}

snapshot link::get() const
{
	std::lock_guard lock(mutex);
	return now;
}

void link::change(const std::string & changes)
{
	{
		std::lock_guard lock(mutex);
		auto merged = json::parse(now.current.to_json());
		merged.merge_patch(json::parse(changes));
		now.current = settings::parse(merged.dump());
		for (auto & [posture, list]: now.poses)
		{
			if (const auto it = now.current.poses.find(posture); it != now.current.poses.end())
				list.chosen = it->second;
		}
		auto all = patch.empty() ? json::object() : json::parse(patch);
		auto join = [](auto && self, json & to, const json & from) -> void {
			for (const auto & [key, value]: from.items())
			{
				if (value.is_object() and to.contains(key) and to[key].is_object())
					self(self, to[key], value);
				else
					to[key] = value;
			}
		};
		join(join, all, json::parse(changes));
		patch = all.dump();
		last_change = std::chrono::steady_clock::now();
	}
	wake.notify_all();
}

void link::add_poses(std::string content)
{
	{
		std::lock_guard lock(mutex);
		new_poses = std::move(content);
	}
	wake.notify_all();
}

void link::calibrate()
{
	{
		std::lock_guard lock(mutex);
		calibration = true;
	}
	wake.notify_all();
}

void link::prepare_vrchat(bool wanted)
{
	{
		std::lock_guard lock(mutex);
		vrchat_wanted = wanted;
		now.vrchat_waiting = false;
	}
	wake.notify_all();
}

void link::look_at_vrchat()
{
	using enum vrchat_options::state;
	auto found = vrchat_options::read().now;
	bool wanted;
	{
		std::lock_guard lock(mutex);
		wanted = vrchat_wanted;
	}
	bool waiting = false;
	if (wanted and found == missing)
	{
		if (vrchat_options::vrchat_is_open())
			waiting = true;
		else
		{
			try
			{
				vrchat_options::prepare();
				found = vrchat_options::read().now;
				log_info("menu.vrchat.done");
				tell(text("menu.vrchat.done"), false);
			}
			catch (const std::exception & e)
			{
				tell(format_text("menu.vrchat.failed", std::string(e.what())), true);
			}
			wanted = false;
		}
	}
	std::lock_guard lock(mutex);
	now.vrchat = found;
	now.vrchat_waiting = waiting and vrchat_wanted;
	if (not wanted)
		vrchat_wanted = false;
}

void link::tell(std::string message, bool failed)
{
	std::lock_guard lock(mutex);
	now.message = std::move(message);
	now.failed = failed;
	++now.messages;
}

fs::path link::save_report()
{
	try
	{
		[[maybe_unused]] const sockets started;
		const auto state = address::read(connection_path).ask("GET", "state");
		const auto path = simulation::save_report(config, data, state.status == 200 ? state.body.dump(2, ' ', false, json::error_handler_t::replace) : std::string());
		tell(format_text("report.saved", platform::to_show(path)), false);
		return path;
	}
	catch (const std::exception & e)
	{
		tell(e.what(), true);
		return {};
	}
}

void link::run(std::stop_token stop)
{
	[[maybe_unused]] const sockets started;
	settings_file file(settings_path);
	address driver;
	bool connected = false;
	auto next_slow = std::chrono::steady_clock::now();
	auto next_try = next_slow;
	while (not stop.stop_requested())
	{
		std::string changes, content;
		bool calibrate_now = false;
		{
			std::unique_lock lock(mutex);
			wake.wait_for(lock, stop, connected ? 60ms : 250ms, [&] { return not patch.empty() or not new_poses.empty() or calibration; });
			changes = std::exchange(patch, {});
			content = std::exchange(new_poses, {});
			calibrate_now = std::exchange(calibration, false);
		}
		if (stop.stop_requested() and changes.empty())
			break;
		const auto time = std::chrono::steady_clock::now();
		const bool slow = time >= next_slow or not content.empty();
		if (slow)
			next_slow = time + 1s;

		if (connected or time >= next_try or not changes.empty() or not content.empty() or calibrate_now)
		{
			next_try = time + 1s;
			if (not connected)
				driver = address::read(connection_path);
			const auto state = driver.ask("GET", "state");
			const bool was = std::exchange(connected, state.status == 200 and state.body.is_object());
			if (was and not connected)
				file.forget();
			if (connected)
			{
				try
				{
					control::status status;
					const auto & s = state.body;
					status.tracked = s.at("tracked");
					if (s.at("posture").is_string())
						status.posture = magic_enum::enum_cast<body_posture>(s["posture"].get<std::string>()).value_or(body_posture::automatic);
					status.height = s.at("height_cm").get<float>() / 100;
					status.calibrating = s.at("calibrating");
					status.calibrations = s.at("calibrations");
					status.headset = s.at("headset");
					status.headset_unsure = s.value("headset_unsure", false);
					const auto & hands = s.at("controllers");
					status.controllers = {hands.at("left").get<std::string>(), hands.at("right").get<std::string>()};
					if (const auto legs = s.value("legs_by_hand", json::object()); legs.is_object())
						status.legs = uint8_t((legs.value("left", false) ? 1 : 0) | (legs.value("right", false) ? 2 : 0));
					std::lock_guard lock(mutex);
					now.status = status;
				}
				catch (const json::exception &)
				{
					connected = false;
				}
			}
			std::lock_guard lock(mutex);
			now.connected = connected;
			if (not connected)
				now.status = {};
		}

		try
		{
			if (not changes.empty())
			{
				if (connected)
				{
					if (const auto res = driver.ask("PATCH", "settings", changes); res.status != 200)
						throw std::runtime_error(reason(res));
				}
				else
					change_settings(settings_path, changes);
			}
			if (not content.empty())
			{
				const auto found = custom_pose::read(content);
				if (connected)
				{
					if (const auto res = driver.ask("POST", "poses", content); res.status != 200)
						throw std::runtime_error(reason(res));
				}
				else
					custom_pose::save(content, poses_path);
				tell(format_text("menu.poses.added", found.at(0).title), false);
			}
			if (calibrate_now)
			{
				const auto res = driver.ask("POST", "calibrate");
				if (res.status == 0)
					throw std::runtime_error(text("menu.steamvr_closed"));
				if (res.status != 200)
					throw std::runtime_error(reason(res));
			}
		}
		catch (const std::exception & e)
		{
			tell(e.what(), true);
			file.forget();
			std::lock_guard lock(mutex);
			last_change = {};
		}

		if (not slow)
			continue;
		look_at_vrchat();
		auto next = file.poll();
		std::map<body_posture, control::pose_list> poses;
		if (connected)
		{
			const auto list = driver.ask("GET", "poses");
			const auto known = list.status == 200 and list.body.is_object() ? list.body : json::object();
			for (const auto & [name, one]: known.items())
			{
				if (const auto posture = magic_enum::enum_cast<body_posture>(name); posture and one.contains("titles") and one.contains("chosen"))
					poses[*posture] = {one["titles"].get<std::vector<std::string>>(), one["chosen"].get<std::string>()};
			}
		}
		std::lock_guard lock(mutex);
		if (not patch.empty() or time - last_change < 700ms)
		{
			if (next)
				file.forget();
			continue;
		}
		if (next)
			now.current = *next;
		now.poses = poses.empty() ? poses_without_driver(poses_path, now.current) : std::move(poses);
	}
}
}
