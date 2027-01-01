#include "check.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/report.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/text.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <random>
#include <regex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace shauna::fbt::simulation;
namespace fs = std::filesystem;

namespace
{
std::vector<std::string> fields(const std::string & text)
{
	static const std::regex field(R"(\{\{|\}\}|\{[^{}]*\})");
	std::vector<std::string> res;
	for (std::sregex_iterator i(text.begin(), text.end(), field), end; i != end; ++i)
		res.push_back(i->str());
	return res;
}

std::map<std::string, std::string> read_locale(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return nlohmann::json::parse(file).get<std::map<std::string, std::string>>();
}

void test_languages(const fs::path & locales)
{
	const auto english = read_locale(locales / "en.json");
	std::set<std::string> files;
	for (const auto & entry: fs::directory_iterator(locales))
	{
		const auto code = entry.path().stem().string();
		files.insert(code);
		const auto texts = read_locale(entry.path());
		for (const auto & [key, value]: english)
		{
			if (not texts.contains(key))
			{
				++failures;
				std::printf("FALLO: a %s le falta «%s»\n", code.c_str(), key.c_str());
			}
			else if (fields(texts.at(key)) != fields(value))
			{
				++failures;
				std::printf("FALLO: en %s, los huecos de «%s» no son los del inglés\n", code.c_str(), key.c_str());
			}
			CHECK(text(key, code) == texts.at(key));
		}
		for (const auto & [key, _]: texts)
		{
			if (not english.contains(key))
			{
				++failures;
				std::printf("FALLO: a %s le sobra «%s»\n", code.c_str(), key.c_str());
			}
		}
	}
	const auto included = languages();
	CHECK(files == std::set<std::string>(included.begin(), included.end()));
	CHECK(files.contains("en") and files.contains("es"));

	for (const auto & [code, expected]: {std::pair{"es", "es"}, {"es-MX", "es"}, {"es_ES.UTF-8", "es"}, {"en_US", "en"}, {"xx", "en"}, {"", "en"}})
	{
		set_language(code);
		CHECK(language() == expected);
	}
}

void test_example()
{
	for (const auto code: languages())
	{
		set_language(code);
		const auto example = settings::example();
		auto read = settings::parse(example);
		CHECK(read.poses.size() == 6);
		read.poses.clear();
		CHECK(read == settings{});
		CHECK(settings::parse("\xEF\xBB\xBF" + example).poses.size() == 6);
	}
}

std::string error(std::string_view json)
{
	try
	{
		settings::parse(json);
		return {};
	}
	catch (const std::exception & e)
	{
		return e.what();
	}
}

void test_values()
{
	set_language("es");
	const auto s = settings::parse(R"({
		// Like the example
		"height_cm": 165, "posture": "lying_side", "poses": { "chair": "Lotus" }, "hip_motion": 80, "body_smoothing": 30, "leg_smoothing": 70, "twerk": true, "leg_stretch": 20,
		"push_body": false, "detect_all_fours": false, "detect_lying_front": false, "tpose_calibration": false, "floor_cm": -12.5,
		"trackers": { "chest": false, "elbows": false }, "record_movements": true, "enabled": false, "space_drag": { "enabled": true, "speed": 9000, "vertical": false }, "language": "en",
		"advanced": { "rate_hz": 120, "prediction_ms": 35, "feet_reach": 200,
			"grip": { "left": { "position": [0.01, 0.02, 0.03], "rotation": [1, 2, 3] }, "right": null } }
	})");
	CHECK(std::abs(s.user_height - 1.65f) < 1e-5);
	CHECK(s.posture == body_posture::lying_side);
	CHECK(s.poses.at(body_posture::chair) == "Lotus");
	CHECK(std::abs(s.hip_motion - 0.8f) < 1e-5 and std::abs(s.leg_stretch - 0.2f) < 1e-5 and std::abs(s.feet_reach - 2) < 1e-5);
	CHECK(std::abs(s.body_smoothing - 0.3f) < 1e-5 and std::abs(s.leg_smoothing - 0.7f) < 1e-5);
	CHECK(s.twerk and s.record and not s.push_body and not s.detect_all_fours and not s.detect_lying_front and not s.tpose_calibration and not s.enabled);
	CHECK(s.floor and std::abs(*s.floor + 0.125f) < 1e-5);
	CHECK(s.trackers == (settings::hip | settings::knees | settings::feet));
	CHECK(s.rate == 120 and s.prediction == 35);
	CHECK(s.grip[0] and s.grip[0]->position[2] == 0.03f and s.grip[0]->rotation[1] == 2 and not s.grip[1]);
	CHECK(s.language == "en");
	CHECK((s.space_drag == settings::drag{.enabled = true, .speed = 5, .vertical = false}));
	CHECK(not settings{}.wants_space_drag());
	CHECK(settings{}.bed_raise() == 0 and settings{}.bed.height == 0.5f);
	CHECK(settings::parse(R"({"bed": {"height_cm": 70}})").bed_raise() == 0);
	CHECK(std::abs(settings::parse(R"({"bed": {"enabled": true, "height_cm": 70}})").bed_raise() - 0.7f) < 1e-5);
	CHECK(settings::parse(R"({"bed": {"enabled": true, "height_cm": 900}})").bed_raise() == 1.5f);
	CHECK(settings::parse(R"({"enabled": false, "bed": {"enabled": true}})").bed_raise() == 0);
	CHECK(settings::parse(R"({"legs_by_hand": false, "bed": {"enabled": true}})").wants_buttons() and not settings::parse(R"({"legs_by_hand": false})").wants_buttons());
	CHECK(settings::parse(R"({"space_drag": {"enabled": true}})").wants_space_drag());
	CHECK(not settings::parse(R"({"enabled": false, "space_drag": {"enabled": true}})").wants_space_drag());

