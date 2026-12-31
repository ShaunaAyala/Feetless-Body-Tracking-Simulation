#include "shauna/fbt/simulation/core/local_client.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string_view>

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

namespace shauna::fbt::simulation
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

}

local_client local_client::read(const std::filesystem::path & path)
{
	std::ifstream file(path, std::ios::binary);
	const auto text = nlohmann::json::parse(std::string{std::istreambuf_iterator<char>(file), {}}, nullptr, false);
	local_client res;
	if (not text.is_object() or not text.contains("url") or not text["url"].is_string() or not text.contains("key") or not text["key"].is_string())
		return res;
	constexpr std::string_view start = "http://127.0.0.1:";
	const auto url = text["url"].get<std::string>();
	if (url.starts_with(start))
		res.port = uint16_t(std::atoi(url.c_str() + start.size()));
	res.key = text["key"];
	return res;
}

local_client::answer local_client::ask(const std::string & method, const std::string & what, const std::string & body) const
{
	if (not port)
		return {};
	[[maybe_unused]] static const sockets started;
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
	return {std::atoi(text.c_str() + 9), text.substr(end + 4)};
}
}
