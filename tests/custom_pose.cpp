#include "body_scenes.h"
#include "check.h"
#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/body_simulation.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <magic_enum.hpp>
#include <optional>
#include <random>
#include <sstream>

using namespace shauna::fbt::simulation;
namespace fs = std::filesystem;

namespace
{
std::string messages;

std::string error(auto && f)
{
	try
	{
		f();
		return {};
	}
	catch (const std::exception & e)
	{
		return e.what();
	}
}

bool close(const body_pose & a, const body_pose & b, float tolerance)
{
	bool res = std::abs(a.hip_pitch - b.hip_pitch) <= tolerance and std::abs(a.hip_height - b.hip_height) <= tolerance and a.idle == b.idle;
	for (int side = 0; side < 2; ++side)
	{
		res = res and (a.feet[side].position - b.feet[side].position).norm() <= tolerance;
		res = res and (*a.feet[side].knee - *b.feet[side].knee).norm() <= tolerance;
		res = res and a.feet[side].orientation.angularDistance(b.feet[side].orientation) <= 30 * tolerance;
	}
	return res;
}

bool close(const custom_pose & a, const custom_pose & b, float tolerance = 4e-4f)
{
	bool res = a.title == b.title and a.author == b.author and a.posture == b.posture and a.frames.size() == b.frames.size();
	for (size_t i = 0; res and i < a.frames.size(); ++i)
		res = std::abs(a.frames[i].duration - b.frames[i].duration) < 0.006f and close(a.frames[i].pose, b.frames[i].pose, tolerance);
	return res;
}

custom_pose made(body_posture posture, std::vector<int> indices, float seconds, std::string title, std::string author = {})
{
	body_poses poses;
	poses.load({}, {});
	custom_pose res{.title = std::move(title), .author = std::move(author), .posture = posture, .frames = {}};
	for (int i: indices)
	{
		poses.select(posture, i);
		auto pose = poses.get(posture);
		for (auto & foot: pose.feet)
			foot.knee = foot.knee.value_or(foot.position * 0.5f + Eigen::Vector3f(0, 0.2, 0));
		if (indices.size() > 1)
			pose.idle = body_pose::motion::none;
		pose.title = res.title;
		res.frames.push_back({indices.size() > 1 ? seconds : 0, pose});
	}
	if (posture == body_posture::floor and std::ranges::any_of(res.frames, [](const auto & i) { return i.pose.hip_height > 0; }))
	{
		for (auto & i: res.frames)
			i.pose.hip_height = i.pose.hip_height > 0 ? i.pose.hip_height : 0.066f;
	}
	return res;
}

std::string json(const custom_pose & pose)
{
	std::ostringstream s;
	auto feet = [&](const body_pose & p) {
		s << "\"cadera\": " << p.hip_pitch << ", \"altura_cadera\": " << p.hip_height << ", \"pies\": [";
		for (int side = 0; side < 2; ++side)
		{
			const auto & f = p.feet[side];
			const auto & q = f.orientation;
			s << (side ? ", " : "") << "{\"posicion\": [" << f.position.x() << ", " << f.position.y() << ", " << f.position.z() << "], \"rotacion\": [" << q.x() << ", " << q.y() << ", " << q.z() << ", " << q.w() << "], \"rodilla\": [" << f.knee->x() << ", " << f.knee->y() << ", " << f.knee->z() << "]}";
		}
		s << "]";
	};
	s << "{\"titulo\": \"" << pose.title << "\", \"autor\": \"" << pose.author << "\", \"postura\": \"" << magic_enum::enum_name(pose.posture) << "\", \"movimiento\": \"" << magic_enum::enum_name(pose.frames[0].pose.idle) << "\", \"desde\": \"SP - Classic\", ";
	feet(pose.frames[0].pose);
	if (pose.animated())
	{
		s << ", \"fotogramas\": [";
		for (size_t i = 0; i < pose.frames.size(); ++i)
		{
			s << (i ? ", {" : "{") << "\"duracion\": " << pose.frames[i].duration << ", ";
			feet(pose.frames[i].pose);
			s << "}";
		}
		s << "]";
	}
	s << "}";
	return s.str();
}

void test_formats()
{
	auto height = [](body_posture posture, std::vector<float> heights) {
		auto pose = made(posture, heights.size() > 1 ? std::vector<int>{0, 1} : std::vector<int>{0}, 1, "Alturas");
		for (size_t i = 0; i < heights.size(); ++i)
			pose.frames[i].pose.hip_height = heights[i];
		const auto res = custom_pose::from_code(pose.code());
		return std::pair{res.frames.front().pose.hip_height, res.frames.back().pose.hip_height};
	};
	auto near = [](std::pair<float, float> a, float first, float second) { return std::abs(a.first - first) < 1e-3f and std::abs(a.second - second) < 1e-3f; };
	CHECK(near(height(body_posture::floor, {0.15f}), 0.15f, 0.15f) and near(height(body_posture::floor, {0}), 0, 0));
	CHECK(near(height(body_posture::floor, {0.9f}), 0.25f, 0.25f) and near(height(body_posture::floor, {0.01f}), 0.05f, 0.05f));
	CHECK(near(height(body_posture::floor, {0, 0.15f}), 0.066f, 0.15f) and near(height(body_posture::floor, {0, 0}), 0, 0));
	CHECK(near(height(body_posture::chair, {0.15f}), 0, 0) and near(height(body_posture::all_fours, {0}), 0.13f, 0.13f));

	for (auto posture: {body_posture::chair, body_posture::floor, body_posture::lying_back, body_posture::lying_front, body_posture::lying_side, body_posture::all_fours})
	{
		for (const auto & pose: {made(posture, {0}, 0, "Una pose ñ 🦶", "Alguien"), made(posture, {0, 1, 2, 3}, 0.75, "Animada")})
		{
			const auto code = pose.code();
			CHECK(code.starts_with("FBT1-"));
			CHECK(close(custom_pose::from_code(code), pose));
			CHECK(custom_pose::from_code(code).code() == code);
			CHECK(close(custom_pose::from_json(json(pose)), pose));
			const auto found = custom_pose::read(":fbt_chair: **Pose** [ver](<https://x.test/#p=" + code + ">)\n```\n" + code + "\n```\n");
			CHECK(found.size() == 1 and close(found[0], pose));
			CHECK(custom_pose::read(code + " " + made(posture, {1}, 0, "Otra").code()).size() == 2);

			int unnoticed = 0;
			for (size_t i = 5; i < code.size(); ++i)
			{
				auto changed = code;
				changed[i] = changed[i] == 'A' ? 'B' : 'A';
				unnoticed += error([&] { custom_pose::from_code(changed); }).empty() and i + 1 < code.size();
			}
			CHECK(unnoticed == 0);
			CHECK(not error([&] { custom_pose::from_code(code.substr(0, code.size() / 2)); }).empty());
		}
	}
	auto longest = made(body_posture::floor, std::vector<int>(custom_pose::max_frames, 1), 0.5, std::string(custom_pose::max_frames, 'x'));
	std::printf("código de una pose: %zu letras; de %zu fotogramas: %zu\n", made(body_posture::floor, {1}, 0, "Mi pose").code().size(), longest.frames.size(), longest.code().size());
	CHECK(longest.code().size() < 1500);
	CHECK(close(custom_pose::from_code(longest.code()), longest));

	for (const char * wrong: {"", "{}", "[]", "hola", "FBT1-", "FBT1-AAAA", "{\"titulo\": \"a\", \"postura\": \"standing\", \"pies\": []}", "{\"titulo\": 3}"})
		CHECK(not error([&] { custom_pose::read(wrong); }).empty());
	auto impossible = made(body_posture::chair, {0}, 0, "a");
	impossible.frames[0].pose.feet[0].position.x() = 3.5;
	CHECK(not error([&] { custom_pose::from_code(impossible.code()); }).empty());

	std::mt19937 random(1);
	for (int i = 0; i < 20000; ++i)
	{
		std::string text = i % 2 ? "FBT1-" : "";
		for (int n = random() % 200; n > 0; --n)
			text += char(32 + random() % 95);
		error([&] { custom_pose::read(text); });
	}
}

void test_curve()
{
	const auto pose = made(body_posture::floor, {0, 4, 6}, 0.8, "a");
	CHECK(std::abs(pose.duration() - 2.4f) < 1e-5);
	for (int i = 0; i < 3; ++i)
		CHECK(close(pose.at(i * 0.8f + 1e-5f), pose.frames[i].pose, 1e-3f));
	CHECK(close(pose.at(2.4f * 5 + 0.3f), pose.at(0.3f), 1e-3f));
	float fastest = 0;
	for (float t = 0; t < 5; t += 0.002f)
		fastest = std::max(fastest, (pose.at(t + 0.002f).feet[0].position - pose.at(t).feet[0].position).norm() / 0.002f);
	CHECK(fastest < 5);
	const auto still = made(body_posture::floor, {2}, 0, "a");
	CHECK(close(still.at(7), still.frames[0].pose, 0));
}

body_simulation::input sitting(int64_t time)
{
	const Eigen::Vector3f head(0, 0.8, 0);
	return {.time = time, .head = body_solver::pose{head, Eigen::Quaternionf::Identity()}, .hands = {body_solver::pose{head + Eigen::Vector3f(-0.3, -0.35, -0.25), Eigen::Quaternionf::Identity()}, body_solver::pose{head + Eigen::Vector3f(0.3, -0.35, -0.25), Eigen::Quaternionf::Identity()}}};
}

void test_body()
{
	const auto directory = fs::temp_directory_path() / ("fbt-poses-ñ-" + std::to_string(std::random_device{}()));
	fs::create_directories(directory);
	auto write = [&](const char * name, const std::string & text) { std::ofstream(directory / name, std::ios::binary) << text; };
	const auto animated = made(body_posture::floor, {0, 6}, 1.2, "Piernas inquietas");
	write("animada.txt", ":fbt_floor: **Piernas inquietas**\n```\n" + animated.code() + "\n```");
	write("quieta.json", json(made(body_posture::floor, {3}, 0, "De rodillas")));
	write("rota.json", "{");
	write("otra cosa.png", "x");

	settings s;
	s.language = "es";
	s.user_height = 1.7;
	s.poses[body_posture::floor] = "Piernas inquietas";
	body_simulation body(directory, {});
	messages.clear();
	body.load_poses(directory);
	body.apply(s);
	CHECK(messages.find("Pose propia: «Piernas inquietas», en el suelo, animada: 2 fotogramas en 2.4 s") != std::string::npos);
	CHECK(messages.find("rota.json") != std::string::npos);
	CHECK(messages.find("otra cosa") == std::string::npos);
	messages.clear();
	body.load_poses(directory);
	CHECK(messages.empty());

	constexpr int64_t step = 11'111'111;
	int64_t time = 1'000'000'000;
	auto play = [&](float seconds) {
		struct
		{
			float moved = 0, fastest = 0;
			body_posture posture{};
		} res;
		Eigen::Vector3f first = Eigen::Vector3f::Zero(), last = first;
		for (int i = 0; i < seconds * 90; ++i, time += step)
		{
			const auto out = body.update(sitting(time));
			const Eigen::Vector3f foot = out->joints[body_solver::right_foot].position;
			CHECK(foot.allFinite());
			if (i == 0)
				first = last = foot;
			res.moved = std::max(res.moved, (foot - first).norm());
			res.fastest = std::max(res.fastest, (foot - last).norm() * 90);
			last = foot;
			res.posture = out->posture;
		}
		return res;
	};
	play(4);
	const auto moving = play(5);
	std::printf("animación: el pie se mueve %.0f cm, como mucho a %.1f m/s\n", moving.moved * 100, moving.fastest);
	CHECK(moving.posture == body_posture::floor);
	CHECK(moving.moved > 0.1f and moving.fastest < 3.f);

	std::printf("  recorrido de la pose: %.0f cm\n", (animated.frames[1].pose.feet[1].position - animated.frames[0].pose.feet[1].position).norm() * 0.51f * 170);

	s.poses[body_posture::floor] = "De rodillas";
	body.apply(s);
	play(4);
	CHECK(play(3).moved < 0.02f);

	s.poses[body_posture::floor] = animated.code();
	body.apply(s);
	play(4);
	CHECK(play(3).moved > 0.1f);
	messages.clear();
	s.poses[body_posture::chair] = animated.code();
	body.apply(s);
	CHECK(messages.find("es una pose en el suelo, no en una silla") != std::string::npos);
	s.poses[body_posture::chair] = "FBT1-roto";
	body.apply(s);
	CHECK(messages.find("cópialo otra vez") != std::string::npos);
	s.poses.erase(body_posture::chair);

	s.poses[body_posture::floor] = "Nueva";
	body.apply(s);
	play(4);
	CHECK(play(2).moved < 0.02f);
	write("nueva.json", json(made(body_posture::floor, {1, 2}, 0.9, "Nueva")));
	body.load_poses(directory);
	play(4);
	CHECK(play(3).moved > 0.1f);
	fs::remove(directory / "nueva.json");
	body.load_poses(directory);
	play(4);
	CHECK(play(2).moved < 0.02f);

	write("quieta 2.json", json(made(body_posture::floor, {5}, 0, "De rodillas")));
	body.load_poses(directory);
	messages.clear();
	s.poses[body_posture::floor] = "De rodillas (2)";
	body.apply(s);
	CHECK(messages.empty());
	fs::remove_all(directory);
}
int index_of(body_posture posture, std::string_view title)
{
	body_poses poses;
	poses.load({}, {});
	const auto titles = poses.titles(posture);
	const auto it = std::ranges::find(titles, title);
	CHECK(it != titles.end());
	return it == titles.end() ? 0 : int(it - titles.begin());
}

void hold_knees(custom_pose & pose, const custom_pose & from)
{
	for (auto & frame: pose.frames)
	{
		for (int side = 0; side < 2; ++side)
		{
			auto & foot = frame.pose.feet[side];
			const Eigen::Vector3f knee = *from.frames[0].pose.feet[side].knee;
			foot.position += knee - *foot.knee;
			foot.knee = knee;
		}
	}
}

void test_postures()
{
	struct place
	{
		body_posture posture;
		Eigen::Vector3f head;
		Eigen::Quaternionf turn;
	};
	const auto pitch = [](float degrees) { return Eigen::Quaternionf(Eigen::AngleAxisf(degrees * 0.0174533f, Eigen::Vector3f::UnitX())); };
	const auto roll = [](float degrees) { return Eigen::Quaternionf(Eigen::AngleAxisf(degrees * 0.0174533f, Eigen::Vector3f::UnitZ())); };
	for (const auto & [posture, head, turn]: {
	             place{body_posture::chair, {0, 1.2, 0}, pitch(0)},
	             place{body_posture::floor, {0, 0.8, 0}, pitch(0)},
	             place{body_posture::lying_back, {0, 0.2, 0}, pitch(80)},
	             place{body_posture::lying_front, {0, 0.25, 0}, pitch(-60)},
	             place{body_posture::lying_side, {0, 0.25, 0}, roll(85)},
	             place{body_posture::all_fours, {0, 0.62, 0}, pitch(-35)},
	     })
	{
		const auto place_of = [&](const custom_pose & pose, float from, auto && each) {
			settings s;
			s.user_height = 1.7;
			s.posture = posture;
			s.poses[posture] = pose.code();
			body_simulation body({}, {});
			body.apply(s);
			for (int i = 0; i < (from + 5) * 90; ++i)
			{
				const int64_t time = 1'000'000'000 + i * 11'111'111ll;
				const Eigen::Vector3f side = turn * Eigen::Vector3f(0.3, 0, 0);
				Eigen::Vector3f left = head - side + Eigen::Vector3f(0, -0.3, -0.2), right = head + side + Eigen::Vector3f(0, -0.3, -0.2);
				left.y() = std::max(left.y(), 0.05f);
				right.y() = std::max(right.y(), 0.05f);
				const auto out = body.update({.time = time, .head = body_solver::pose{head, turn}, .hands = {body_solver::pose{left, Eigen::Quaternionf::Identity()}, body_solver::pose{right, Eigen::Quaternionf::Identity()}}});
				CHECK(i < 90 or out->posture == posture);
				if (i > from * 90)
					each(out->joints[body_solver::right_foot].position, out->joints[body_solver::left_foot].position);
			}
		};
		if (posture != body_posture::all_fours and posture != body_posture::chair)
		{
			const auto pose = made(posture, {0}, 0, "Quieta");
			float wrong = 0;
			Eigen::Vector3f apart = Eigen::Vector3f::Zero();
			place_of(pose, 6, [&](const auto & right, const auto & left) { apart = right - left; });
			const auto & feet = pose.frames[0].pose.feet;
			wrong = std::abs(apart.norm() - (feet[1].position - feet[0].position).norm() * 0.51f * 1.7f);
			CHECK(wrong < 0.05f);
			std::printf("%-12s entre los pies, %.1f cm de diferencia con la pose\n", std::string(magic_enum::enum_name(posture)).c_str(), wrong * 100);
		}
		const std::array chosen{0, index_of(posture, posture == body_posture::floor or posture == body_posture::lying_back or posture == body_posture::chair ? "SP - Cute" : posture == body_posture::lying_front ? "SP - Dreamy" : posture == body_posture::lying_side ? "SP - Siren" : "SP - Puppy")};
		std::array<std::array<Eigen::Vector3f, 2>, 2> still;
		for (int i = 0; i < 2; ++i)
		{
			auto pose = made(posture, {chosen[i]}, 0, "Quieta");
			pose.frames[0].pose.idle = body_pose::motion::none;
			if (posture == body_posture::all_fours)
				hold_knees(pose, made(posture, {0}, 0, ""));
			place_of(pose, 6, [&](const auto & right, const auto & left) { still[i] = {right, left}; });
		}

		float worst = 0, fastest = 0, jump = 0;
		auto animated = made(posture, {chosen[0], chosen[1]}, 1.2, "Animada");
		if (posture == body_posture::all_fours)
			hold_knees(animated, made(posture, {0}, 0, ""));
		std::array<std::array<float, 2>, 2> closest{std::array{9.f, 9.f}, {9.f, 9.f}};
		std::optional<std::array<Eigen::Vector3f, 2>> last;
		std::array<Eigen::Vector3f, 2> speed{Eigen::Vector3f::Zero(), Eigen::Vector3f::Zero()};
		int count = 0;
		place_of(animated, 6, [&](const Eigen::Vector3f & right, const Eigen::Vector3f & left) {
			const std::array now{right, left};
			for (int foot = 0; foot < 2; ++foot)
			{
				for (int i = 0; i < 2; ++i)
					closest[i][foot] = std::min(closest[i][foot], (now[foot] - still[i][foot]).norm());
				if (not last)
					continue;
				const Eigen::Vector3f v = (now[foot] - (*last)[foot]) * 90;
				fastest = std::max(fastest, v.norm());
				if (count > 1)
					jump = std::max(jump, (v - speed[foot]).norm() / 90);
				speed[foot] = v;
			}
			++count;
			last = now;
		});
		for (const auto & i: closest)
			worst = std::max({worst, i[0], i[1]});
		std::printf("%-12s recorre %4.1f y %4.1f cm, se queda a %.1f cm de sus poses, como mucho a %.1f m/s, saltos de %.1f mm\n", std::string(magic_enum::enum_name(posture)).c_str(), (still[0][0] - still[1][0]).norm() * 100, (still[0][1] - still[1][1]).norm() * 100, worst * 100, fastest, jump * 1000);
		CHECK(worst < 0.03f);
		CHECK(fastest < 3.2f);
		CHECK(jump < (posture == body_posture::floor ? 0.03f : 0.005f));
	}
}
}

int main(int argc, char ** argv)
{
	set_language("es");
	set_log([](log_level, std::string_view text) { messages += std::string(text) + "\n"; });
	if (argc > 1)
	{
		std::ifstream file(argv[1], std::ios::binary);
		for (std::string line; std::getline(file, line);)
		{
			const auto split = line.find('\t');
			const auto from_page = custom_pose::from_code(line.substr(0, split)), from_file = custom_pose::from_json(line.substr(split + 1));
			CHECK(close(from_page, from_file));
			CHECK(from_page.code() == line.substr(0, split));
			std::printf("%s", from_page.title.c_str());
			for (int i = 0; i < 7; ++i)
			{
				const auto p = from_page.at(i * 0.37f);
				std::printf(" %.4f %.4f %.4f %.4f", p.hip_pitch, p.feet[0].position.x(), p.feet[1].knee->y(), std::abs(p.feet[1].orientation.w()));
			}
			std::puts("");
		}
		return failures ? 1 : 0;
	}
	test_formats();
	test_curve();
	test_body();
	test_postures();
	set_log({});
	return finish();
}
