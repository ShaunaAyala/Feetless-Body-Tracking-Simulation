#include "shauna/fbt/simulation/setup/assistant.h"

#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <cmath>

namespace shauna::fbt::simulation::setup
{
namespace colors = menu::colors;

assistant::assistant(menu::painter & paint, places where, mode how, std::filesystem::path this_program) :
        paint(paint), where(std::move(where)), how(how), this_program(std::move(this_program)), before(installed_version(this->where)), now(how == uninstall ? ask_removal : how == update ? waiting : welcome)
{
}

void assistant::begin()
{
	now = working;
	part = 0;
	worker = std::jthread([this] {
		try
		{
			if (how == uninstall)
				setup::uninstall(where);
			else
				install(where, package(), this_program, [this](float value) { part = value; });
			now = how == uninstall ? removed : done;
		}
		catch (const std::exception & e)
		{
			{
				std::lock_guard lock(mutex);
				reason = e.what();
			}
			now = failed;
		}
	});
}

void assistant::draw(double time)
{
	const step here = now;
	if (here == waiting and time >= next_look)
	{
		next_look = time + .5;
		if (not in_use())
			begin();
	}
	if (here == done and how == update)
		open_menu = finished = true;

	ImGui::SetNextWindowPos({0, 0});
	ImGui::SetNextWindowSize({float(paint.width()), float(paint.height())});
	ImGui::PushStyleColor(ImGuiCol_WindowBg, colors::paper);
	ImGui::Begin("setup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	menu::widgets w(paint);
	constexpr float left = 350, x = left + 36, room = width - left - 72;
	w.box(0, 0, left, height, colors::ground);
	w.picture("icon.png", 24, 22, 40, 40);
	w.write(76, 21, 260, names::display, 17, colors::ink, true);
	w.write(76, 43, 260, "Feetless Body Tracking Simulation", 13, colors::ink);
	w.picture(here == done ? "poses/floor-hug.png" : here == removed or here == failed ? "poses/floor-relax.png" : "poses/chair-lady.png", 0, 130, left, 330, here == waiting or here == working ? .75f : 1);

	std::string title, about, small;
	switch (here)
	{
		case welcome:
			title = before ? format_text("setup.update", std::string(SHAUNA_FBT_SIMULATION_VERSION)) : text("setup.welcome");
			about = before ? format_text("setup.update.about", *before) : text("setup.welcome.about");
			break;
		case waiting:
			title = text("setup.close");
			about = text("setup.close.about");
			break;
		case working:
			title = text(how == uninstall ? "setup.removing" : "setup.working");
			break;
		case done:
			title = text("setup.done");
			about = text("setup.done.about");
			small = text("setup.done.blocked");
			break;
		case failed: {
			title = text("setup.failed");
			std::lock_guard lock(mutex);
			about = reason;
			break;
		}
		case ask_removal:
			title = text("setup.remove");
			about = format_text("setup.remove.about", platform::to_show(platform::config_directory()));
			break;
		case removed:
			title = text("setup.removed");
			about = text("setup.removed.about");
			break;
	}
	float y = 120;
	y += w.write(x, y, room, title, 30, colors::ink, true) + 14;
	if (not about.empty())
		y += w.write(x, y, room, about, 16, colors::soft) + 14;
	if (not small.empty())
		w.write(x, y, room, small, 14, colors::soft);
	if (here == working)
		w.progress(x, y + 6, room, how == uninstall ? 1 : float(part));

	constexpr float sign = 34;
	if (minimize and w.button("minimize", width - 20 - 2 * sign, 20, sign, menu::sign::minimize))
		minimize();
	if (here != working and w.button("close", width - 20 - sign, 20, sign, menu::sign::close))
		finished = true;

	const float bottom = height - 78;
	float right = width - 36;
	auto button = [&](const char * id, const char * label, menu::look style) {
		const float size = std::ceil(w.measure(text(label), 16, true)) + 44;
		right -= size;
		const bool res = w.button(id, right, bottom, size, 48, text(label), style);
		right -= 8;
		return res;
	};
	auto start = [&] {
		if (in_use())
			now = waiting;
		else
			begin();
	};
	switch (here)
	{
		case welcome:
			if (button("yes", before ? "menu.update.yes" : "setup.install", menu::look::main))
				start();
			if (button("no", "setup.cancel", menu::look::quiet))
				finished = true;
			break;
		case waiting:
			if (button("no", "setup.cancel", menu::look::quiet))
				finished = true;
			break;
		case working:
			break;
		case done:
			if (button("yes", "setup.open", menu::look::main))
				open_menu = finished = true;
			if (button("no", "setup.exit", menu::look::quiet))
				finished = true;
			break;
		case failed:
			if (button("yes", "setup.again", menu::look::main))
				start();
			if (button("no", "setup.exit", menu::look::quiet))
				finished = true;
			break;
		case ask_removal:
			if (button("yes", "setup.remove.yes", menu::look::main))
				start();
			if (button("no", "setup.cancel", menu::look::quiet))
				finished = true;
			break;
		case removed:
			if (button("yes", "setup.exit", menu::look::main))
				finished = true;
			break;
	}
	ImGui::End();
	ImGui::PopStyleColor();
}
}