	CHECK(settings::parse("{}") == settings{});
	CHECK(settings::parse(R"({"hip_motion": 9999})").hip_motion == 3);
	CHECK(settings{}.body_smoothing == 0 and settings{}.leg_smoothing == 0.5f);
	CHECK(settings::parse(R"({"body_smoothing": 9999})").body_smoothing == 1 and settings::parse(R"({"leg_smoothing": -5})").leg_smoothing == 0);
	CHECK(std::abs(settings::parse(R"({"height_cm": 20})").user_height - 1.2f) < 1e-5);
	CHECK(settings::parse(R"({"advanced": {"rate_hz": 0}})").rate == 30);

	CHECK(error(R"({"twerk": "yes"})").find("twerk") != std::string::npos);
	CHECK(error(R"({"height_cm": "165"})").find("height_cm") != std::string::npos);
	CHECK(error(R"({"posture": "flying"})").find("flying") != std::string::npos);
	CHECK(error(R"({"trackers": true})").find("trackers") != std::string::npos);
	CHECK(error(R"({"advanced": {"grip": {"left": {"position": [1, 2]}}}})").find("position") != std::string::npos);
	CHECK(not error("[]").empty());
	CHECK(not error("{").empty());
	CHECK(not error("").empty());
}

void test_buttons()
{
	using enum buttons;
	auto parse = [](const char * text) { return combination::parse(text); };
	CHECK((parse("trigger + stick") == combination{.held = trigger | stick, .hand = {}}));
	CHECK((parse(" Right:GRIP+x + y") == combination{.held = grip | button_a | button_b, .hand = 1}));
	for (const char * wrong: {"", "+", "stick +", "stick + stick", "wheel", "right:", "up: stick", ": stick"})
		CHECK(not parse(wrong));
	for (int i = 1; i < 32; ++i)
	{
		for (std::optional<int> hand: {std::optional<int>(), std::optional(0), std::optional(1)})
			CHECK((parse(combination{.held = uint8_t(i), .hand = hand}.to_text().c_str()) == combination{.held = uint8_t(i), .hand = hand}));
	}
	CHECK((not combination{}.in(31) and combination{.held = trigger | stick, .hand = {}}.in(trigger | stick | grip)));

	const auto s = settings::parse(R"({"buttons": {"legs": "grip+b", "drag": "left: grip"}})");
	CHECK(s.buttons.legs.held == (grip | button_b) and s.buttons.drag.hand == 0 and s.buttons.drag_back == settings{}.buttons.drag_back);
	CHECK(error(R"({"buttons": {"legs": "right: grip"}})").find("legs") != std::string::npos);
	CHECK(error(R"({"buttons": {"drag": "grip"}})").find("drag") != std::string::npos);
	CHECK(settings{}.legs_by_hand and not settings{}.hands_with_legs and settings{}.wants_buttons() and not settings::parse(R"({"legs_by_hand": false})").wants_buttons() and not settings::parse(R"({"legs_by_hand": true, "enabled": false})").wants_buttons());

	{
		settings off;
		off.legs_by_hand = false;
		off.user_height = 1.7f;
		const auto now = off.to_text();
		CHECK(not settings::parse(now).legs_by_hand and not settings::parse(off.to_json()).legs_by_hand);
		auto before = now;
		before.erase(before.find("\t\"format\""), before.find('\n', before.find("\t\"format\"")) - before.find("\t\"format\"") + 1);
		CHECK(before.find("\"format\"") == std::string::npos and settings::parse(before).legs_by_hand and settings::parse(before).user_height == 1.7f);

		const auto file = fs::temp_directory_path() / "shauna-fbt-simulation-old-settings.json";
		std::ofstream(file, std::ios::binary) << before;
		CHECK(change_settings(file, R"({"twerk": true})").legs_by_hand);
		CHECK(not change_settings(file, R"({"legs_by_hand": false})").legs_by_hand);
		CHECK(not change_settings(file, R"({"twerk": false})").legs_by_hand);
		std::ofstream(file, std::ios::binary | std::ios::trunc) << before;
		CHECK(not change_settings(file, R"({"legs_by_hand": false})").legs_by_hand and not settings_file(file).poll()->legs_by_hand);
		fs::remove(file);
	}

	const auto simple = settings::parse(R"({"simple_mode": {"enabled": true, "games": "roblox"}, "legs_by_hand": false})");
	CHECK(simple.simple_mode.games == simple_games::roblox and simple.wants_buttons() and settings::parse(simple.to_json()) == simple);
	CHECK(simple.simple_in("RobloxPlayerBeta.exe") and not simple.simple_in("javaw.exe") and not simple.simple_in("VRChat.exe"));
	CHECK(not settings{}.simple_mode.enabled and settings{}.simple_mode.games == simple_games::both and not settings{}.simple_in("RobloxPlayerBeta.exe"));
	CHECK(not settings::parse(R"({"enabled": false, "simple_mode": {"enabled": true}})").simple_in("RobloxPlayerBeta.exe"));
	CHECK(error(R"({"simple_mode": {"games": "all"}})").find("games") != std::string::npos);

	leg_buttons legs;
	const std::array none{false, false}, both{true, true}, left{true, false};
	CHECK(legs.update(both, both, true) == 0);
	CHECK(legs.update(none, both, true) == 0);
	CHECK(legs.update(left, both, true) == 1 and legs.active() == 1 and legs.used(0) and not legs.used(1));
	CHECK(legs.update(left, both, true) == 0 and legs.update(none, both, true) == 0 and legs.active() == 1 and not legs.used(0));
	CHECK(legs.update(both, both, true) == 3 and legs.active() == 2);
	CHECK(legs.update(none, both, true) == 0);
	CHECK(legs.update(both, left, true) == 1 and legs.active() == 3);
	CHECK(legs.update(both, both, true) == 0);
	CHECK(legs.update(none, both, false) == 3 and legs.active() == 0);

	using enum press_mode;
	CHECK(legs.update(left, both, true, hold) == 1 and legs.active() == 1);
	CHECK(legs.update(left, both, true, hold) == 0 and legs.active() == 1);
	CHECK(legs.update(both, both, true, hold) == 2 and legs.active() == 3);
	CHECK(legs.update(left, both, true, hold) == 2 and legs.active() == 1);
	CHECK(legs.update(none, both, true, hold) == 1 and legs.active() == 0);
	CHECK(legs.update(left, none, true, hold) == 0 and legs.update(left, both, true, hold) == 0);
	CHECK(legs.update(none, both, true, hold) == 0 and legs.update(left, both, true, hold) == 1 and legs.update(left, both, false, hold) == 1 and legs.active() == 0);

	CHECK(legs.update(none, both, true, hold) == 0 and legs.update(left, both, true, hold, left) == 1);
	CHECK(legs.update(none, both, true, hold, left) == 0 and legs.active() == 1 and legs.used(0));
	CHECK(legs.update(left, both, true, hold, left) == 0 and legs.update(none, both, true, hold, none) == 1 and legs.active() == 0 and not legs.used(0));
	CHECK(legs.update(none, both, true, hold, left) == 0 and legs.active() == 0);
	CHECK(legs.update(left, both, true) == 1 and legs.update(none, both, true) == 0 and legs.active() == 1);
	CHECK(legs.update(none, both, true, hold) == 1 and legs.active() == 0);

	CHECK(settings{}.buttons.legs_mode == toggle and settings{}.buttons.drag_mode == hold);
	const auto m = settings::parse(R"({"buttons": {"legs_mode": "hold", "drag_mode": "toggle"}})");
	CHECK(m.buttons.legs_mode == hold and m.buttons.drag_mode == toggle and m.buttons.legs == settings{}.buttons.legs);
	CHECK(settings::parse(m.to_json()).buttons == m.buttons);
	CHECK(error(R"({"buttons": {"legs_mode": "twice"}})").find("legs_mode") != std::string::npos);

	const buttons_status told{.connected = true, .paused = true, .error = "ñ \"1\"", .legs = 2, .given = {31, 0}, .pressed = {5, 0}, .game = "VRChat.exe"};
	CHECK(buttons_status::parse(told.to_text()) == told and buttons_status::parse(buttons_status{}.to_text()) == buttons_status{});
	for (const char * wrong: {"", "[]", "{}", R"({"connected": 1})", R"({"connected":true,"paused":false,"error":"","left":{"given":"wheel","pressed":"","leg":false},"right":{"given":"","pressed":"","leg":false}})"})
	{
		bool rejected = false;
		try
		{
			buttons_status::parse(wrong);
		}
		catch (const std::runtime_error &)
		{
			rejected = true;
		}
		CHECK(rejected);
	}
}

