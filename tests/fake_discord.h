#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

class fake_discord
{
public:
	struct said
	{
		uint32_t what;
		nlohmann::json content;
	};
	enum class mood
	{
		friendly,
		silent,
		rejects,
	};

private:
	std::filesystem::path path;
	const mood how;
	mutable std::mutex mutex;
	std::vector<said> all;
	std::atomic<int> connections = 0, departures = 0;
	std::atomic<bool> ping_wanted = false;
	std::jthread thread;

	static std::string packet(uint32_t what, const std::string & content)
	{
		std::string res;
		for (uint32_t n: {what, uint32_t(content.size())})
		{
			for (int i = 0; i < 4; ++i)
				res += char(n >> (8 * i) & 0xff);
		}
		return res + content;
	}
	static uint32_t number(const std::string & from, size_t where)
	{
		uint32_t res = 0;
		for (size_t i = 0; i < 4; ++i)
			res |= uint32_t(uint8_t(from[where + i])) << (8 * i);
		return res;
	}

	std::string hear(std::string & received)
	{
		std::string answer;
		while (received.size() >= 8 and received.size() >= 8 + size_t(number(received, 4)))
		{
			said now{number(received, 0), nlohmann::json::parse(received.substr(8, number(received, 4)), nullptr, false)};
			received.erase(0, 8 + size_t(number(received, 4)));
			if (how == mood::rejects)
				answer += packet(2, R"({"code": 4000, "message": "Invalid Client ID"})");
			else if (how == mood::friendly and now.what == 0)
				answer += packet(1, R"({"cmd": "DISPATCH", "evt": "READY", "data": {"v": 1, "user": {"username": "ñandú"}}, "nonce": null})");
			else if (how == mood::friendly and now.what == 1)
				answer += packet(1, nlohmann::json{{"cmd", "SET_ACTIVITY"}, {"evt", nullptr}, {"nonce", now.content.value("nonce", "")}, {"data", now.content["args"]["activity"]}}.dump());
			std::lock_guard lock(mutex);
			all.push_back(std::move(now));
		}
		if (how == mood::friendly and ping_wanted.exchange(false))
			answer += packet(3, R"({"hello": 1})");
		return answer;
	}

#ifdef _WIN32
	void run(std::stop_token stop)
	{
		const HANDLE pipe = CreateNamedPipeW((L"\\\\.\\pipe\\" + path.parent_path().filename().wstring() + L"-discord-ipc-0").c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT, 1, 65536, 65536, 0, nullptr);
		while (not stop.stop_requested())
		{
			if (not ConnectNamedPipe(pipe, nullptr) and GetLastError() != ERROR_PIPE_CONNECTED)
			{
				if (GetLastError() == ERROR_NO_DATA)
					DisconnectNamedPipe(pipe);
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
				continue;
			}
			++connections;
			std::string received;
			for (DWORD ready = 0; not stop.stop_requested() and (PeekNamedPipe(pipe, nullptr, 0, nullptr, &ready, nullptr));)
			{
				std::array<char, 4096> buffer;
				DWORD n = 0;
				if (ready and ReadFile(pipe, buffer.data(), DWORD(buffer.size()), &n, nullptr))
					received.append(buffer.data(), n);
				if (const auto answer = hear(received); not answer.empty())
					WriteFile(pipe, answer.data(), DWORD(answer.size()), &n, nullptr);
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
			}
			++departures;
			FlushFileBuffers(pipe);
			DisconnectNamedPipe(pipe);
		}
		CloseHandle(pipe);
	}
#else
	void run(std::stop_token stop)
	{
		const int server = socket(AF_UNIX, SOCK_STREAM, 0);
		sockaddr_un at{};
		at.sun_family = AF_UNIX;
		path.string().copy(at.sun_path, sizeof(at.sun_path) - 1);
		std::filesystem::remove(path);
		bind(server, reinterpret_cast<const sockaddr *>(&at), sizeof(at));
		listen(server, 1);
		auto arrives = [&](int s) {
			pollfd p{.fd = s, .events = POLLIN, .revents = 0};
			return poll(&p, 1, 5) > 0;
		};
		while (not stop.stop_requested())
		{
			if (not arrives(server))
				continue;
			const int one = accept(server, nullptr, nullptr);
			++connections;
			std::string received;
			while (not stop.stop_requested())
			{
				if (arrives(one))
				{
					std::array<char, 4096> buffer;
					const auto n = recv(one, buffer.data(), buffer.size(), 0);
					if (n <= 0)
						break;
					received.append(buffer.data(), size_t(n));
				}
				if (const auto answer = hear(received); not answer.empty())
					(void)!send(one, answer.data(), answer.size(), MSG_NOSIGNAL);
			}
			++departures;
			close(one);
		}
		close(server);
		std::filesystem::remove(path);
	}
#endif

public:
	explicit fake_discord(const std::filesystem::path & directory, mood how = mood::friendly) :
	        path(directory / "discord-ipc-0"), how(how), thread([this](std::stop_token stop) { run(stop); }) {}

	std::vector<said> heard() const
	{
		std::lock_guard lock(mutex);
		return all;
	}
	std::vector<nlohmann::json> cards() const
	{
		std::vector<nlohmann::json> res;
		for (const auto & i: heard())
		{
			if (i.what == 1 and i.content.value("cmd", "") == "SET_ACTIVITY")
				res.push_back(i.content["args"]["activity"]);
		}
		return res;
	}
	int arrived() const
	{
		return connections;
	}
	int left() const
	{
		return departures;
	}
	void ask()
	{
		ping_wanted = true;
	}
};

template <typename Condition>
bool soon(Condition && condition, std::chrono::milliseconds limit = std::chrono::seconds(5))
{
	const auto end = std::chrono::steady_clock::now() + limit;
	while (not condition())
	{
		if (std::chrono::steady_clock::now() > end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return true;
}
