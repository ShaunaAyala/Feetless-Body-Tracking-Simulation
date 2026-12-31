#include "shauna/fbt/simulation/client/program.h"

#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace shauna::fbt::simulation
{
#ifdef _WIN32
parent::parent(uint32_t id) :
        process(id ? OpenProcess(SYNCHRONIZE, false, id) : nullptr) {}
parent::~parent()
{
	if (process)
		CloseHandle(process);
}
bool parent::gone() const
{
	return process and WaitForSingleObject(process, 0) != WAIT_TIMEOUT;
}
#else
parent::parent(uint32_t id) :
        id(id) {}
parent::~parent() = default;
bool parent::gone() const
{
	return id and uint32_t(getppid()) != id;
}
#endif

std::unique_ptr<vr_client> connect_to_steamvr(const parent & steamvr, const char * log_key, const std::function<void(const std::string &)> & failed)
{
	const auto limit = clock_type::now() + 30s;
	while (true)
	{
		try
		{
			return std::make_unique<vr_client>(vr::VRApplication_Overlay);
		}
		catch (const std::exception & e)
		{
			if (failed)
				failed(e.what());
			if (clock_type::now() > limit or steamvr.gone())
			{
				log_warning(log_key, std::string(e.what()));
				return nullptr;
			}
		}
		std::this_thread::sleep_for(1s);
	}
}

void say_who_it_is(vr_client & client, const std::filesystem::path & manifest, const char * application_key)
{
#ifdef _WIN32
	const uint32_t own_id = GetCurrentProcessId();
#else
	const uint32_t own_id = uint32_t(getpid());
#endif
	try
	{
		auto & applications = client.get<vr::IVRApplications>(vr::IVRApplications_Version);
		const auto path = manifest.u8string();
		if (applications.AddApplicationManifest(std::string(path.begin(), path.end()).c_str(), true) == vr::VRApplicationError_None)
			applications.IdentifyApplication(own_id, application_key);
	}
	catch (const std::exception &)
	{
	}
}

void open_log(const std::filesystem::path & path)
{
	std::shared_ptr<std::FILE> file(platform::open_to_write(path), [](std::FILE * f) { return f ? std::fclose(f) : 0; });
	set_log([file](log_level level, std::string_view text) {
		if (not file)
			return;
		const auto now = platform::local_time(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
		std::fprintf(file.get(), "%02d:%02d:%02d %s%.*s\n", now.tm_hour, now.tm_min, now.tm_sec, level == log_level::warning ? "! " : "  ", int(text.size()), text.data());
		std::fflush(file.get());
	});
}

std::filesystem::path driver_directory()
{
	return platform::own_directory().parent_path().parent_path();
}
}
