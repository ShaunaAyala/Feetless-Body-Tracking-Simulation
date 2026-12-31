#include "shauna/fbt/simulation/core/body_poses.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <numbers>

namespace
{
using posture = shauna::fbt::simulation::body_posture;
constexpr float deg = std::numbers::pi_v<float> / 180;

Eigen::Vector3f convert_position(float x, float y, float z)
{
	return {y, z, -x};
}

constexpr float leg_joint = 0.132, leg_unit = 0.85, seated_hip = 0.167;

Eigen::Quaternionf convert_rotation(float pitch, float roll, float yaw)
{
	using Eigen::AngleAxisf, Eigen::Vector3f;
	return Eigen::Quaternionf(
	        AngleAxisf(-yaw * deg, Vector3f::UnitY()) *
	        AngleAxisf(pitch * deg, Vector3f::UnitX()) *
	        AngleAxisf(-roll * deg, Vector3f::UnitZ()));
}

struct community_foot
{
	float pitch, roll, yaw, x, y, z;
};

shauna::fbt::simulation::body_pose::foot convert_foot(int side, const community_foot & f)
{
	return {
	        .position = convert_position(f.x, f.y, f.z) * leg_unit + Eigen::Vector3f(side == 0 ? -leg_joint : leg_joint, 0, 0),
	        .orientation = convert_rotation(f.pitch, f.roll, f.yaw),
	};
}

std::vector<posture> postures_from_tag(const std::string & tag)
{
	if (tag == "Seat")
		return {posture::chair};
	if (tag == "Sitting")
		return {posture::floor};
	if (tag == "Lay Back")
		return {posture::lying_back};
	if (tag == "Lay Front")
		return {posture::lying_front};
	if (tag == "Lay Side")
		return {posture::lying_side};
	return {};
}

float number(const nlohmann::json & json, const char * key)
{
	const float value = json.at(key).get<float>();
	if (not std::isfinite(value) or std::abs(value) > 1000)
		throw std::runtime_error("invalid number");
	return value;
}

nlohmann::json read(const std::filesystem::path & path)
{
	std::ifstream file(path);
	return nlohmann::json::parse(file);
}
}

