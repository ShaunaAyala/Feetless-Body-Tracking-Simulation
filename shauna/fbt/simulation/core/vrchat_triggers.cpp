#include "shauna/fbt/simulation/core/vrchat_triggers.h"

#include <utility>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace shauna::fbt::simulation
{
std::string osc_message(std::string_view address, int32_t value)
{
	std::string res(address);
	res.append(4 - res.size() % 4, '\0');
	res.append(",i\0\0", 4);
	for (int shift: {24, 16, 8, 0})
		res += char(uint32_t(value) >> shift & 255);
	return res;
}

struct vrchat_triggers::connection
{
#ifdef _WIN32
	SOCKET s = INVALID_SOCKET;
	connection()
	{
		WSADATA data;
		if (WSAStartup(MAKEWORD(2, 2), &data) == 0)
			s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	}
	~connection()
	{
		if (s != INVALID_SOCKET)
			closesocket(s);
		WSACleanup();
	}
#else
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP);
	~connection()
	{
		if (s >= 0)
			::close(s);
	}
#endif
	uint16_t port = 0;

	void send(const std::string & message)
	{
		sockaddr_in to{};
		to.sin_family = AF_INET;
		to.sin_port = htons(port);
		to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		sendto(s, message.data(), int(message.size()), 0, reinterpret_cast<const sockaddr *>(&to), sizeof(to));
	}
};

vrchat_triggers::vrchat_triggers() :
        out(std::make_unique<connection>())
{}

vrchat_triggers::~vrchat_triggers()
{
	if (pulled)
		send(false);
}

void vrchat_triggers::send(bool pull)
{
	pulled = pull;
	for (const char * address: {"/input/UseLeft", "/input/UseRight"})
		out->send(osc_message(address, pull));
}

bool vrchat_triggers::update(clock::time_point now, bool enabled, uint16_t port)
{
	const auto value = enabled ? triggers.value(now) : std::nullopt;
	if (not value)
	{
		if (pulled)
			send(false);
		return std::exchange(holding, false) and enabled and waiting;
	}
	const bool pull = *value > 0;
	if (not std::exchange(holding, true))
	{
		out->port = port;
		send(false);
	}
	if (pull != pulled)
		send(pull);
	return false;
}
}
