#include "check.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/menu/panel.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <vector>

using namespace shauna::fbt::simulation;
using namespace shauna::fbt::simulation::menu;
namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
fs::path resources;
fs::path pictures;

std::string read(const std::string & name)
{
	std::ifstream file(resources / name, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

struct screen
{
	painter paint;
	std::vector<json> changes;
	int calibrations = 0, pastes = 0, updates = 0, minimized = 0, closed = 0, reports = 0;
	panel menu;
	snapshot now;
	update_state update;
	double time = 0;

	explicit screen(float scale, bool own_window = true) :
	        paint(panel::width, panel::height, scale, read),
	        menu(paint, {
	                            .change = [this](const std::string & text) {
		                            changes.push_back(json::parse(text));
		                            auto merged = json::parse(now.current.to_json());
		                            merged.merge_patch(changes.back());
		                            now.current = settings::parse(merged.dump());
	                            },
	                            .calibrate = [this] { ++calibrations; },
	                            .prepare_vrchat = [this](bool wanted) { now.vrchat_waiting = wanted; },
	                            .save_report = [this] { ++reports; },
	                            .paste_pose = [this] { ++pastes; },
	                            .update = [this] { ++updates; },
	                            .minimize = own_window ? std::function<void()>([this] { ++minimized; }) : nullptr,
	                            .close = own_window ? std::function<void()>([this] { ++closed; }) : nullptr,
	                    })
	{
		now.connected = true;
		now.status.tracked = true;
		now.status.posture = body_posture::standing;
		now.status.height = 1.65;
		now.status.headset = "Meta Quest 3S";
		now.status.controllers = {"Touch", "Touch"};
		now.status.buttons = {.connected = true, .paused = false, .error = {}, .legs = 0, .given = {31, 31}, .pressed = {}};
		now.current.user_height = 1.65;
		now.current.language = "es";
		using enum body_posture;
		for (auto posture: {chair, floor, lying_back, lying_front, lying_side, all_fours})
			now.poses[posture] = {{"SP - Classic", "SP - Cute", "SP - Relax"}, "SP - Classic"};
		now.poses[chair] = {{"SP - Classic", "SP - Cute", "SP - Lady", "SP - Relax", "SP - Side", "SP - Open", "SP - Figure 4", "SP - Lotus", "Mi pose con un nombre larguísimo"}, "SP - Lady"};
	}

	int frames(int count)
	{
		int res = 0;
		for (int i = 0; i < count; ++i)
			res += paint.frame(time += 1. / 60, [&] { menu.draw(now, update, time); });
		return res;
	}
	void click(float x, float y)
	{
		paint.move(x * paint.scale(), y * paint.scale());
		frames(2);
		paint.press(true);
		frames(2);
		paint.press(false);
		frames(12);
	}
	uint32_t at(float x, float y) const
	{
		return paint.pixels()[size_t(y * paint.scale()) * size_t(paint.width()) + size_t(x * paint.scale())];
	}
	void save(const std::string & name)
	{
		if (pictures.empty())
			return;
		std::ofstream file(pictures / (name + ".ppm"), std::ios::binary);
		file << "P6\n"
		     << paint.width() << " " << paint.height() << "\n255\n";
		for (uint32_t i: paint.pixels())
			file.write(reinterpret_cast<const char *>(&i), 3);
	}
};

void draw_pages()
{
	screen s(1.5f);
	s.frames(20);
	CHECK(s.at(10, 10) == 0xfff2c8d6 and s.at(950, 300) == 0xffffffff);
	CHECK(s.frames(10) == 0);
	s.save("1-inicio");
	s.now.status.headset = "Meta Quest 3 / 3S";
	s.now.status.headset_unsure = true;

	const std::pair<panel::page, const char *> pages[]{{panel::poses, "2-poses"}, {panel::body, "3-cuerpo"}, {panel::controllers, "11-mandos"}, {panel::more, "4-mas"}};
	for (const auto & [page, name]: pages)
	{
		s.menu.show(page);
		CHECK(s.frames(20) > 0);
		s.save(name);
	}
	s.paint.move(900, 700);
	s.paint.wheel(-20);
	s.menu.show(panel::body);
	s.frames(3);
	s.paint.wheel(-20);
	s.frames(20);
	s.save("5-cuerpo-abajo");
	s.now.current.space_drag.enabled = true;
	s.now.status.legs = 1;
	s.now.status.buttons.pressed = {0, 4};
	s.menu.show(panel::controllers);
	s.frames(20);
	s.click(400 + 200, 64 + 26 + 60);
	s.save("12-mandos-mundo");
	s.now.status.legs = 0;
	s.now.status.buttons.pressed = {};
	s.now.current.buttons.legs_mode = press_mode::hold;
	s.click(400 + 60, 64 + 26 + 60);
	s.save("15-mandos-mantener");
	std::vector<uint64_t> sums;
	auto sum = [&] {
		s.frames(10);
		uint64_t res = 0;
		for (uint32_t i: s.paint.pixels())
			res = res * 31 + i;
		sums.push_back(res);
	};
	auto & live = s.now.status.buttons;
	sum();
	live.paused = true;
	sum();
	live = {.connected = true, .paused = false, .error = {}, .legs = 0, .given = {}, .pressed = {}};
	sum();
	s.save("16-mandos-sin-botones");
	live.given = {0, 31};
	sum();
	live.given = {31, 27};
	sum();
	live = {};
	sum();
	live.error = "a tu SteamVR le falta IVRSystem_026. Actualízalo en Steam";
	sum();
	s.save("17-mandos-error");
	std::ranges::sort(sums);
	CHECK(std::ranges::adjacent_find(sums) == sums.end());
	live = {.connected = true, .paused = false, .error = {}, .legs = 0, .given = {31, 31}, .pressed = {}};
	s.now.current.buttons.legs_mode = press_mode::toggle;
	s.update = {.step = update_state::available, .version = "0.3.0"};
	s.now.message = "Añadida: Mi pose";
	s.now.messages = 1;
	s.menu.show(panel::more);
	s.frames(20);
	s.save("6-aviso");
	s.now.vrchat = vrchat_options::state::missing;
	s.now.status.headset = "Meta Quest 3S";
	s.now.message.clear();
	s.update = {};
	s.menu.show(panel::home);
	s.frames(20);
	s.save("9-vrchat");
	s.now.vrchat_waiting = true;
	s.now.status.controllers[0].clear();
	s.frames(20);
	s.save("9-vrchat-espera");
	s.now.status.controllers[0] = "Touch";
	s.now.vrchat = vrchat_options::state::ready;
	s.now.current.language = "en";
	s.frames(20);
	s.save("1-home");
	s.menu.show(panel::controllers);
	s.click(400 + 60, 64 + 26 + 60);
	s.save("11-controllers");
	s.now = {};
	s.now.current.language = "en";
	s.menu.show(panel::home);
	s.frames(20);
	s.save("7-cerrado");

	screen inside_steamvr(1.6f, false);
	inside_steamvr.now.current.enabled = false;
	inside_steamvr.frames(20);
	inside_steamvr.save("10-apagado-en-steamvr");
}

void press_buttons()
{
	for (float scale: {1.f, 1.6f})
	{
		screen s(scale, scale == 1);
		s.frames(5);

		for (auto page: {panel::home, panel::body})
		{
			s.menu.show(page);
			s.frames(5);
			s.click(326, 42);
			CHECK((not s.now.current.enabled and s.changes == std::vector{json{{"enabled", false}}}));
			s.click(326, 42);
			CHECK(s.now.current.enabled and s.changes.size() == 2);
			s.changes.clear();
		}
		s.menu.show(panel::home);
		s.frames(5);

		s.click(879, 37);
		CHECK(s.minimized == (scale == 1) and s.closed == 0);
		s.click(913, 37);
		CHECK(s.minimized == (scale == 1) and s.closed == (scale == 1));
		s.menu.show(panel::home);
		s.frames(5);
		CHECK(panel::is_grip(150, 40) and panel::is_grip(600, 5));
		CHECK(not panel::is_grip(326, 42) and not panel::is_grip(879, 37) and not panel::is_grip(913, 37) and not panel::is_grip(500, 40) and not panel::is_grip(180, 630));

		s.click(910, 220);
		CHECK((s.changes == std::vector{json{{"trackers", {{"hip", false}}}}}));
		CHECK(not(s.now.current.trackers & settings::hip) and s.now.current.trackers & settings::feet);
		s.changes.clear();

		s.click(180, 630);
		CHECK(s.calibrations == 0);
		s.frames(60 * 3);
		CHECK(s.calibrations == 1);
		s.now.status.calibrations = 1;
		s.frames(60 * 3);
		CHECK(s.calibrations == 1);

		s.click(400 + 147, 40);
		s.click(400 + 200, 64 + 26 + 200);
		CHECK((s.changes == std::vector{json{{"poses", {{"chair", "SP - Cute"}}}}}));
		s.changes.clear();

		s.click(400 + 245, 40);
		s.paint.move(700 * scale, 192 * scale);
		s.frames(2);
		s.paint.press(true);
		s.frames(2);
		s.paint.move(940 * scale, 192 * scale);
		s.frames(2);
		s.paint.press(false);
		s.frames(2);
		CHECK((not s.changes.empty() and s.changes.back() == json{{"height_cm", 220}}));
		s.changes.clear();

		auto changed = [&](const char * action, const char * buttons) {
			const bool good = s.changes == std::vector{json{{"buttons", {{action, buttons}}}}};
			s.changes.clear();
			return good;
		};
		s.click(400 + 340, 40);
		s.click(530, 224);
		CHECK(changed("legs", "trigger"));
		s.click(462, 320);
		CHECK(s.changes.empty());
		s.click(516, 538);
		CHECK(changed("legs", "trigger + grip"));
		s.click(526, 253);
		CHECK(changed("legs", "trigger + grip + a"));
		s.save("13-mandos-tres");
		s.click(820, 538);
		CHECK(changed("legs", "trigger + stick"));
		s.click(600, 589);
		CHECK(changed("legs_mode", "hold") and s.now.current.buttons.legs_mode == press_mode::hold);
		s.click(600, 589);
		CHECK(s.changes.empty());
		s.click(820, 538);
		CHECK(changed("legs_mode", "toggle"));
		s.click(904, 644);
		CHECK((s.changes == std::vector{json{{"legs_by_hand", false}}}));
		s.changes.clear();
		s.now.current.space_drag.enabled = true;
		s.click(594, 152);
		s.click(465, 538);
		CHECK(changed("drag", "left: stick"));
		s.save("14-mandos-repetido");
		s.click(410 + 280 - 77, 192 + 57);
		CHECK(changed("drag", "left: stick + b"));
		s.click(465, 639);
		CHECK(changed("drag_mode", "toggle"));

		s.menu.show(panel::more);
		s.frames(5);
		s.click(510, 408);
		CHECK(s.reports == 1);

		s.now.current.user_height = 0;
		s.menu.show(panel::home);
		s.frames(5);
		s.click(180, 630);
		CHECK(s.calibrations == 1);
		s.save("8-estatura");

		s.now.vrchat = vrchat_options::state::missing;
		s.menu.show(panel::home);
		s.frames(5);
		s.click(490, 190);
		CHECK(s.now.vrchat_waiting);
		s.click(465, 177);
		CHECK(not s.now.vrchat_waiting);
		s.now.vrchat = vrchat_options::state::ready;

		s.update = {.step = update_state::available, .version = "0.3.0"};
		s.frames(5);
		s.click(870, 642);
		CHECK(s.updates == 1);
		s.update.step = update_state::downloading;
		s.update.part = .4f;
		s.frames(5);
		s.click(870, 642);
		CHECK(s.updates == 1);
	}
}
}

int main(int argc, char ** argv)
{
	if (argc < 2)
		return 2;
	resources = argv[1];
	if (argc > 2)
		pictures = argv[2];
	for (auto code: languages())
	{
		if (not text("menu.tab.home", code).size())
			return 1;
	}
	draw_pages();
	press_buttons();
	return finish();
}
