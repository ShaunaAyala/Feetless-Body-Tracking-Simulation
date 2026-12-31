#include "shauna/fbt/simulation/core/local_server.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
using namespace shauna::fbt::simulation;
using clock_type = std::chrono::steady_clock;
using namespace std::chrono_literals;

#ifdef _WIN32
using socket_type = SOCKET;
constexpr socket_type no_socket = INVALID_SOCKET;
constexpr int send_flags = 0;
void close_socket(socket_type s)
{
	closesocket(s);
}
bool no_wait(socket_type s)
{
	u_long yes = 1;
	return ioctlsocket(s, FIONBIO, &yes) == 0;
}
bool would_wait()
{
	return WSAGetLastError() == WSAEWOULDBLOCK;
}
int wait_for(std::vector<pollfd> & list, int ms)
{
	return WSAPoll(list.data(), ULONG(list.size()), ms);
}
struct library
{
	library()
	{
		WSADATA data;
		if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
			throw std::runtime_error("WSAStartup");
	}
	~library()
	{
		WSACleanup();
	}
};
#else
using socket_type = int;
constexpr socket_type no_socket = -1;
#ifdef MSG_NOSIGNAL
constexpr int send_flags = MSG_NOSIGNAL;
#else
constexpr int send_flags = 0;
#endif
void close_socket(socket_type s)
{
	close(s);
}
bool no_wait(socket_type s)
{
	return fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK) == 0 and fcntl(s, F_SETFD, FD_CLOEXEC) == 0;
}
bool would_wait()
{
	return errno == EAGAIN or errno == EWOULDBLOCK or errno == EINTR;
}
int wait_for(std::vector<pollfd> & list, int ms)
{
	return poll(list.data(), nfds_t(list.size()), ms);
}
struct library
{};
#endif

const char * reason(int status)
{
	switch (status)
	{
		case 200:
			return "OK";
		case 204:
			return "No Content";
		case 400:
			return "Bad Request";
		case 401:
			return "Unauthorized";
		case 403:
			return "Forbidden";
		case 404:
			return "Not Found";
		case 405:
			return "Method Not Allowed";
		case 409:
			return "Conflict";
		case 413:
			return "Content Too Large";
		default:
			return "Error";
	}
}

struct client
{
	socket_type socket;
	clock_type::time_point limit;
	std::string in;
	std::string out;
	size_t sent = 0;
};

struct parsed
{
	http_request request;
	int error = 0;
};
std::optional<parsed> parse(const std::string & text)
{
	const size_t end = text.find("\r\n\r\n");
	if (end == std::string::npos)
		return text.size() > local_server::max_header ? std::optional<parsed>{{.request = {}, .error = 413}} : std::nullopt;

	parsed res;
	auto & r = res.request;
	const std::string_view head = std::string_view(text).substr(0, end);
	const std::string_view first = head.substr(0, head.find("\r\n"));
	const size_t a = first.find(' '), b = first.rfind(' ');
	if (a == std::string_view::npos or a == b or not first.substr(b + 1).starts_with("HTTP/1."))
		return parsed{.request = {}, .error = 400};
	r.method = first.substr(0, a);
	r.path = first.substr(a + 1, b - a - 1);

	for (size_t at = first.size(); at < head.size();)
	{
		at += 2;
		const std::string_view line = head.substr(at, head.find("\r\n", at) - at);
		at += line.size();
		const size_t colon = line.find(':');
		if (colon == std::string_view::npos)
			return parsed{.request = {}, .error = 400};
		std::string name(line.substr(0, colon));
		std::ranges::transform(name, name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		std::string_view value = line.substr(colon + 1);
		while (not value.empty() and (value.front() == ' ' or value.front() == '\t'))
			value.remove_prefix(1);
		while (not value.empty() and (value.back() == ' ' or value.back() == '\t'))
			value.remove_suffix(1);
		if (not r.headers.emplace(std::move(name), value).second)
			return parsed{.request = {}, .error = 400};
	}
	if (r.headers.contains("transfer-encoding"))
		return parsed{.request = {}, .error = 400};

	size_t length = 0;
	if (const auto it = r.headers.find("content-length"); it != r.headers.end())
	{
		const auto & value = it->second;
		const auto [last, code] = std::from_chars(value.data(), value.data() + value.size(), length);
		if (code != std::errc() or last != value.data() + value.size())
			return parsed{.request = {}, .error = 400};
	}
	if (length > local_server::max_body)
		return parsed{.request = {}, .error = 413};
	if (text.size() - end - 4 < length)
		return std::nullopt;
	r.body = text.substr(end + 4, length);
	return res;
}

std::string to_text(const http_response & response)
{
	return "HTTP/1.1 " + std::to_string(response.status) + " " + reason(response.status) +
	       "\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(response.body.size()) +
	       "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close"
	       "\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: authorization, content-type"
	       "\r\nAccess-Control-Allow-Methods: GET, PATCH, POST\r\nAccess-Control-Allow-Private-Network: true\r\n\r\n" +
	       response.body;
}
}

