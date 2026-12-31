#include "check.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/text.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <random>
#include <regex>
#include <set>
#include <string>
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
		"height_cm": 165, "posture": "lying_side", "poses": { "chair": "Lotus" }, "hip_motion": 80, "twerk": true, "leg_stretch": 20,
		"push_body": false, "detect_all_fours": false, "detect_lying_front": false, "tpose_calibration": false, "floor_cm": -12.5,
		"trackers": { "chest": false, "elbows": false }, "record_movements": true, "enabled": false, "space_drag": { "enabled": true, "speed": 9000, "vertical": false }, "language": "en",
		"advanced": { "rate_hz": 120, "prediction_ms": 35, "feet_reach": 200,
			"grip": { "left": { "position": [0.01, 0.02, 0.03], "rotation": [1, 2, 3] }, "right": null } }
	})");
	CHECK(std::abs(s.user_height - 1.65f) < 1e-5);
	CHECK(s.posture == body_posture::lying_side);
	CHECK(s.poses.at(body_posture::chair) == "Lotus");
	CHECK(std::abs(s.hip_motion - 0.8f) < 1e-5 and std::abs(s.leg_stretch - 0.2f) < 1e-5 and std::abs(s.feet_reach - 2) < 1e-5);
	CHECK(s.twerk and s.record and not s.push_body and not s.detect_all_fours and not s.detect_lying_front and not s.tpose_calibration and not s.enabled);
	CHECK(s.floor and std::abs(*s.floor + 0.125f) < 1e-5);
	CHECK(s.trackers == (settings::hip | settings::knees | settings::feet));
	CHECK(s.rate == 120 and s.prediction == 35);
	CHECK(s.grip[0] and s.grip[0]->position[2] == 0.03f and s.grip[0]->rotation[1] == 2 and not s.grip[1]);
	CHECK(s.language == "en");
	CHECK((s.space_drag == settings::drag{.enabled = true, .speed = 5, .vertical = false}));
	CHECK(not settings{}.wants_space_drag());
	CHECK(settings::parse(R"({"space_drag": {"enabled": true}})").wants_space_drag());
	CHECK(not settings::parse(R"({"enabled": false, "space_drag": {"enabled": true}})").wants_space_drag());

	CHECK(settings::parse("{}") == settings{});
	CHECK(settings::parse(R"({"hip_motion": 9999})").hip_motion == 3);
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
	test_file();
	return finish();
}
