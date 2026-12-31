#include "shauna/fbt/simulation/space_drag/dragger.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/space_drag/vr_client.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace
{
constexpr int not_wanted = 0;
constexpr int closed = 1;

constexpr auto frame_time = std::chrono::microseconds(11'111);

uint32_t own_id()
{
#ifdef _WIN32
	return GetCurrentProcessId();
#else
	return uint32_t(getpid());
#endif
}

class parent
{
#ifdef _WIN32
	HANDLE process;

public:
	explicit parent(uint32_t id) :
	        process(id ? OpenProcess(SYNCHRONIZE, false, id) : nullptr) {}
	parent(const parent &) = delete;
	~parent()
	{
		if (process)
			CloseHandle(process);
	}
	bool gone() const
	{
		return process and WaitForSingleObject(process, 0) != WAIT_TIMEOUT;
	}
#else
	uint32_t id;

public:
	explicit parent(uint32_t id) :
	        id(id) {}
	bool gone() const
	{
		return id and uint32_t(getppid()) != id;
	}
#endif
};

std::unique_ptr<vr_client> connect(const parent & steamvr)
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
			if (clock_type::now() > limit or steamvr.gone())
			{
				log_warning("drag.connect", std::string(e.what()));
				return nullptr;
			}
		}
		std::this_thread::sleep_for(1s);
	}
}

void say_who_it_is(vr_client & client, const std::filesystem::path & manifest)
{
	try
	{
		auto & applications = client.get<vr::IVRApplications>(vr::IVRApplications_Version);
		const auto path = manifest.u8string();
		if (applications.AddApplicationManifest(std::string(path.begin(), path.end()).c_str(), true) == vr::VRApplicationError_None)
			applications.IdentifyApplication(own_id(), "shauna.fbt.simulation.space_drag");
	}
	catch (const std::exception &)
	{
	}
}

int run(const std::filesystem::path & data, const parent & steamvr)
{
	settings_file file(platform::config_directory() / "settings.json");
	settings current;
	current.space_drag.enabled = true;
	if (auto next = file.poll())
		current = *next;
	set_language(current.language);
	if (not current.wants_space_drag())
		return not_wanted;

	const auto limit = clock_type::now() + 5s;
	while (not platform::hold_single_instance(data / "space-drag.lock"))
	{
		if (clock_type::now() > limit)
			return closed;
		std::this_thread::sleep_for(100ms);
	}

	std::unique_ptr<std::FILE, int (*)(std::FILE *)> log(platform::open_to_write(data / "log-space-drag.txt"), [](std::FILE * f) { return f ? std::fclose(f) : 0; });
	set_log([&](log_level level, std::string_view text) {
		if (not log)
			return;
		std::fprintf(log.get(), "%s%.*s\n", level == log_level::warning ? "! " : "  ", int(text.size()), text.data());
		std::fflush(log.get());
	});

	int res = closed;
	if (const auto client = connect(steamvr))
	{
		try
		{
			const auto resources = platform::own_directory().parent_path().parent_path() / "space_drag";
			say_who_it_is(*client, resources / "space_drag.vrmanifest");
			dragger drag(client->get<vr::IVRSystem>(vr::IVRSystem_Version), client->get<vr::IVRInput>(vr::IVRInput_Version), client->get<vr::IVRChaperoneSetup>(vr::IVRChaperoneSetup_Version), resources / "actions.json");
			log_info("drag.start");

			platform::precise_timers timers;
			auto next_poll = clock_type::now() + 1s;
			auto next_frame = clock_type::now();
			while (current.wants_space_drag() and not steamvr.gone() and drag.update(current.space_drag, std::chrono::nanoseconds(clock_type::now().time_since_epoch()).count()))
			{
				if (clock_type::now() >= next_poll)
				{
					next_poll = clock_type::now() + 1s;
					if (auto next = file.poll())
						current = *next;
				}
				next_frame = std::max(next_frame + frame_time, clock_type::now());
				std::this_thread::sleep_until(next_frame);
			}
			log_info("drag.stop");
			if (not current.wants_space_drag())
				res = not_wanted;
		}
		catch (const std::exception & e)
		{
			log_warning("drag.connect", std::string(e.what()));
		}
	}
	set_log({});
	return res;
}
}

int main(int argc, char ** argv)
{
	std::error_code ec;
	const auto data = platform::data_directory();
	std::filesystem::create_directories(data, ec);
	const parent steamvr(argc > 1 ? uint32_t(std::strtoul(argv[1], nullptr, 10)) : 0);
	return run(data, steamvr);
}
