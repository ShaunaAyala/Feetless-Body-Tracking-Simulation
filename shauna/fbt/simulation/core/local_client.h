#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace shauna::fbt::simulation
{
struct local_client
{
	struct answer
	{
		int status = 0;
		std::string body;
	};

	uint16_t port = 0;
	std::string key;

	static local_client read(const std::filesystem::path &);

	answer ask(const std::string & method, const std::string & what, const std::string & body = {}) const;
};
}
