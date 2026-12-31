#pragma once

#include "shauna/fbt/simulation/client/vr_client.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace shauna::fbt::simulation
{
inline constexpr int not_wanted = 0;
inline constexpr int closed = 1;

class parent
{
#ifdef _WIN32
	void * process;
#else
	uint32_t id;
#endif

public:
	explicit parent(uint32_t id);
	parent(const parent &) = delete;
	~parent();
	bool gone() const;
};

std::unique_ptr<vr_client> connect_to_steamvr(const parent &, const char * log_key, const std::function<void(const std::string &)> & failed = {});

void say_who_it_is(vr_client &, const std::filesystem::path & manifest, const char * application_key);

void open_log(const std::filesystem::path &);

std::filesystem::path driver_directory();
}