namespace shauna::fbt::simulation
{
void body_poses::add_builtin()
{
	using Eigen::Vector3f;
	using motion = body_pose::motion;

	struct leg
	{
		Vector3f thigh, shin, toes;
	};

	auto foot = [](int side, const leg & l) {
		constexpr float unit = body_pose::leg_length;
		const Vector3f root((side == 0 ? -1 : 1) * body_pose::hip_half_width / unit, 0, 0);
		const Vector3f thigh = l.thigh.normalized(), shin = l.shin.normalized(), toes = l.toes.normalized();
		const Vector3f knee = root + thigh * body_pose::thigh_length / unit, ankle = knee + shin * body_pose::shin_length / unit;

		const Vector3f axis = (ankle - root).normalized(), bend = thigh - axis * axis.dot(thigh);
		const Vector3f front = bend.norm() > 0.1 ? Vector3f(bend.normalized()) : Vector3f::UnitY();
		const Vector3f top = 0.5 * front - shin;
		const Vector3f y = (top - toes * toes.dot(top)).normalized();
		Eigen::Matrix3f m;
		m << y.cross(-toes), y, -toes;
		return body_pose::foot{.position = ankle, .orientation = Eigen::Quaternionf(m).normalized(), .knee = knee};
	};
	auto add = [&](posture p, const char * title, const leg & left, const leg & right, motion idle = motion::none, float hip_height = 0) {
		poses[p].push_back({.title = title, .feet = {foot(0, left), foot(1, right)}, .idle = idle, .hip_height = hip_height});
	};
	auto both = [&](posture p, const char * title, const leg & right, motion idle = motion::none, float hip_height = 0) {
		auto mirror = [](const Vector3f & v) { return Vector3f(-v.x(), v.y(), v.z()); };
		add(p, title, {mirror(right.thigh), mirror(right.shin), mirror(right.toes)}, right, idle, hip_height);
	};

	struct floor_leg
	{
		float thigh, knee, shin, ankle;
		Vector3f toes, top;
	};
	auto sit = [&](const char * title, float hip_height, const floor_leg & left, const floor_leg & right) {
		auto foot = [&](int side, const floor_leg & l) {
			constexpr float unit = body_pose::leg_length;
			const float sign = side == 0 ? -1 : 1;
			auto bone = [&](float angle, float up, float length) {
				const float flat = std::sqrt(length * length - up * up);
				return Vector3f(Vector3f(sign * std::sin(angle * deg) * flat, up, -std::cos(angle * deg) * flat) / unit);
			};
			const Vector3f root(sign * body_pose::hip_half_width / unit, 0, 0);
			const Vector3f knee = root + bone(l.thigh, l.knee - hip_height, body_pose::thigh_length), ankle = knee + bone(l.shin, l.ankle - l.knee, body_pose::shin_length);
			const Vector3f toes = Vector3f(sign * l.toes.x(), l.toes.y(), l.toes.z()).normalized(), top(sign * l.top.x(), l.top.y(), l.top.z());
			const Vector3f y = (top - toes * toes.dot(top)).normalized();
			Eigen::Matrix3f m;
			m << y.cross(-toes), y, -toes;
			return body_pose::foot{.position = ankle, .orientation = Eigen::Quaternionf(m).normalized(), .knee = knee};
		};
		poses[posture::floor].push_back({.title = title, .feet = {foot(0, left), foot(1, right)}, .hip_height = hip_height});
	};

	auto community = [&](posture p, const char * title, const community_foot & left, const community_foot & right) {
		poses[p].push_back({.title = title, .feet = {convert_foot(0, left), convert_foot(1, right)}});
	};

	using enum posture;
	both(chair, "SP - Classic", {{0.06, 0.04, -1}, {0.02, -1, 0.05}, {0.1, 0, -1}});
	both(chair, "SP - Cute", {{-0.06, 0.04, -1}, {0.32, -1, 0.05}, {-0.45, 0, -1}});
	add(chair, "SP - Lady", {{0.16, 0, -1}, {0.06, -1, 0.02}, {-0.05, 0, -1}}, {{-0.2, 0.3, -1}, {-0.55, -1, -0.38}, {-0.5, -0.5, -1}});
	add(chair, "SP - Relax", {{0.16, -0.3, -1}, {0.2, -0.83, -1}, {0, 0.7, -1}}, {{-0.16, -0.2, -1}, {-0.2, -0.68, -1}, {0.1, 0.7, -1}});
	add(chair, "SP - Side", {{0.22, 0.04, -1}, {-0.5, -1, 0}, {-0.15, -0.15, -1}}, {{0.06, 0.04, -1}, {-0.5, -1, 0}, {-0.15, -0.15, -1}});
	both(chair, "SP - Open", {{0.45, 0.02, -1}, {0.05, -1, 0.08}, {0.5, 0, -1}});
	add(chair, "SP - Figure 4", {{-0.02, 0.02, -1}, {0, -1, 0.02}, {-0.08, 0, -1}}, {{0.75, 0.14, -1}, {-0.484, 0.14, -0.07}, {0, -0.2, -1}});
	add(chair, "SP - Lotus", {{-0.7, 0.08, -0.75}, {1, -0.1, 0.16}, {0.5, -0.15, -1}}, {{0.7, 0.08, -0.75}, {-1, -0.06, -0.14}, {-0.5, -0.15, -1}});

	both(floor, "SP - Classic", {{0.1, 0.27, -1}, {-0.04, -0.4, -1}, {0.12, 0.85, -0.6}});
	community(floor, "SP - Side Sit", {1.08, 75.06, -39.96, 0.23, -0.35, -0.1}, {-16.92, 84.96, -28.08, 0.44, -0.52, -0.1});
	sit("SP - Lotus", 0.088, {54, 0.05, -87, 0.026, {-0.82, 0, -0.57}, {0.57, 0, -0.82}}, {47, 0.05, -55, 0.026, {-0.5, 0, -0.87}, {0.87, 0, -0.5}});
	const floor_leg cute{-1, 0.036, 130, 0.026, {0.7, -0.05, 0.7}, {0.7, -0.3, -0.7}}, kneel{8, 0.036, 184, 0.026, {-0.05, -0.05, 1}, {0, -1, 0}}, butterfly{52, 0.05, -49, 0.026, {-0.05, 0.1, -1}, {1, 0.1, 0}}, hug{4, 0.25, 0, 0.045, {0.14, 0, -1}, {0, 1, 0}};
	sit("SP - Cute", 0.088, cute, cute);
	sit("SP - Kneel", 0.15, kneel, kneel);
	sit("SP - Mermaid", 0.088, {48, 0.036, -50, 0.026, {-0.55, 0, -0.83}, {0.83, 0, -0.55}}, {-1, 0.036, 130, 0.026, {0.7, -0.03, 0.7}, {0.7, -0.1, -0.7}});
	sit("SP - Butterfly", 0.088, butterfly, butterfly);
	sit("SP - Hug", 0.088, hug, hug);
	sit("SP - Relax", 0.088, {9, 0.067, 3, 0.036, {0.1, 1, -0.3}, {0, 0.3, 1}}, {6, 0.24, 0, 0.045, {0.12, 0, -1}, {0, 1, 0}});
	sit("SP - Long", 0.088, {2, 0.067, -5, 0.036, {0.1, 1, -0.45}, {0, 0.45, 1}}, {1, 0.09, -10, 0.078, {0.1, 1, -0.45}, {0, 0.45, 1}});

	both(lying_back, "SP - Classic", {{0.08, 0.05, -1}, {0.02, -0.1, -1}, {0.25, 1, -0.5}});
	community(lying_back, "SP - Lay Back", {61.02, -12.96, 3.06, 0.91, 0.16, -0.1}, {61.02, 12.96, -3.06, 0.82, -0.23, -0.02});
	both(lying_back, "SP - Cute", {{-0.06, 0.75, -0.66}, {0.25, -1, -0.55}, {-0.3, -0.05, -1}});
	both(lying_back, "SP - Knees Up", {{0, 0.78, -0.63}, {0.03, -1, -0.45}, {0.12, -0.05, -1}});
	add(lying_back, "SP - Relax", {{-0.12, 0.04, -1}, {0, -0.09, -1}, {-0.3, 1, -0.4}}, {{0.12, 0.72, -0.7}, {0.02, -1, -0.52}, {0.1, -0.05, -1}});
	add(lying_back, "SP - Crossed", {{0.1, 0.02, -1}, {0.13, -0.05, -1}, {-0.1, 1, -0.6}}, {{-0.08, 0.15, -1}, {-0.14, 0, -1}, {0.1, 1, -0.6}});
	add(lying_back, "SP - Figure 4", {{-0.05, 0.72, -0.7}, {0, -1, -0.52}, {-0.05, -0.05, -1}}, {{0.5, 0.8, -0.37}, {-0.438, 0.1, -0.122}, {-0.1, 0.5, -0.8}});
	both(lying_back, "SP - Star", {{0.5, 0.04, -1}, {0.42, -0.08, -1}, {0.6, 1, -0.5}});

	add(lying_front, "SP - Cute", {{-0.05, 0, -1}, {0.36, -1, -0.16}, {0.1, -0.8, -1}}, {{0.05, 0, -1}, {-0.36, -1, 0.22}, {-0.1, -0.8, -1}}, motion::swing);
	both(lying_front, "SP - Dreamy", {{0.03, 0, -1}, {-0.02, -1, -0.1}, {0, -0.8, -1}}, motion::kick);
	both(lying_front, "SP - Classic", {{0.08, 0, -1}, {0.02, 0, -1}, {0.1, 0.45, -1}});
	add(lying_front, "SP - Cozy", {{-0.06, 0, -1}, {0, 0, -1}, {-0.1, 0.45, -1}}, {{1, 0.02, -0.4}, {-0.35, 0, -1}, {-0.3, 0.4, -1}});
	both(lying_front, "SP - Star", {{0.5, 0, -1}, {0.4, 0, -1}, {0.5, 0.45, -1}});

	add(lying_side, "SP - Classic", {{0, 0.4, -1}, {0.02, -0.35, -1}, {0, 0.7, -1}}, {{-0.1, 0.25, -1}, {-0.02, -0.4, -1}, {0, 0.6, -1}});
	community(lying_side, "SP - Lay Side", {41.04, 10.08, -12.96, 0.74, 0.47, -0.07}, {52.92, 1.08, -3.96, 0.84, 0, -0.1});
	add(lying_side, "SP - Siren", {{0.12, 0.02, -1}, {0.1, -0.02, -1}, {0, 0.6, -1}}, {{-0.08, 0.9, -0.5}, {-0.02, -0.9, -0.38}, {0, -0.35, -1}});
	add(lying_side, "SP - Lounge", {{0, 0.95, -0.75}, {0.02, -0.7, -1}, {0, 0.6, -1}}, {{-0.1, 0.75, -0.8}, {-0.03, -0.8, -1}, {0, 0.5, -1}});
	add(lying_side, "SP - Fetal", {{0, 1, -0.1}, {0.02, -0.45, -1}, {0, 0.6, -1}}, {{-0.1, 1, -0.3}, {-0.03, -0.6, -1}, {0, 0.6, -1}});
	add(lying_side, "SP - Cozy", {{0.26, 1, -0.55}, {0, -0.55, -1}, {0, 0.6, -1}}, {{-0.1, 0.03, -1}, {-0.02, -0.12, -1}, {0, 0.7, -1}});
	add(lying_side, "SP - Long", {{0, 0.06, -1}, {0.02, -0.06, -1}, {0, 0.6, -1}}, {{-0.1, 0.03, -1}, {0, -0.08, -1}, {0, 0.7, -1}});

	both(all_fours, "SP - Doggy", {{0.08, -1, -0.02}, {0, -0.02, 1}, {0, -0.3, 1}}, motion::none, 0.28);
	both(all_fours, "SP - Puppy", {{0.42, -1, -0.05}, {0.04, -0.02, 1}, {0.05, -0.3, 1}}, motion::none, 0.262);
	both(all_fours, "SP - Cute", {{-0.02, -0.53, -0.85}, {0.16, -0.02, 1}, {-0.1, -0.3, 1}}, motion::none, 0.17);
	add(all_fours, "SP - Crawl", {{-0.06, -1, 0.3}, {0, -0.02, 1}, {0, -0.3, 1}}, {{0.06, -1, -0.42}, {0, -0.02, 1}, {0, -0.3, 1}}, motion::none, 0.268);
}

void body_poses::load(const std::filesystem::path & saves, const std::filesystem::path & state)
{
	poses.clear();
	selected.clear();
	user_height.reset();
	state_file = state;

	add_builtin();

	std::error_code ec;
	std::vector<std::filesystem::path> files;
	if (not saves.empty())
	{
		for (auto it = std::filesystem::directory_iterator(saves / "Custom Poses", ec); not ec and it != std::filesystem::directory_iterator(); it.increment(ec))
		{
			if (it->path().extension() == ".json")
				files.push_back(it->path());
		}
	}
	std::ranges::sort(files);

	for (const auto & path: files)
	{
		try
		{
			const auto json = read(path);
			body_pose pose{
			        .title = json.value("pose_title", path.stem().string()),
			        .hip_pitch = number(json.at("Hips"), "Pitch") * deg,
			};
			for (auto [i, name]: {std::pair{0, "Left"}, std::pair{1, "Right"}})
			{
				const auto & foot = json.at(name);
				pose.feet[i] = convert_foot(i, {number(foot, "Pitch"), number(foot, "Roll"), number(foot, "Yaw"), number(foot, "X"), number(foot, "Y"), number(foot, "Z")});
			}
			for (const auto & tag: json.at("tags"))
			{
				for (auto p: postures_from_tag(tag.get<std::string>()))
				{
					poses[p].push_back(pose);
					if (p == posture::chair)
					{
						for (auto & foot: poses[p].back().feet)
							foot.position.y() -= seated_hip;
					}
				}
			}
		}
		catch (const std::exception &)
		{
		}
	}

	if (not saves.empty())
	{
		try
		{
			const auto json = read(saves / "settings.json");
			if (const float height = json.value("User Height", 0.f); height > 100 and height < 230)
				user_height = height / 100;

			for (auto [p, key]: {
			             std::pair{posture::chair, "Selected Seat Pose"},
			             std::pair{posture::floor, "Selected Sitting Pose"},
			             std::pair{posture::lying_back, "Selected Lay Back Pose"},
			             std::pair{posture::lying_front, "Selected Lay Front Pose"},
			             std::pair{posture::lying_side, "Selected Lay Side Pose"},
			     })
			{
				const auto & list = poses[p];
				auto it = std::ranges::find(list, json.value(key, std::string{}), &body_pose::title);
				if (it != list.end())
					selected[p] = it - list.begin();
			}
		}
		catch (const std::exception &)
		{
		}
	}

	load_state();
}

void body_poses::load_state()
{
	std::error_code ec;
	if (state_file.empty() or not std::filesystem::exists(state_file, ec))
		return;
	try
	{
		const auto json = read(state_file);
		for (const auto & [p, list]: poses)
		{
			const auto title = json.value(std::string(magic_enum::enum_name(p)), std::string{});
			auto it = std::ranges::find(list, title, &body_pose::title);
			if (it == list.end())
				it = std::ranges::find(list, "SP - " + title, &body_pose::title);
			if (it != list.end())
				selected[p] = it - list.begin();
		}
	}
	catch (const std::exception &)
	{
	}
}

void body_poses::save_state() const
{
	if (state_file.empty())
		return;
	nlohmann::json json;
	for (const auto & [p, i]: selected)
		json[std::string(magic_enum::enum_name(p))] = poses.at(p)[i].title;

	std::ofstream file(state_file);
	file << json.dump(1, '\t');
}

const body_pose & body_poses::get(posture p) const
{
	return poses.at(p)[index(p)];
}

size_t body_poses::index(posture p) const
{
	auto it = selected.find(p);
	return it == selected.end() ? 0 : it->second;
}

size_t body_poses::count(posture p) const
{
	auto it = poses.find(p);
	return it == poses.end() ? 0 : it->second.size();
}

std::vector<std::string> body_poses::titles(posture p) const
{
	std::vector<std::string> res;
	if (auto it = poses.find(p); it != poses.end())
	{
		for (const auto & pose: it->second)
			res.push_back(pose.title);
	}
	return res;
}

void body_poses::select(posture p, size_t index)
{
	if (index >= count(p))
		return;
	selected[p] = index;
	save_state();
}

void body_poses::add(posture p, body_pose pose)
{
	poses[p].push_back(std::move(pose));
}

void body_poses::replace(posture p, size_t index, body_pose pose)
{
	poses.at(p).at(index) = std::move(pose);
}

std::filesystem::path body_poses::find_standable()
{
	std::error_code ec;
	for (const auto & steam: platform::steam_directories())
	{
		auto path = steam / "steamapps/common/Standable Full Body Estimation/saves";
		if (std::filesystem::is_directory(path, ec))
			return path;
	}
	return {};
}
}
