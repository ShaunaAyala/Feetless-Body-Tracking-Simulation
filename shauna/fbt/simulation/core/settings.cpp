#include "shauna/fbt/simulation/core/settings.h"

#include "shauna/fbt/simulation/core/body_poses.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace
{
using nlohmann::json;
using shauna::fbt::simulation::body_posture;

[[noreturn]] void wrong(const std::string & key, const std::string & expected)
{
	throw std::runtime_error(shauna::fbt::simulation::format_text("settings.expected", key, expected));
}

body_posture find_posture(const std::string & key, const std::string & name)
{
	const auto res = magic_enum::enum_cast<body_posture>(name);
	if (not res)
		wrong(key, shauna::fbt::simulation::format_text("settings.posture", name));
	return *res;
}

void read(const json & object, const char * key, bool & value)
{
	const auto it = object.find(key);
	if (it == object.end())
		return;
	if (not it->is_boolean())
		wrong(key, shauna::fbt::simulation::format_text("settings.boolean"));
	value = it->get<bool>();
}

void read(const json & object, const char * key, std::string & value)
{
	const auto it = object.find(key);
	if (it == object.end())
		return;
	if (not it->is_string())
		wrong(key, shauna::fbt::simulation::format_text("settings.string"));
	value = it->get<std::string>();
}

float number(const json & value, const std::string & key)
{
	if (not value.is_number() or not std::isfinite(value.get<float>()))
		wrong(key, shauna::fbt::simulation::format_text("settings.number"));
	return value.get<float>();
}

void read(const json & object, const char * key, float & value, float unit, float lowest, float highest)
{
	if (const auto it = object.find(key); it != object.end())
		value = std::clamp(number(*it, key), lowest, highest) / unit;
}

const json & section(const json & object, const char * key)
{
	static const json empty = json::object();
	const auto it = object.find(key);
	if (it == object.end())
		return empty;
	if (not it->is_object())
		wrong(key, shauna::fbt::simulation::format_text("settings.object"));
	return *it;
}

std::array<float, 3> three_numbers(const json & object, const char * key)
{
	const auto it = object.find(key);
	if (it == object.end() or not it->is_array() or it->size() != 3)
		wrong(key, shauna::fbt::simulation::format_text("settings.vector"));
	return {number((*it)[0], key), number((*it)[1], key), number((*it)[2], key)};
}

constexpr std::array with_poses{body_posture::chair, body_posture::floor, body_posture::lying_back, body_posture::lying_front, body_posture::lying_side, body_posture::all_fours};

std::string in_quotes(std::string_view name)
{
	return '"' + std::string(name) + '"';
}

std::string yes(bool value)
{
	return value ? "true" : "false";
}

std::string decimal(double value)
{
	const double rounded = std::round(value * 1000) / 1000;
	if (rounded == std::round(rounded))
		return std::to_string(std::lround(rounded));
	return json(rounded).dump();
}

std::string offset(const std::optional<shauna::fbt::simulation::grip_offset> & grip)
{
	if (not grip)
		return "null";
	auto three = [](const std::array<float, 3> & v) {
		std::string res;
		for (float i: v)
			res += (res.empty() ? "" : ", ") + json(std::round(double(i) * 1e5) / 1e5).dump();
		return "[" + res + "]";
	};
	return "{ \"position\": " + three(grip->position) + ", \"rotation\": " + three(grip->rotation) + " }";
}

std::string join(const std::vector<std::string> & list)
{
	std::string res;
	for (const auto & i: list)
		res += (res.empty() ? std::string() : ", ") + i;
	return res;
}
}

