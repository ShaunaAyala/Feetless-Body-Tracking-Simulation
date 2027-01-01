#include "shauna/fbt/simulation/core/presence.h"

#include "shauna/fbt/simulation/core/log.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace shauna::fbt::simulation
{
namespace
{
using clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using nlohmann::json;

constexpr int patience = 500;
constexpr int most_discords = 10;
constexpr size_t longest_message = 1 << 20;

enum operation : uint32_t
{
	handshake = 0,
	message = 1,
	closing = 2,
	ping = 3,
	pong = 4,
};

#ifdef _WIN32
uint32_t own_process()
{
	return GetCurrentProcessId();
}

class channel
{
	HANDLE pipe = INVALID_HANDLE_VALUE;
	HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);

	template <typename Operation>
	DWORD finish(Operation && start)
	{
		OVERLAPPED state{};
		state.hEvent = event;
		ResetEvent(event);
		DWORD done = 0;
		if (not start(state) and GetLastError() != ERROR_IO_PENDING)
			return 0;
		if (WaitForSingleObject(event, patience) != WAIT_OBJECT_0)
			CancelIoEx(pipe, &state);
		return GetOverlappedResult(pipe, &state, &done, TRUE) ? done : 0;
	}

public:
	channel() = default;
	channel(const channel &) = delete;
	~channel()
	{
		close();
		CloseHandle(event);
	}
	bool is_open() const
	{
		return pipe != INVALID_HANDLE_VALUE;
	}
	void close()
	{
		if (is_open())
			CloseHandle(std::exchange(pipe, INVALID_HANDLE_VALUE));
	}
	bool open()
	{
		std::wstring start = L"\\\\.\\pipe\\";
		if (const wchar_t * own = _wgetenv(L"SHAUNA_FBT_SIMULATION_DIR"); own and *own)
			start += std::filesystem::path(own).filename().wstring() + L"-";
		start += L"discord-ipc-";
		for (int i = 0; i < most_discords and not is_open(); ++i)
			pipe = CreateFileW((start + std::to_wstring(i)).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		return is_open();
	}
	bool send(std::string_view data)
	{
		while (not data.empty())
		{
			const auto sent = finish([&](OVERLAPPED & state) { return WriteFile(pipe, data.data(), DWORD(data.size()), nullptr, &state); });
			if (not sent)
				return false;
			data.remove_prefix(sent);
		}
		return true;
	}
	bool receive(std::string & to)
	{
		std::array<char, 4096> buffer;
		for (DWORD ready = 0; PeekNamedPipe(pipe, nullptr, 0, nullptr, &ready, nullptr);)
		{
			if (not ready or to.size() > longest_message)
				return true;
			const auto read = finish([&](OVERLAPPED & state) { return ReadFile(pipe, buffer.data(), std::min<DWORD>(ready, DWORD(buffer.size())), nullptr, &state); });
			if (not read)
				return false;
			to.append(buffer.data(), read);
		}
		return false;
	}
};
#else
uint32_t own_process()
{
	return uint32_t(getpid());
}

#ifdef MSG_NOSIGNAL
constexpr int quiet = MSG_NOSIGNAL;
#else
constexpr int quiet = 0;
#endif

std::vector<std::filesystem::path> places()
{
	if (const char * own = std::getenv("SHAUNA_FBT_SIMULATION_DIR"); own and *own)
		return {own};
	std::filesystem::path start = "/tmp";
	for (const char * name: {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
	{
		if (const char * value = std::getenv(name); value and *value)
		{
			start = value;
			break;
		}
	}
	std::vector<std::filesystem::path> res{start};
	for (const char * inside: {"app/com.discordapp.Discord", "app/com.discordapp.DiscordCanary", "app/dev.vencord.Vesktop", "snap.discord"})
		res.push_back(start / inside);
	return res;
}

class channel
{
	int socket = -1;

	bool can(short what, int milliseconds)
	{
		pollfd ready{.fd = socket, .events = what, .revents = 0};
		return poll(&ready, 1, milliseconds) > 0;
	}
	bool open(const std::string & path)
	{
		sockaddr_un to{};
		to.sun_family = AF_UNIX;
		if (path.size() >= sizeof(to.sun_path))
			return false;
		std::memcpy(to.sun_path, path.c_str(), path.size() + 1);
		socket = ::socket(AF_UNIX, SOCK_STREAM, 0);
		if (socket < 0)
			return false;
		fcntl(socket, F_SETFD, FD_CLOEXEC);
		fcntl(socket, F_SETFL, O_NONBLOCK);
		if (connect(socket, reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0)
			return true;
		close();
		return false;
	}

public:
	channel() = default;
	channel(const channel &) = delete;
	~channel()
	{
		close();
	}
	bool is_open() const
	{
		return socket >= 0;
	}
	void close()
	{
		if (is_open())
			::close(std::exchange(socket, -1));
	}
	bool open()
	{
		for (const auto & place: places())
		{
			for (int i = 0; i < most_discords; ++i)
			{
				if (open((place / ("discord-ipc-" + std::to_string(i))).string()))
					return true;
			}
		}
		return false;
	}
	bool send(std::string_view data)
	{
		while (not data.empty())
		{
			const auto sent = ::send(socket, data.data(), data.size(), quiet);
			if (sent > 0)
				data.remove_prefix(size_t(sent));
			else if (sent < 0 and errno == EINTR)
				continue;
			else if (sent == 0 or (errno != EAGAIN and errno != EWOULDBLOCK) or not can(POLLOUT, patience))
				return false;
		}
		return true;
	}
	bool receive(std::string & to)
	{
		std::array<char, 4096> buffer;
		while (to.size() <= longest_message)
		{
			const auto read = recv(socket, buffer.data(), buffer.size(), 0);
			if (read > 0)
				to.append(buffer.data(), size_t(read));
			else if (read < 0 and errno == EINTR)
				continue;
			else
				return read < 0 and (errno == EAGAIN or errno == EWOULDBLOCK);
		}
		return true;
	}
};
#endif

void add_number(std::string & to, uint32_t number)
{
	for (int i = 0; i < 4; ++i)
		to += char(number >> (8 * i) & 0xff);
}

uint32_t number_at(std::string_view from, size_t where)
{
	uint32_t res = 0;
	for (int i = 0; i < 4; ++i)
		res |= uint32_t(uint8_t(from[where + size_t(i)])) << (8 * i);
	return res;
}

std::string packet(operation what, std::string_view content)
{
	std::string res;
	add_number(res, what);
	add_number(res, uint32_t(content.size()));
	return res.append(content);
}

std::string word(const json & from, const char * key)
{
	const auto it = from.find(key);
	return it != from.end() and it->is_string() ? it->get<std::string>() : std::string();
}
}

presence::presence(std::string application, times wait) :
        application(std::move(application)),
        wait(wait),
        start(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()),
        thread([this](std::stop_token stop) { run(stop); })
{
}

presence::~presence()
{
	thread.request_stop();
	thread.join();
}

void presence::show(std::optional<card> next)
{
	{
		std::lock_guard lock(mutex);
		if (wanted == next)
			return;
		wanted = std::move(next);
		changed = true;
	}
	wake.notify_all();
}

std::string presence::activity(const std::optional<card> & card, int number) const
{
	json content;
	if (card)
	{
		content = {
		        {"type", 0},
		        {"details", card->details},
		        {"timestamps", {{"start", start}}},
		        {"assets", {{"large_image", card->picture}, {"large_text", card->title}}},
		        {"buttons", json::array()},
		        {"instance", false},
		};
		if (not card->state.empty())
			content["state"] = card->state;
		for (const auto & i: {card->first, card->second})
		{
			if (not i.url.empty())
				content["buttons"].push_back({{"label", i.label}, {"url", i.url}});
		}
	}
	const json all{{"cmd", "SET_ACTIVITY"}, {"nonce", std::to_string(number)}, {"args", {{"pid", own_process()}, {"activity", content}}}};
	return packet(message, all.dump(-1, ' ', false, json::error_handler_t::replace));
}

void presence::run(std::stop_token stop)
{
	channel discord;
	std::string received;
	bool ready = false, told = false, complained = false;
	std::optional<card> shown;
	int number = 0;
	auto next_try = clock::now(), next_change = next_try, answer_before = next_try;

	auto leave = [&] {
		discord.close();
		received.clear();
		ready = false;
		shown.reset();
		next_try = clock::now() + wait.retry;
	};
	auto complain = [&](const json & why) {
		if (not std::exchange(complained, true))
			log_warning("discord.rejected", word(why, "message"));
	};
	auto understand = [&](uint32_t what, const std::string & content) {
		if (what == ping)
			return discord.send(packet(pong, content));
		const auto said = json::parse(content, nullptr, false);
		if (what == closing)
		{
			if (said.is_object())
				complain(said);
			return false;
		}
		if (what != message or not said.is_object())
			return true;
		if (word(said, "evt") == "READY")
			ready = true;
		else if (word(said, "evt") == "ERROR")
			complain(said.value("data", json::object()));
		else if (word(said, "cmd") == "SET_ACTIVITY" and shown and not std::exchange(told, true))
			log_info("discord.shown");
		return true;
	};

	while (not stop.stop_requested())
	{
		std::optional<card> now_wanted;
		{
			std::unique_lock lock(mutex);
			if (not wanted and not discord.is_open())
				wake.wait(lock, stop, [&] { return wanted.has_value(); });
			else
				wake.wait_for(lock, stop, std::min(wait.look, ready or not discord.is_open() ? wait.look : 100ms), [&] { return changed; });
			changed = false;
			now_wanted = wanted;
		}
		if (stop.stop_requested())
			break;
		const auto now = clock::now();
		if (not discord.is_open())
		{
			if (not now_wanted or now < next_try)
				continue;
			next_try = now + wait.retry;
			if (not discord.open())
				continue;
			answer_before = now + 10s;
			if (not discord.send(packet(handshake, json{{"v", 1}, {"client_id", application}}.dump())))
				leave();
			continue;
		}
		if (not discord.receive(received))
		{
			leave();
			continue;
		}
		bool good = true;
		while (good and received.size() >= 8)
		{
			const auto size = number_at(received, 4);
			good = size <= longest_message;
			if (not good or received.size() < 8 + size_t(size))
				break;
			const auto what = number_at(received, 0);
			const auto content = received.substr(8, size);
			received.erase(0, 8 + size_t(size));
			good = understand(what, content);
		}
		if (not good or (not ready and now > answer_before))
		{
			leave();
			continue;
		}
		if (not now_wanted)
		{
			if (shown)
				discord.send(activity(std::nullopt, ++number));
			leave();
			next_try = now;
		}
		else if (ready and shown != now_wanted and now >= next_change)
		{
			next_change = now + wait.between;
			shown = now_wanted;
			if (not discord.send(activity(shown, ++number)))
				leave();
		}
	}
	if (discord.is_open() and shown)
		discord.send(activity(std::nullopt, ++number));
}
}
