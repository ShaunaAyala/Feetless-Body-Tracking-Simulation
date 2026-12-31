#pragma once

#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

class udp_listener
{
#ifdef _WIN32
	SOCKET s;
	struct library
	{
		library()
		{
			WSADATA data;
			WSAStartup(MAKEWORD(2, 2), &data);
		}
	} started;
#else
	int s;
#endif
	uint16_t port_ = 0;

public:
	udp_listener()
	{
		s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		sockaddr_in at{};
		at.sin_family = AF_INET;
		at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		bind(s, reinterpret_cast<const sockaddr *>(&at), sizeof(at));
		socklen_t size = sizeof(at);
		getsockname(s, reinterpret_cast<sockaddr *>(&at), &size);
		port_ = ntohs(at.sin_port);
#ifdef _WIN32
		DWORD patience = 60;
#else
		timeval patience{0, 60000};
#endif
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&patience), sizeof(patience));
	}
	~udp_listener()
	{
#ifdef _WIN32
		closesocket(s);
#else
		::close(s);
#endif
	}
	uint16_t port() const
	{
		return port_;
	}
	std::vector<std::string> read()
	{
		std::vector<std::string> res;
		char buffer[256];
		for (int n; (n = int(recv(s, buffer, sizeof(buffer), 0))) >= 0;)
			res.emplace_back(buffer, size_t(n));
		return res;
	}
};