namespace shauna::fbt::simulation
{
const std::string & posture_name(body_posture p)
{
	return text("posture." + std::string(magic_enum::enum_name(p)));
}

std::string settings::example()
{
	return settings{}.to_text();
}

std::string settings::to_text() const
{
	std::string res = "{\n";
	auto comment = [&](const std::string & text, int tabs = 1) {
		size_t begin = 0;
		while (begin <= text.size())
		{
			const size_t end = std::min(text.find('\n', begin), text.size());
			res += std::string(tabs, '\t') + "// " + text.substr(begin, end - begin) + "\n";
			begin = end + 1;
		}
	};
	auto line = [&](std::string_view text) { res += "\t" + std::string(text) + "\n"; };

	comment(text("help.header"));
	line("");
	line("\"enabled\": " + yes(enabled) + ",");
	std::vector<std::string> codes;
	for (auto i: languages())
		codes.push_back(in_quotes(i));
	comment(format_text("help.language", join(codes)));
	line("\"language\": " + json(language).dump() + ",");
	line("");
	comment(text("help.height"));
	line("\"height_cm\": " + decimal(user_height * 100) + ",");
	line("");
	std::vector<std::string> postures;
	for (auto p: magic_enum::enum_values<body_posture>())
	{
		if (p != body_posture::automatic)
			postures.push_back(in_quotes(magic_enum::enum_name(p)));
	}
	comment(format_text("help.posture", join(postures)));
	line("\"posture\": " + in_quotes(magic_enum::enum_name(posture)) + ",");
	line("");
	comment(text("help.poses"));
	line(R"("poses": {)");
	body_poses included;
	included.load({}, {});
	for (auto p: with_poses)
	{
		const auto chosen = this->poses.find(p);
		comment(join(included.titles(p)), 2);
		line("\t" + in_quotes(magic_enum::enum_name(p)) + ": " + json(chosen == this->poses.end() ? included.get(p).title : chosen->second).dump() + (p == with_poses.back() ? "" : ","));
	}
	line("},");
	line("");
	comment(text("help.hip_motion"));
	line("\"hip_motion\": " + decimal(hip_motion * 100) + ",");
	comment(text("help.twerk"));
	line("\"twerk\": " + yes(twerk) + ",");
	comment(text("help.leg_stretch"));
	line("\"leg_stretch\": " + decimal(leg_stretch * 100) + ",");
	comment(text("help.push_body"));
	line("\"push_body\": " + yes(push_body) + ",");
	comment(text("help.detect"));
	line("\"detect_all_fours\": " + yes(detect_all_fours) + ",");
	line("\"detect_lying_front\": " + yes(detect_lying_front) + ",");
	line("");
	comment(text("help.tpose"));
	line("\"tpose_calibration\": " + yes(tpose_calibration) + ",");
	comment(text("help.floor"));
	line("\"floor_cm\": " + (floor ? decimal(*floor * 100) : "null") + ",");
	line("");
	comment(text("help.trackers"));
	line("\"trackers\": { \"hip\": " + yes(trackers & hip) + ", \"chest\": " + yes(trackers & chest) + ", \"knees\": " + yes(trackers & knees) + ", \"feet\": " + yes(trackers & feet) + ", \"elbows\": " + yes(trackers & elbows) + " },");
	line("");
	comment(text("help.space_drag"));
	line("\"space_drag\": { \"enabled\": " + yes(space_drag.enabled) + ", \"speed\": " + decimal(space_drag.speed * 100) + ", \"invert\": " + yes(space_drag.invert) + ", \"vertical\": " + yes(space_drag.vertical) + " },");
	line("");
	comment(text("help.record"));
	line("\"record_movements\": " + yes(record) + ",");
	line("");
	line(R"("advanced": {)");
	comment(text("help.rate"), 2);
	line("\t\"rate_hz\": " + decimal(rate) + ",");
	comment(text("help.prediction"), 2);
	line("\t\"prediction_ms\": " + decimal(prediction) + ",");
	comment(text("help.feet_reach"), 2);
	line("\t\"feet_reach\": " + decimal(feet_reach * 100) + ",");
	comment(text("help.local_connection"), 2);
	line("\t\"local_connection\": " + yes(local_connection) + ",");
	comment(text("help.grip"), 2);
	comment(R"("left": { "position": [0.007, -0.0018, 0.1019], "rotation": [20.6, 0, 0] })", 2);
	line("\t\"grip\": { \"left\": " + offset(grip[0]) + ", \"right\": " + offset(grip[1]) + " }");
	line("}");
	return res + "}\n";
}

std::string settings::to_json() const
{
	auto res = json::parse(to_text(), nullptr, true, true);
	res["poses"] = json::object();
	for (const auto & [posture, title]: poses)
		res["poses"][std::string(magic_enum::enum_name(posture))] = title;
	return res.dump(-1, ' ', false, json::error_handler_t::replace);
}

settings settings::parse(std::string_view text)
{
	if (text.starts_with("\xEF\xBB\xBF"))
		text.remove_prefix(3);
	const json file = json::parse(text, nullptr, true, true);
	if (not file.is_object())
		throw std::runtime_error(format_text("settings.not_object"));

	settings res;
	read(file, "enabled", res.enabled);
	read(file, "language", res.language);
	read(file, "height_cm", res.user_height, 100, 0, 220);
	if (res.user_height > 0)
		res.user_height = std::max(res.user_height, 1.2f);
	std::string posture = "automatic";
	read(file, "posture", posture);
	res.posture = find_posture("posture", posture);
	const auto & poses = section(file, "poses");
	for (const auto & [key, value]: poses.items())
		read(poses, key.c_str(), res.poses[find_posture("poses", key)]);
	read(file, "hip_motion", res.hip_motion, 100, 0, 300);
	read(file, "twerk", res.twerk);
	read(file, "leg_stretch", res.leg_stretch, 100, 0, 100);
	read(file, "push_body", res.push_body);
	read(file, "detect_all_fours", res.detect_all_fours);
	read(file, "detect_lying_front", res.detect_lying_front);
	read(file, "tpose_calibration", res.tpose_calibration);
	if (const auto it = file.find("floor_cm"); it != file.end() and not it->is_null())
		res.floor = std::clamp(number(*it, "floor_cm") / 100, -5.f, 5.f);

	const auto & shown = section(file, "trackers");
	for (auto [key, bit]: {std::pair{"hip", hip}, std::pair{"chest", chest}, std::pair{"knees", knees}, std::pair{"feet", feet}, std::pair{"elbows", elbows}})
	{
		bool enabled = true;
		read(shown, key, enabled);
		if (not enabled)
			res.trackers &= ~bit;
	}
	read(file, "record_movements", res.record);

	const auto & drag = section(file, "space_drag");
	read(drag, "enabled", res.space_drag.enabled);
	read(drag, "speed", res.space_drag.speed, 100, 10, 500);
	read(drag, "invert", res.space_drag.invert);
	read(drag, "vertical", res.space_drag.vertical);

	const auto & advanced = section(file, "advanced");
	read(advanced, "rate_hz", res.rate, 1, 30, 250);
	read(advanced, "prediction_ms", res.prediction, 1, 0, 100);
	read(advanced, "feet_reach", res.feet_reach, 100, 50, 300);
	read(advanced, "local_connection", res.local_connection);
	const auto & grip = section(advanced, "grip");
	for (auto [side, key]: {std::pair{0, "left"}, std::pair{1, "right"}})
	{
		if (const auto it = grip.find(key); it != grip.end() and not it->is_null())
		{
			const auto & values = section(grip, key);
			res.grip[side] = grip_offset{.position = three_numbers(values, "position"), .rotation = three_numbers(values, "rotation")};
		}
	}
	return res;
}

void settings_file::create()
{
	std::error_code ec;
	if (path_.empty() or std::filesystem::exists(path_, ec))
		return;
	std::filesystem::create_directories(path_.parent_path(), ec);
	std::ofstream file(path_, std::ios::binary);
	file << settings::example();
	if (not file.flush())
		log_warning("settings.unwritable", platform::to_show(path_));
}

std::optional<settings> settings_file::poll()
{
	std::error_code ec;
	const auto time = std::filesystem::last_write_time(path_, ec);
	if (ec)
	{
		if (not std::exchange(missing, true))
			log_warning("settings.missing", platform::to_show(path_));
		read_time = {};
		return std::nullopt;
	}
	missing = false;
	if (time == read_time)
		return std::nullopt;
	read_time = time;

	try
	{
		std::ifstream file(path_, std::ios::binary);
		const std::string text{std::istreambuf_iterator<char>(file), {}};
		if (text.empty())
			return std::nullopt;
		const auto res = settings::parse(text);
		log_info("settings.loaded", platform::to_show(path_));
		return res;
	}
	catch (const std::exception & e)
	{
		log_warning("settings.wrong", std::string(e.what()));
		return std::nullopt;
	}
}
}
