#include "shauna/fbt/simulation/client/program.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/space_drag/dragger.h"
#include "shauna/fbt/simulation/space_drag/messenger.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <thread>

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace
{
constexpr auto frame_time = std::chrono::microseconds(11'111);

int run(const std::filesystem::path & data, const parent & steamvr)
{
	settings_file file(platform::config_directory() / "settings.json");
	settings current;
	if (auto next = file.poll())
		current = *next;
	set_language(current.language);
	if (not current.wants_buttons())
		return not_wanted;

	const auto limit = clock_type::now() + 5s;
	while (not platform::hold_single_instance(data / "space-drag.lock"))
	{
		if (clock_type::now() > limit)
			return closed;
		std::this_thread::sleep_for(100ms);
	}

	open_log(data / "log-space-drag.txt");
	int res = closed;
	messenger driver(data / "connection.json");
	auto failed = [&](const std::string & why) {
		buttons_status now;
		now.error = why;
		driver.tell(now);
	};
	if (const auto client = connect_to_steamvr(steamvr, "drag.connect", failed))
	{
		try
		{
			const auto resources = driver_directory() / "space_drag";
			say_who_it_is(*client, resources / "space_drag.vrmanifest", "shauna.fbt.simulation.space_drag");
			dragger drag(client->get<vr::IVRSystem>(vr::IVRSystem_Version), client->get<vr::IVRInput>(vr::IVRInput_Version), client->get<vr::IVROverlay>(vr::IVROverlay_Version), client->get<vr::IVRChaperoneSetup>(vr::IVRChaperoneSetup_Version), client->get<vr::IVRApplications>(vr::IVRApplications_Version), client->get<vr::IVRDebug>(vr::IVRDebug_Version), driver, resources / "actions.json");
			log_info("drag.start");

			platform::precise_timers timers;
			auto next_poll = clock_type::now() + 1s;
			auto next_frame = clock_type::now();
			while (current.wants_buttons() and not steamvr.gone() and drag.update(current, std::chrono::nanoseconds(clock_type::now().time_since_epoch()).count()))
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
			if (not current.wants_buttons())
				res = not_wanted;
		}
		catch (const std::exception & e)
		{
			log_warning("drag.connect", std::string(e.what()));
			failed(e.what());
			for (int i = 0; i < 20 and not steamvr.gone(); ++i)
				std::this_thread::sleep_for(50ms);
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