void test_report()
{
	const auto directory = fs::temp_directory_path() / ("fbt-informe-ñ-" + std::to_string(std::random_device{}()));
	fs::create_directories(directory);
	const auto home = platform::home_directory().u8string(), other = platform::home_directory().generic_u8string();
	CHECK(home.size() > 1);
	std::ofstream(directory / "settings.json") << R"({"height_cm": 171.5, "twerk": "yes"})";
	std::ofstream(directory / "connection.json") << R"({"key": "secreto"})";
	std::ofstream(directory / "log.txt", std::ios::binary) << std::string(200'000, 'x') << "\nen " << std::string(home.begin(), home.end()) << "/uno y " << std::string(other.begin(), other.end()) << "/dos\nfinal\n";
	const auto report = make_report(directory, directory, {});
	CHECK(report.find(std::string(home.begin(), home.end())) == std::string::npos and report.find(std::string(other.begin(), other.end())) == std::string::npos);
	CHECK(report.find("en ~/uno y ~/dos\nfinal") != std::string::npos and report.find("secreto") == std::string::npos);
	CHECK(report.find("twerk") != std::string::npos and report.size() < 80'000 and report.find(platform::system_name()) != std::string::npos);
	std::printf("%s\n", platform::system_name().c_str());
	std::error_code ec;
	fs::remove_all(directory, ec);
}

void test_file()
{
	const auto directory = fs::temp_directory_path() / ("fbt-ajustes-ñ-" + std::to_string(std::random_device{}()));
	std::vector<std::string> warnings;
	set_log([&](log_level level, std::string_view text) {
		if (level == log_level::warning)
			warnings.emplace_back(text);
	});

	settings_file file(directory / "settings.json");
	CHECK(not file.poll());
	CHECK(warnings.size() == 1);
	CHECK(not file.poll());
	CHECK(warnings.size() == 1);

	file.create();
	auto first = file.poll();
	CHECK(first.has_value());
	CHECK(not file.poll());

	auto write = [&, time = fs::last_write_time(file.path())](std::string_view text) mutable {
		std::ofstream(file.path(), std::ios::binary) << text;
		time += std::chrono::seconds(2);
		fs::last_write_time(file.path(), time);
	};
	write(R"({"twerk": true})");
	const auto second = file.poll();
	CHECK(second and second->twerk);
	write(R"({"twerk": )");
	CHECK(not file.poll());
	CHECK(warnings.size() == 2);
	write("");
	CHECK(not file.poll());
	CHECK(warnings.size() == 2);
	write(R"({"twerk": false})");
	file.create();
	const auto third = file.poll();
	CHECK(third and not third->twerk);

	set_log({});
	fs::remove_all(directory);
}

void test_busy_file()
{
	const auto directory = fs::temp_directory_path() / "shauna-fbt-simulation-busy";
	fs::remove_all(directory);
	const auto path = directory / "settings.json";
	settings_file(path).create();
	set_log([](log_level, std::string_view) {});
	std::atomic<bool> done = false;
	int reads = 0, wrong = 0, lost = 0;
	{
		std::jthread reader([&] {
			settings_file file(path);
			while (not done)
			{
				file.forget();
				if (const auto now = file.poll())
				{
					++reads;
					wrong += now->user_height != 0 and not now->twerk;
				}
			}
		});
		change_settings(path, R"({"twerk": true})");
		for (int i = 0; i < 200; ++i)
		{
			const int height = 150 + i % 50;
			try
			{
				change_settings(path, "{\"height_cm\": " + std::to_string(height) + "}");
				const auto now = settings::parse(platform::read_whole(path).value_or("{}"));
				lost += std::lround(now.user_height * 100) != height;
			}
			catch (const std::exception &)
			{
				++lost;
			}
		}
		done = true;
	}
	set_log({});
	std::printf("ajustes: 200 cambios con otro programa leyendo %d veces, %d perdidos\n", reads, lost);
	CHECK(lost == 0 and wrong == 0 and reads > 0);

	for (const auto & left: {std::string(), std::string(300, '\0')})
	{
		std::ofstream(path, std::ios::binary | std::ios::trunc) << left;
		CHECK(change_settings(path, R"({"height_cm": 171})").user_height > 1.7f);
		CHECK(std::lround(settings::parse(platform::read_whole(path).value_or("{}")).user_height * 100) == 171);
	}

	fs::remove(path);
	fs::create_directories(path / "x");
	bool refused = false;
	try
	{
		change_settings(path, R"({"twerk": true})");
	}
	catch (const settings_unwritable &)
	{
		refused = true;
	}
	catch (const std::exception &)
	{
	}
	CHECK(refused and fs::is_directory(path / "x"));
	fs::remove_all(directory);
}
}

void test_simple_games()
{
	using enum simple_games;
	for (auto name: {"Minecraft", "Vivecraft", "java", "javaw", "OpenComposite_java", "javaw.exe", "Java.EXE"})
		CHECK(not simple_mode_applies(roblox, name) and simple_mode_applies(minecraft, name) and simple_mode_applies(both, name));
	for (auto name: {"RobloxPlayerBeta", "roblox", "RobloxPlayerBeta.exe"})
		CHECK(simple_mode_applies(roblox, name) and not simple_mode_applies(minecraft, name) and simple_mode_applies(both, name));
	for (auto name: {"VRChat", "VRChat.exe", "", ".exe", "Beat Saber", "javascript", "wayvr"})
	{
		for (auto games: {roblox, minecraft, both})
			CHECK(not simple_mode_applies(games, name));
	}
	CHECK(platform::process_name(0).empty() and platform::process_name(0x7ffffff0).empty());
}

int main(int, char ** argv)
{
#ifndef _WIN32
	if (const char * home = std::getenv("HOME"))
	{
		CHECK(platform::to_show(fs::path(home) / "a" / "b") == "~/a/b");
		CHECK(platform::to_show("/x/y") == "/x/y");
	}
#endif
	test_languages(argv[1]);
	test_example();
	test_values();
	test_buttons();
	test_simple_games();
	test_report();
	test_file();
	test_busy_file();
	return finish();
}