namespace shauna::fbt::simulation
{
struct local_server::impl
{
	[[no_unique_address]] library sockets;
	std::function<http_response(const http_request &)> answer;
	socket_type listener = no_socket;
	uint16_t port = 0;
	std::vector<client> clients;
	std::jthread thread;

	~impl()
	{
		if (thread.joinable())
		{
			thread.request_stop();
			thread.join();
		}
		for (const auto & i: clients)
			close_socket(i.socket);
		if (listener != no_socket)
			close_socket(listener);
	}

	void listen_here()
	{
		listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		socklen_t size = sizeof(address);
		if (listener == no_socket or not no_wait(listener) or
		    bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 or
		    listen(listener, 16) != 0 or
		    getsockname(listener, reinterpret_cast<sockaddr *>(&address), &size) != 0)
			throw std::runtime_error("127.0.0.1");
		port = ntohs(address.sin_port);
	}

	bool read(client & c)
	{
		char buffer[8192];
		const auto count = recv(c.socket, buffer, sizeof(buffer), 0);
		if (count < 0)
			return would_wait();
		if (count == 0)
			return false;
		c.in.append(buffer, size_t(count));
		if (const auto p = parse(c.in))
		{
			http_response response{.status = p->error, .body = "{}"};
			if (not p->error)
			{
				try
				{
					response = answer(p->request);
				}
				catch (const std::exception &)
				{
					response = {.status = 500, .body = "{}"};
				}
			}
			c.out = to_text(response);
		}
		return true;
	}

	bool write_some(client & c)
	{
		const auto count = send(c.socket, c.out.data() + c.sent, int(c.out.size() - c.sent), send_flags);
		if (count < 0)
			return would_wait();
		c.sent += size_t(count);
		if (c.sent < c.out.size())
			return true;
#ifdef _WIN32
		shutdown(c.socket, SD_SEND);
#else
		shutdown(c.socket, SHUT_WR);
#endif
		return false;
	}

	void run(std::stop_token stop)
	{
		std::vector<pollfd> list;
		while (not stop.stop_requested())
		{
			list.clear();
			list.push_back({.fd = listener, .events = POLLIN, .revents = 0});
			for (const auto & i: clients)
				list.push_back({.fd = i.socket, .events = short(i.out.empty() ? POLLIN : POLLOUT), .revents = 0});
			if (wait_for(list, 100) < 0)
			{
				std::this_thread::sleep_for(10ms);
				continue;
			}
			const auto now = clock_type::now();
			for (size_t i = clients.size(); i-- > 0;)
			{
				auto & c = clients[i];
				bool keep = now < c.limit;
				if (keep and list[i + 1].revents)
					keep = c.out.empty() ? read(c) : write_some(c);
				if (keep)
					continue;
				close_socket(c.socket);
				clients.erase(clients.begin() + ptrdiff_t(i));
			}
			if (not(list[0].revents & POLLIN))
				continue;
			const socket_type s = accept(listener, nullptr, nullptr);
			if (s == no_socket)
				continue;
			if (clients.size() < 16 and no_wait(s))
				clients.push_back({.socket = s, .limit = now + 5s, .in = {}, .out = {}});
			else
				close_socket(s);
		}
	}
};

local_server::local_server(std::function<http_response(const http_request &)> answer) :
        self(std::make_unique<impl>())
{
	self->answer = std::move(answer);
	self->listen_here();
	self->thread = std::jthread([i = self.get()](std::stop_token stop) { i->run(stop); });
}

local_server::~local_server() = default;

uint16_t local_server::port() const
{
	return self->port;
}
}
