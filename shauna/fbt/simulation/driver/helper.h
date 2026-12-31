#pragma once

#include <chrono>
#include <filesystem>
#include <string>

namespace shauna::fbt::simulation
{
class helper
{
	using clock = std::chrono::steady_clock;

	std::filesystem::path path;
	std::string name;
#ifdef _WIN32
	void * process = nullptr;
#else
	int process = 0;
#endif
	clock::time_point next_start{};
	std::chrono::seconds delay{5};
	bool missing = false;
	bool obeyed = false;

	bool running();
	bool start();

public:
	helper(std::filesystem::path path, std::string name) :
	        path(std::move(path)), name(std::move(name)) {}
	helper(const helper &) = delete;
	~helper();

	void keep(bool wanted);
};
}
