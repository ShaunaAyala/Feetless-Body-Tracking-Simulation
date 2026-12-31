#include "shauna/fbt/simulation/space_drag/messenger.h"

#include "shauna/fbt/simulation/core/local_client.h"

#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace shauna::fbt::simulation
{
messenger::messenger(std::filesystem::path connection) :
        connection(std::move(connection)), thread([this](std::stop_token stop) { run(stop); })
{}

void messenger::tell(const buttons_status & now)
{
	{
		std::lock_guard lock(mutex);
		if (now == next)
			return;
		next = now;
		fresh = true;
	}
	wake.notify_all();
}

void messenger::run(std::stop_token stop)
{
	local_client driver;
	while (not stop.stop_requested())
	{
		buttons_status now;
		{
			std::unique_lock lock(mutex);
			wake.wait_for(lock, stop, 250ms, [&] { return fresh; });
			fresh = false;
			now = next;
		}
		if (stop.stop_requested())
			break;
		if (not heard_)
			driver = local_client::read(connection);
		heard_ = driver.ask("POST", "buttons", now.to_text()).status == 200;
		if (not heard_)
		{
			std::unique_lock lock(mutex);
			wake.wait_for(lock, stop, 250ms, [] { return false; });
		}
	}
}
}
