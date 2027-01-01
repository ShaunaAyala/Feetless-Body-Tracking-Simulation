#include "shauna/fbt/simulation/client/program.h"
#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/menu/dashboard.h"
#include "shauna/fbt/simulation/menu/files.h"
#include "shauna/fbt/simulation/menu/panel.h"
#include "shauna/fbt/simulation/menu/update.h"
#include "shauna/fbt/simulation/menu/window.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace
{
int in_window(const std::filesystem::path & data, const std::filesystem::path & resources)
{
	open_log(data / "log-menu.txt");
	if (menu::window::find(names::display))
		return 0;
	menu::link driver(platform::config_directory(), data);
	menu::painter paint(menu::panel::width, menu::panel::height, menu::window::scale(menu::panel::width, menu::panel::height), menu::files_in(resources));
	menu::window window(names::display, paint, menu::panel::is_grip);
	bool closing = false;
	menu::updater updates;
	std::string own_message;
	int own_messages = 0;

	menu::panel panel(paint, {
	                                 .change = [&](const std::string & json) { driver.change(json); },
	                                 .calibrate = [&] { driver.calibrate(); },
	                                 .prepare_vrchat = [&](bool wanted) { driver.prepare_vrchat(wanted); },
	                                 .save_report = [&] {
		                                 if (const auto path = driver.save_report(); not path.empty())
			                                 platform::show_in_folder(path);
	                                 },
	                                 .paste_pose = [&] {
		                                 auto copied = window.copied();
		                                 const auto first = copied.find_first_not_of(" \t\r\n");
		                                 if (custom_pose::has_code(copied) or (first != std::string::npos and copied[first] == '{'))
			                                 driver.add_poses(std::move(copied));
		                                 else
		                                 {
			                                 own_message = text("menu.poses.nothing");
			                                 ++own_messages;
		                                 }
	                                 },
	                                 .copy = [&](const std::string & value) { window.copy(value); },
	                                 .open_page = [](const std::string & url) { menu::window::open_page(url); },
	                                 .update = [&] { updates.start(); },
	                                 .minimize = [&] { window.minimize(); },
	                                 .close = [&] { closing = true; },
	                         });
	const auto start = clock_type::now();
	if (driver.get().current.check_updates)
		updates.look();
	int seen = 0;
	while (window.wait(paint, 16) and not closing and not updates.must_close())
	{
		auto now = driver.get();
		if (now.messages != seen)
		{
			seen = now.messages;
			own_message.clear();
		}
		else if (not own_message.empty())
		{
			now.message = own_message;
			now.failed = true;
		}
		now.messages += own_messages;
		const double time = std::chrono::duration<double>(clock_type::now() - start).count();
		if (paint.frame(time, [&] { panel.draw(now, updates.get(), time); }))
			window.show(paint);
	}
	return 0;
}

int in_steamvr(uint32_t driver_id, const std::filesystem::path & data, const std::filesystem::path & resources)
{
	settings_file file(platform::config_directory() / "settings.json");
	if (const auto first = file.poll())
	{
		set_language(first->language);
		if (not first->steamvr_menu)
			return not_wanted;
	}
	const parent steamvr(driver_id);
	const auto limit = clock_type::now() + 5s;
	while (not platform::hold_single_instance(data / "menu-steamvr.lock"))
	{
		if (clock_type::now() > limit)
			return closed;
		std::this_thread::sleep_for(100ms);
	}
	open_log(data / "log-menu-steamvr.txt");
	const auto client = connect_to_steamvr(steamvr, "menu.connect");
	if (not client)
		return closed;
	say_who_it_is(*client, resources / "menu.vrmanifest", "shauna.fbt.simulation.menu");
	menu::link driver(platform::config_directory(), data);
	return menu::run_dashboard(*client, driver, steamvr, resources);
}
}

int main(int argc, char ** argv)
{
	std::error_code ec;
	const auto data = platform::data_directory();
	std::filesystem::create_directories(data, ec);
	const auto resources = driver_directory() / "menu";
	try
	{
		if (const auto id = argc > 1 ? uint32_t(std::strtoul(argv[1], nullptr, 10)) : 0)
			return in_steamvr(id, data, resources);
		return in_window(data, resources);
	}
	catch (const std::exception & e)
	{
		log_warning("menu.connect", std::string(e.what()));
		if (argc < 2)
			menu::window::show_error(names::display, e.what());
		return closed;
	}
}
