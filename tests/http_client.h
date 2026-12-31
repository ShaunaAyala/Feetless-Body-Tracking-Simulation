#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

struct http_answer
{
	int status = 0;
	std::string head;
	std::string body;
};

inline std::string send_text(uint16_t port, const std::string & text, size_t each = 1 << 20)
{
	const auto s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_port = htons(port);
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	std::string res;
	if (connect(s, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0)
	{
		for (size_t i = 0; i < text.size(); i += each)
		{
			if (send(s, text.data() + i, int(std::min(each, text.size() - i)), 0) <= 0)
				break;
		}
		char buffer[4096];
		for (int n; (n = int(recv(s, buffer, sizeof(buffer), 0))) > 0;)
			res.append(buffer, size_t(n));
	}
#ifdef _WIN32
	closesocket(s);
#else
	close(s);
#endif
	return res;
}

inline http_answer ask(uint16_t port, const std::string & key, const std::string & method, const std::string & path, const std::string & body = {}, const std::string & host = {}, size_t each = 1 << 20)
{
	const auto text = send_text(port, method + " " + path + " HTTP/1.1\r\nHost: " + (host.empty() ? "127.0.0.1:" + std::to_string(port) : host) + (key.empty() ? "" : "\r\nAuthorization: Bearer " + key) + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body, each);
	http_answer res;
	const auto end = text.find("\r\n\r\n");
	if (end == std::string::npos or text.size() < 12)
		return res;
	res.status = std::atoi(text.c_str() + 9);
	res.head = text.substr(0, end);
	res.body = text.substr(end + 4);
	return res;
}
