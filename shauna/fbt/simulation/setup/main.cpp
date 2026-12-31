#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/menu/update.h"
#include "shauna/fbt/simulation/menu/window.h"
#include "shauna/fbt/simulation/setup/assistant.h"

#include <chrono>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace shauna::fbt::simulation;
using namespace shauna::fbt::simulation::setup;
using clock_type = std::chrono::steady_clock;

namespace
{
std::filesystem::path this_program()
{
#ifdef _WIN32
	std::wstring path(32768, 0);
	path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
	return path;
#else
	return std::filesystem::read_symlink("/proc/self/exe");
#endif
}
}

int main(int argc, char ** argv)
{
	auto how = assistant::first;
	for (int i = 1; i < argc; ++i)
	{
		if (std::string_view(argv[i]) == "--update")
			how = assistant::update;
		else if (std::string_view(argv[i]) == "--uninstall")
			how = assistant::uninstall;
	}
	const auto where = places::of_this_user();
	set_language("auto");
	if (auto file = settings_file(platform::config_directory() / "settings.json"); std::filesystem::exists(file.path()))
	{
		if (const auto known = file.poll())
			set_language(known->language);
	}

	const auto before = installed_version(where);
	if (how == assistant::first and before and not menu::is_newer(SHAUNA_FBT_SIMULATION_VERSION, *before))
		return menu::window::open_program(where.menu(), "") ? 0 : 1;

	try
	{
		const std::string title = std::string(names::display) + " Setup";
		if (menu::window::find(title))
			return 0;
		const auto files = unpack(package());
		const std::string folder = std::string(names::driver) + "/menu/";
		menu::painter paint(assistant::width, assistant::height, menu::window::scale(assistant::width, assistant::height), [&](const std::string & name) {
			const auto it = files.find(folder + name);
			return it == files.end() ? std::string() : it->second;
		});
		menu::window window(title, paint, assistant::is_grip);
		assistant steps(paint, where, how, this_program());
		steps.minimize = [&] { window.minimize(); };
		const auto start = clock_type::now();
		while (window.wait(paint, 16) and not steps.must_close())
		{
			const double time = std::chrono::duration<double>(clock_type::now() - start).count();
			if (paint.frame(time, [&] { steps.draw(time); }))
				window.show(paint);
		}
		window.close();
		if (steps.wants_menu())
			menu::window::open_program(where.menu(), "");
		return 0;
	}
	catch (const std::exception & e)
	{
		menu::window::show_error(names::display, e.what());
		return 1;
	}
}
