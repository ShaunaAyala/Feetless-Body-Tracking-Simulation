#pragma once

#include <functional>

#include "shauna/fbt/simulation/core/body_solver.h"

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace scenes
{
using namespace shauna::fbt::simulation;
using posture = body_posture;
using vec3 = Eigen::Vector3f;
using quat = Eigen::Quaternionf;
using S = body_solver;

constexpr float height = 1.777;

inline quat look(float yaw, float pitch, float roll)
{
	constexpr float deg = std::numbers::pi_v<float> / 180;
	return quat(Eigen::AngleAxisf(yaw * deg, vec3::UnitY()) * Eigen::AngleAxisf(pitch * deg, vec3::UnitX()) * Eigen::AngleAxisf(-roll * deg, vec3::UnitZ()));
}

struct key
{
	float time;
	vec3 neck;
	float yaw = 0, pitch = 0, roll = 0;
	vec3 left{-0.22, -0.45, -0.26}, right{0.22, -0.45, -0.26};
	float body_yaw = 0;
	float turn = 0;
};

struct expected
{
	float from, to;
	posture value;
};

struct scene
{
	const char * id;
	const char * title;
	std::vector<key> keys;
	std::vector<expected> postures;
	std::function<vec3(float)> movement{};
	bool dance = false;

	float duration() const
	{
		return keys.back().time;
	}

	void apply(float t, S::input & in) const
	{
		size_t i = 1;
		while (i + 1 < keys.size() and keys[i].time < t)
			++i;
		const auto &a = keys[i - 1], &b = keys[i];
		const float x = std::clamp((t - a.time) / (b.time - a.time), 0.f, 1.f), k = x * x * (3 - 2 * x);
		vec3 neck = a.neck + (b.neck - a.neck) * k;
		if (movement)
			neck += movement(t);
		neck += 0.003 * vec3(std::sin(1.9 * t) + 0.6 * std::sin(4.3 * t + 1), 0.4 * std::sin(1.3 * t), std::sin(1.5 * t + 2) + 0.5 * std::sin(3.7 * t));
		quat head = look(a.yaw, a.pitch, a.roll).slerp(k, look(b.yaw, b.pitch, b.roll)) * look(1.2 * std::sin(1.1 * t), 1.5 * std::sin(0.8 * t + 1), std::sin(0.9 * t));
		const quat turned(Eigen::AngleAxisf(-(a.turn + (b.turn - a.turn) * k) * std::numbers::pi_v<float> / 180, vec3::UnitZ()));
		head = turned * head;
		in.head = {neck + head * vec3(0, 0.058, -0.046) * height, head};
		in.dance = dance;
		const quat body = turned * look(a.body_yaw, 0, 0).slerp(k, look(b.body_yaw, 0, 0));
		in.hands = {
		        S::pose{neck + body * (a.left + (b.left - a.left) * k), body},
		        S::pose{neck + body * (a.right + (b.right - a.right) * k), body},
		};
	}
};

inline std::vector<scene> all()
{
	const vec3 stand{0, 1.565, 0}, seat{0, 1.12, 0.37}, back{0, 1.07, 0.52}, desk{0, 1.05, 0.2}, ground{0, 0.71, 0.2};
	const vec3 belly_l{-0.12, 0.1, -0.4}, belly_r{0.12, 0.1, -0.4};
	std::vector<scene> res;

	res.push_back({
	        .id = "silla",
	        .title = "Sentarse en una silla",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {1.6, {0, 1.33, -0.04}, 0, -15},
	                {2.5, seat},
	                {3.3, seat},
	                {4.2, back, 0, 5},
	                {5.5, back, 40, 0},
	                {6.7, back, -40, 0},
	                {7.6, desk, 0, -20, 0, {-0.2, -0.32, -0.4}, {0.2, -0.32, -0.4}},
	                {9, desk, 0, -20, 0, {-0.2, -0.32, -0.4}, {0.2, -0.32, -0.4}},
	                {10, seat},
	                {11, seat},
	                {11.6, {0, 1.25, 0.05}, 0, -20},
	                {12.3, stand + vec3(0, 0, 0.02)},
	                {14, stand + vec3(0, 0, 0.02)},
	        },
	        .postures = {{0, 1.6, posture::standing}, {3.2, 11.3, posture::chair}, {12.6, 14, posture::standing}},
	});

	res.push_back({
	        .id = "agacharse",
	        .title = "Agacharse y recoger algo",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2, {0, 1.2, -0.03}},
	                {3.5, {0, 1.2, -0.03}, 25},
	                {4.3, {0, 0.93, -0.06}, 0, -5},
	                {6.5, {0, 0.93, -0.06}, -25, -10},
	                {7.5, stand},
	                {8.5, stand},
	                {9.4, {0, 1.0, -0.42}, 0, -70, 0, {-0.2, -0.4, -0.2}, {0.15, -0.7, -0.15}},
	                {11, {0, 0.95, -0.42}, 0, -75, 0, {-0.2, -0.4, -0.2}, {0.15, -0.75, -0.15}},
	                {12, stand},
	                {13, stand},
	        },
	        .postures = {{0, 13, posture::standing}},
	});

	res.push_back({
	        .id = "suelo",
	        .title = "Sentarse en el suelo",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.2, {0, 1, 0.02}, 0, -20},
	                {3.2, ground, 0, 0, 0, {-0.24, -0.4, -0.2}, {0.24, -0.4, -0.2}},
	                {4.5, ground, 35, 0, 0, {-0.24, -0.4, -0.2}, {0.24, -0.4, -0.2}},
	                {6, ground, -35, 0, 0, {-0.24, -0.4, -0.2}, {0.24, -0.4, -0.2}},
	                {7, ground + vec3(0, 0, 0.12), 0, 45, 0, {-0.3, -0.55, 0.15}, {0.3, -0.55, 0.15}},
	                {8.5, ground + vec3(0, 0, 0.12), 0, 45, 0, {-0.3, -0.55, 0.15}, {0.3, -0.55, 0.15}},
	                {9.5, ground},
	                {10.5, ground},
	                {11.3, {0, 1, -0.05}, 0, -20},
	                {12.2, stand},
	                {13.5, stand},
	        },
	        .postures = {{0, 1.8, posture::standing}, {4.2, 10.4, posture::floor}, {12.6, 13.5, posture::standing}},
	});

	const vec3 on_back{0, 0.15, 0.78};
	res.push_back({
	        .id = "boca_arriba",
	        .title = "Acostarse boca arriba",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.8, ground},
	                {3.8, ground},
	                {5.2, on_back, 0, 82, 0, belly_l, belly_r},
	                {7, on_back, 0, 82, 0, belly_l, belly_r},
	                {8, on_back + vec3(0, 0.06, 0), 0, 45, 0, {-0.12, 0.32, -0.25}, {0.12, 0.32, -0.25}},
	                {10, on_back + vec3(0, 0.06, 0), 0, 45, 0, {-0.12, 0.32, -0.25}, {0.12, 0.32, -0.25}},
	                {11, on_back, 0, 60, 45, belly_l, belly_r},
	                {12.5, on_back, 0, 60, -45, belly_l, belly_r},
	                {13.5, on_back, 0, 82, 0, belly_l, belly_r},
	                {14, on_back, 0, 82, 0, belly_l, belly_r},
	                {15.3, ground},
	                {16.5, ground},
	                {18, stand},
	                {19, stand},
	        },
	        .postures = {{0, 1.6, posture::standing}, {5.8, 14, posture::lying_back}, {18.4, 19, posture::standing}},
	});

	const vec3 prone{0, 0.17, -0.75}, elbows{0, 0.38, -0.68};
	res.push_back({
	        .id = "boca_abajo",
	        .title = "Acostarse boca abajo",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.4, {0, 0.95, -0.1}, 0, -25},
	                {3.4, {0, 0.6, -0.5}, 0, -30, 0, {-0.22, -0.5, -0.15}, {0.22, -0.5, -0.15}},
	                {4.4, elbows, 0, -8, 0, {-0.18, -0.3, -0.22}, {0.18, -0.3, -0.22}},
	                {7, elbows, 20, -5, 0, {-0.18, -0.3, -0.22}, {0.18, -0.3, -0.22}},
	                {8.2, prone, 0, -70, 0, {-0.3, -0.1, -0.15}, {0.3, -0.1, -0.15}},
	                {11, prone, 0, -70, 0, {-0.3, -0.1, -0.15}, {0.3, -0.1, -0.15}},
	                {12.2, {0, 0.6, -0.5}, 0, -30, 0, {-0.22, -0.5, -0.15}, {0.22, -0.5, -0.15}},
	                {13.2, {0, 0.95, -0.1}, 0, -25},
	                {14.4, stand},
	                {15.5, stand},
	        },
	        .postures = {{0, 1.8, posture::standing}, {5.2, 11, posture::lying_front}, {14.8, 15.5, posture::standing}},
	});

	const vec3 side{0.62, 0.22, 0.2}, front_l{-0.12, 0.08, -0.32}, front_r{0.02, -0.12, -0.3};
	res.push_back({
	        .id = "de_lado",
	        .title = "Acostarse de lado y girar",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.8, ground},
	                {3.8, ground},
	                {5.2, side, 0, 0, 80, front_l, front_r},
	                {7, side, 0, 0, 80, front_l, front_r},
	                {8, side, 0, 8, 48, front_l, front_r},
	                {10, side, 0, 8, 48, front_l, front_r},
	                {11, side, 0, 0, 80, front_l, front_r},
	                {12.5, side - vec3(0, 0.07, 0), 90, 82, 0, {0.12, 0.12, -0.4}, {-0.12, 0.12, -0.4}, 90},
	                {15, side - vec3(0, 0.07, 0), 90, 82, 0, {-0.12, 0.12, -0.4}, {0.12, 0.12, -0.4}, 90},
	                {16.5, side, 180, 0, -80, {-0.02, -0.12, -0.3}, {0.12, 0.08, -0.32}, 180},
	                {19, side, 180, 0, -78, {-0.02, -0.12, -0.3}, {0.12, 0.08, -0.32}, 180},
	                {20.4, {0.05, 0.71, 0.1}, 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {21.5, {0.05, 0.71, 0.1}, 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {23, {0.05, 1.565, 0}, 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {24, {0.05, 1.565, 0}, 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	        },
	        .postures = {{0, 1.6, posture::standing}, {6, 11, posture::lying_side}, {13.4, 15, posture::lying_back}, {17.4, 19, posture::lying_side}, {23.4, 24, posture::standing}},
	});

	res.push_back({
	        .id = "cadera",
	        .title = "Baile de cadera",
	        .keys = {
	                {0, stand},
	                {3, stand, 0, 0, 0, {-0.3, -0.3, -0.2}, {0.3, -0.3, -0.2}},
	                {11, stand, 0, 0, 0, {-0.28, 0.05, -0.2}, {0.28, 0.05, -0.2}},
	                {16, stand, 0, 0, 0, {-0.3, -0.3, -0.2}, {0.3, -0.3, -0.2}},
	                {17, stand},
	        },
	        .postures = {{0, 17, posture::standing}},
	        .movement = [](float t) -> vec3 {
		        const float w = 2 * std::numbers::pi_v<float>;
		        const float on = std::clamp(std::min(t - 1, 15.5f - t), 0.f, 1.f);
		        auto between = [t](float a, float b) { return std::clamp(std::min(t - a, b - t) * 2, 0.f, 1.f); };
		        const float quick = std::sin(w * 1.5 * t), slow = std::sin(w * 0.9 * t);
		        return on * (between(0, 6) * vec3(0.03 * slow, -0.012 * slow * slow, 0) +
		                     between(6, 11) * vec3(0.03 * std::sin(w * 0.8 * t), -0.01, 0.028 * std::cos(w * 0.8 * t)) +
		                     between(11, 20) * vec3(0.028 * quick, -0.012 * quick * quick, 0));
	        },
	});

	res.push_back({
	        .id = "mirar_atras",
	        .title = "Mirar atrás desde la silla",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.2, seat},
	                {2.9, back},
	                {4, back},
	                {5, back + vec3(0.02, 0, 0), 130, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 60},
	                {7.5, back + vec3(0.02, 0, 0), 130, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 60},
	                {8.5, back},
	                {9.5, back + vec3(-0.02, 0, 0), -130, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, -60},
	                {12, back + vec3(-0.02, 0, 0), -130, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, -60},
	                {13, back},
	                {14, back},
	        },
	        .postures = {{0, 1.5, posture::standing}, {4, 14, posture::chair}},
	});

	{
		const vec3 lean{0, 1.17, -0.25}, low{0, 0.98, -0.1};
		const vec3 knee_l{-0.2, -0.58, -0.02}, knee_r{0.2, -0.58, -0.02}, low_l{-0.22, -0.42, -0.25}, low_r{0.22, -0.42, -0.25};
		const vec3 up_l{-0.15, 0.5, -0.1}, up_r{0.15, 0.5, -0.1};
		res.push_back({
		        .id = "twerk",
		        .title = "Twerk",
		        .keys = {
		                {0, stand},
		                {1, stand},
		                {2.2, lean, 0, 10, 0, knee_l, knee_r},
		                {7, lean, 0, 10, 0, knee_l, knee_r},
		                {8, low, 0, 0, 0, low_l, low_r},
		                {11, low, 0, 0, 0, low_l, low_r},
		                {11.6, low, 0, 0, 0, up_l, up_r},
		                {15, low, 0, 0, 0, up_l, up_r},
		                {16.2, stand},
		                {19, stand},
		        },
		        .postures = {{0, 19, posture::standing}},
		        .movement = [](float t) -> vec3 {
			        const float w = 2 * std::numbers::pi_v<float>;
			        const float on = std::clamp(std::min(t - 2.6f, 15 - t), 0.f, 1.f), side = std::clamp(std::min(t - 4.8f, 7 - t), 0.f, 1.f);
			        return on * (0.015f * std::sin(w * 2 * t) * vec3(0, 1, 0.4) + side * vec3(0.03 * std::sin(w * 0.8 * t), 0, 0));
		        },
		        .dance = true,
		});
	}

	res.push_back({
	        .id = "pies",
	        .title = "Caminar, girar y pasos de lado",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {3, stand + vec3(0, 0, -1.6)},
	                {3.6, stand + vec3(0, 0, -1.6)},
	                {5.2, stand + vec3(0, 0, -1.6), 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {6, stand + vec3(0, 0, -1.6), 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {7.6, stand + vec3(-1, 0, -1.6), 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {9.2, stand + vec3(0, 0, -1.6), 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {11, stand + vec3(0.1, 0, -0.3), 180, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 180},
	                {12.6, stand + vec3(0.1, 0, -0.3), 45, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 45},
	                {13.6, stand + vec3(0, 0, 0), 0},
	                {15, stand},
	        },
	        .postures = {{0, 15, posture::standing}},
	});

	res.push_back({
	        .id = "pecho",
	        .title = "Brazos, pecho y hombros",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2, stand, 0, 0, 0, {-0.2, -0.45, -0.2}, {0.12, -0.1, -0.68}},
	                {3, stand, 0, 0, 0, {-0.2, -0.45, -0.2}, {0.12, -0.1, -0.68}},
	                {4, stand, 0, 0, 0, {-0.12, -0.1, -0.68}, {0.2, -0.45, -0.2}},
	                {5, stand, 0, 0, 0, {-0.12, -0.1, -0.68}, {0.2, -0.45, -0.2}},
	                {6, stand, 0, 0, 0, {-0.24, -0.6, -0.1}, {0.25, 0.5, -0.05}},
	                {7, stand, 0, 0, 0, {-0.24, -0.6, -0.1}, {0.25, 0.5, -0.05}},
	                {8, stand, 0, 0, 0, {-0.25, 0.5, -0.05}, {0.25, 0.5, -0.05}},
	                {9, stand, 0, 0, 0, {-0.25, 0.5, -0.05}, {0.25, 0.5, -0.05}},
	                {10, stand, 0, 0, 0, {-0.83, -0.12, 0}, {0.83, -0.12, 0}},
	                {11.5, stand, 0, 0, 0, {-0.83, -0.12, 0}, {0.83, -0.12, 0}},
	                {12.5, stand, 0, 0, 0, {-0.22, -0.72, -0.03}, {0.22, -0.72, -0.03}},
	                {13.5, stand, 0, 0, 0, {-0.22, -0.72, -0.03}, {0.22, -0.72, -0.03}},
	        },
	        .postures = {{0, 13.5, posture::standing}},
	});

	res.push_back({
	        .id = "tpose",
	        .title = "Calibrar en VRChat",
	        .keys = {
	                {0, stand},
	                {8, stand},
	        },
	        .postures = {{0, 8, posture::standing}},
	});

	res.push_back({
	        .id = "cama",
	        .title = "Acostarse en la cama y moverse",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2.5, seat},
	                {4, seat},
	                {5.6, {0.55, 0.62, 0.5}, 0, 5, 78, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {8, {0.55, 0.62, 0.5}, 0, 5, 78, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {9, {0.53, 0.72, 0.48}, 10, 10, 29, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {13, {0.53, 0.72, 0.48}, -10, 10, 27, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {14, {0.55, 0.62, 0.5}, 0, 5, 78, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {16, {0.55, 0.62, 0.5}, 0, 40, 75, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {18, {0.55, 0.62, 0.5}, 0, -30, 75, {-0.1, 0.04, -0.35}, {0.05, -0.06, -0.33}},
	                {19.5, seat},
	                {21, seat},
	                {22.5, stand},
	                {23.5, stand},
	        },
	        .postures = {{3.2, 4, posture::chair}, {6.4, 18, posture::lying_side}, {20.4, 21, posture::chair}, {23, 23.5, posture::standing}},
	});

	res.push_back({
	        .id = "inclinarse",
	        .title = "Inclinarse sin mover los pies",
	        .keys = {
	                {0, stand},
	                {1, stand},
	                {2, stand + vec3(0.14, -0.02, 0), 0, 0, 12},
	                {3, stand + vec3(0.14, -0.02, 0), 0, 0, 12},
	                {4.4, stand + vec3(-0.14, -0.02, 0), 0, 0, -12},
	                {5.4, stand + vec3(-0.14, -0.02, 0), 0, 0, -12},
	                {6.6, stand + vec3(0, -0.12, -0.32), 0, -20},
	                {8, stand + vec3(0, -0.12, -0.32), 0, -20},
	                {9.2, stand},
	                {10.5, stand},
	        },
	        .postures = {{0, 10.5, posture::standing}},
	});

	{
		const vec3 low{0, 0.985, 0.6}, resting_l{-0.17, -0.42, -0.27}, resting_r{0.17, -0.42, -0.27};
		res.push_back({
		        .id = "silla_baja",
		        .title = "Tu silla, con las manos en las piernas",
		        .keys = {
		                {0, stand},
		                {1.5, stand},
		                {2.1, {0, 1.34, 0.08}, 0, -20, 0, {-0.2, -0.5, -0.2}, {0.2, -0.5, -0.2}},
		                {3, {0, 1.0, 0.5}, 0, -5, 0, resting_l, resting_r},
		                {4, {0, 1.0, 0.5}, 0, -5, 0, resting_l, resting_r},
		                {5, low + vec3(0, 0, 0.08), 0, 8, 0, resting_l, resting_r},
		                {8, low + vec3(0, 0, 0.08), 10, 8, 0, resting_l, resting_r},
		                {9.5, low + vec3(0, -0.07, 0.02), -10, 0, 0, resting_l, resting_r},
		                {12, low + vec3(0, -0.07, 0.02), 10, 0, 0, resting_l, resting_r},
		                {13, low + vec3(0, 0, 0.08), 0, 8, 0, resting_l, resting_r},
		                {15, low + vec3(0, 0, 0.08), 0, 8, 0, resting_l, resting_r},
		                {15.7, {0, 1.15, 0.2}, 0, -20},
		                {16.5, stand},
		                {18, stand},
		        },
		        .postures = {{0, 1.8, posture::standing}, {3.7, 15.2, posture::chair}, {16.9, 18, posture::standing}},
		        .dance = true,
		});
		const vec3 sat{0, 0.61, 0.45}, cushion{0, 0.41, 0.85}, down{0, 0.24, 0.98};
		res.push_back({
		        .id = "suelo_real",
		        .title = "Tu suelo: sentarse y recostarse",
		        .keys = {
		                {0, stand},
		                {1.5, stand},
		                {2.6, {0, 1.0, 0.1}, 0, -20, 0, {-0.24, -0.45, -0.2}, {0.24, -0.45, -0.2}},
		                {3.6, sat, 0, 5, 0, {-0.2, -0.4, -0.25}, {0.2, -0.4, -0.25}},
		                {7, sat, 15, 0, 0, {-0.2, -0.4, -0.25}, {0.2, -0.4, -0.25}},
		                {8.4, cushion, 0, 8, 0, {-0.2, -0.12, -0.35}, {0.2, -0.12, -0.35}},
		                {11, cushion, 0, 20, 10, {-0.2, -0.12, -0.35}, {0.2, -0.12, -0.35}},
		                {12, down, 0, 40, 0, {-0.15, 0.08, -0.35}, {0.15, 0.08, -0.35}},
		                {14, down, 0, 40, 0, {-0.15, 0.08, -0.35}, {0.15, 0.08, -0.35}},
		                {15.2, sat, 0, 0, 0, {-0.2, -0.4, -0.25}, {0.2, -0.4, -0.25}},
		                {16.5, sat, 0, 0, 0, {-0.2, -0.4, -0.25}, {0.2, -0.4, -0.25}},
		                {18, stand},
		                {19, stand},
		        },
		        .postures = {{0, 2.2, posture::standing}, {4.5, 7.5, posture::floor}, {9.6, 14, posture::lying_back}, {15.9, 16.4, posture::floor}, {18.4, 19, posture::standing}},
		        .dance = true,
		});
		const vec3 on_seat{0, 1.18, 0.35}, on_floor{0, 0.66, 0.35}, on_back{0, 0.17, 0.9};
		res.push_back({
		        .id = "silla_quieta",
		        .title = "Recostarse, inclinarse y escurrirse en la silla",
		        .keys = {{0, stand}, {1, stand}, {2, on_seat}, {4.5, on_seat}, {5.2, {0, 1.14, 0.52}, 0, 4}, {7.7, {0, 1.14, 0.52}, 0, 4}, {8.4, {0, 1.08, 0.15}, 0, -15}, {10.9, {0, 1.08, 0.15}, 0, -15}, {11.6, {0, 1.18, 0.38}}, {13.1, {0, 1.18, 0.38}}, {14.1, {0, 1, 0.45}}, {16.6, {0, 1, 0.45}}, {17.3, {0, 0.95, 0.62}, 0, 5}, {19.8, {0, 0.95, 0.62}, 0, 5}, {20.8, stand}, {22, stand}},
		        .postures = {{0, 1.2, posture::standing}, {2.2, 19.8, posture::chair}, {21.2, 22, posture::standing}},
		});
		res.push_back({
		        .id = "suelo_quieto",
		        .title = "Echarse atrás e inclinarse en el suelo",
		        .keys = {{0, stand}, {1, stand}, {2.6, {0, 0.8, 0.25}}, {5.6, {0, 0.8, 0.25}}, {6.4, on_floor}, {9.4, on_floor}, {10.2, {0, 0.6, 0.55}, 0, 5}, {13.2, {0, 0.6, 0.55}, 0, 5}, {14, {0, 0.7, 0.02}, 0, -20}, {17, {0, 0.7, 0.02}, 0, -20}, {17.8, on_floor}, {19.8, on_floor}, {21.4, stand}, {22.5, stand}},
		        .postures = {{0, 1.6, posture::standing}, {3.1, 19.8, posture::floor}, {21.6, 22.5, posture::standing}},
		});
		res.push_back({
		        .id = "acostada_quieta",
		        .title = "Girar solo la cabeza boca arriba",
		        .keys = {{0, stand}, {0.8, stand}, {2.4, on_floor}, {3.9, on_floor}, {4.9, {0, 0.42, 0.75}, 0, 25}, {7.4, {0, 0.42, 0.75}, 0, 25}, {8.2, on_back, 0, 75}, {11.2, on_back, 0, 75}, {12, {0, 0.3, 0.9}, 0, 40}, {14.2, {0, 0.3, 0.9}, 0, 40}, {15, {0.05, 0.2, 0.9}, 0, 78, 70}, {18, {0.05, 0.2, 0.9}, 0, 78, 70}, {19.2, on_back, 0, 80}, {21.2, on_back, 0, 80}, {22.6, on_floor}, {24.1, on_floor}, {25.5, stand}, {26.5, stand}},
		        .postures = {{0, 1.4, posture::standing}, {3.2, 3.9, posture::floor}, {5.8, 21.2, posture::lying_back}, {23.2, 24.1, posture::floor}, {25.8, 26.5, posture::standing}},
		});
		const vec3 sitting{0, 0.72, 0.3}, flat{0, 0.15, 0.92}, right_side{0.2, 0.24, 0.92}, left_side{-0.2, 0.24, 0.92}, belly{0.42, 0.17, 0.94}, on_l{-0.14, 0.16, -0.42}, on_r{0.14, 0.16, -0.42};
		auto lie = [&](float t, vec3 neck, float turn, float yaw = 0) { return key{t, neck, yaw, 85, 0, on_l, on_r, 0, turn}; };
		res.push_back({
		        .id = "echarse_rodar",
		        .title = "Echarse de golpe y rodar",
		        .keys = {{0, stand}, {0.8, stand}, {1.7, sitting}, lie(2.5, flat, 0), lie(4.7, flat, 0), lie(5.6, right_side, 90), lie(7.6, right_side, 90), lie(8.5, belly, 180), lie(10.5, belly, 180), lie(11.4, right_side, 90), lie(12.9, right_side, 90), lie(13.8, flat, 0), lie(15.3, flat, 0), lie(16.1, left_side, -90), lie(18.1, left_side, -90), lie(18.9, flat, 0), lie(20.1, flat, 0), {21.3, sitting}, {21.8, sitting}, {23, stand}, {24, stand}},
		        .postures = {{0, 1, posture::standing}, {2.6, 5, posture::lying_back}, {5.7, 7.7, posture::lying_side}, {8.6, 10.6, posture::lying_front}, {11.6, 13, posture::lying_side}, {13.9, 15.4, posture::lying_back}, {16.2, 18.2, posture::lying_side}, {19, 20.2, posture::lying_back}, {21.4, 21.8, posture::floor}, {23.2, 24, posture::standing}},
		});
		res.push_back({
		        .id = "mirar_tumbada",
		        .title = "Mirar a los lados boca arriba, sin rodar",
		        .keys = {{0, stand}, {0.8, stand}, {2.2, sitting}, {3, sitting}, lie(4.2, flat, 0), lie(5.5, flat, 0), {6.1, flat, 0, 85, 0, on_l, on_r, 0, 0}, {6.8, flat, -75, 15, 0, on_l, on_r, 0, 0}, {9.3, flat, -75, 15, 0, on_l, on_r, 0, 0}, lie(10, flat, 0), lie(12, flat, 0), {13.2, sitting}, {13.8, sitting}, {15.2, stand}, {16, stand}},
		        .postures = {{0, 1, posture::standing}, {2.6, 3, posture::floor}, {4.3, 5.5, posture::lying_back}, {10.2, 12.1, posture::lying_back}, {13.4, 13.8, posture::floor}, {15.4, 16, posture::standing}},
		});
		const vec3 hand_l{-0.17, -0.66, -0.1}, hand_r{0.17, -0.66, -0.1};
		res.push_back({
		        .id = "cuatro_patas",
		        .title = "A cuatro patas y bajar el pecho",
		        .keys = {{0, stand}, {1, stand}, {1.9, {0, 1.05, -0.2}, 0, -25}, {2.8, {0, 0.74, -0.55}, 0, -30, 0, hand_l, hand_r}, {4.5, {0, 0.74, -0.55}, 0, -10, 0, hand_l, hand_r}, {5.3, {0, 0.74, -0.55}, 70, -10, 0, hand_l, hand_r}, {6.3, {0, 0.74, -0.55}, 0, -10, 0, hand_l, hand_r}, {7.8, {0, 0.24, -0.58}, 0, -15, 0, {-0.22, -0.16, -0.25}, {0.22, -0.16, -0.25}}, {10, {0, 0.24, -0.58}, 0, -15, 0, {-0.22, -0.16, -0.25}, {0.22, -0.16, -0.25}}, {11.5, {0, 0.74, -0.55}, 0, -10, 0, hand_l, hand_r}, {13.5, {0, 0.74, -1.4}, 0, -10, 0, hand_l, hand_r}, {14.5, {0, 0.74, -1.4}, 0, -10, 0, hand_l, hand_r}, {16, {0, 1.2, -1.1}}, {17, stand + vec3(0, 0, -1.1)}, {18, stand + vec3(0, 0, -1.1)}},
		        .postures = {{0, 1.2, posture::standing}, {3.6, 11.4, posture::all_fours}, {13.4, 15, posture::all_fours}, {17.2, 18, posture::standing}},
		});
		res.push_back({
		        .id = "codos",
		        .title = "Boca abajo sobre los codos, con los pies arriba",
		        .keys = {{0, stand}, {1, stand}, {1.9, {0, 1.05, -0.2}, 0, -25}, {2.8, {0, 0.7, -0.5}, 0, -30, 0, hand_l, hand_r}, {4.3, {0, 0.37, -0.85}, 0, 0, 0, {-0.09, -0.1, -0.2}, {0.09, -0.1, -0.2}}, {8, {0, 0.37, -0.85}, 0, 0, 0, {-0.09, -0.1, -0.2}, {0.09, -0.1, -0.2}}, {9, {0, 0.37, -0.85}, 45, 0, 0, {-0.09, -0.1, -0.2}, {0.09, -0.1, -0.2}}, {14, {0, 0.37, -0.85}, 0, 0, 0, {-0.09, -0.1, -0.2}, {0.09, -0.1, -0.2}}, {15.5, {0, 0.7, -0.6}, 0, -20, 0, hand_l, hand_r}, {17, {0, 1.2, -0.4}}, {18, stand + vec3(0, 0, -0.4)}, {19, stand + vec3(0, 0, -0.4)}},
		        .postures = {{0, 1.2, posture::standing}, {5.2, 14.3, posture::lying_front}, {18.2, 19, posture::standing}},
		});
		res.push_back({
		        .id = "recoger",
		        .title = "Recoger algo del suelo",
		        .keys = {{0, stand}, {1, stand}, {2.2, {0, 0.95, -0.28}, 0, -50, 0, {-0.1, -0.8, -0.15}, {0.1, -0.8, -0.15}}, {3.2, {0, 0.95, -0.28}, 0, -50, 0, {-0.1, -0.8, -0.15}, {0.1, -0.8, -0.15}}, {4.4, stand}, {6, stand}},
		        .postures = {{0, 6, posture::standing}},
		});
		res.push_back({
		        .id = "cuclillas",
		        .title = "Agacharse con las manos en las piernas",
		        .keys = {
		                {0, stand},
		                {1, stand},
		                {2, {0, 1.02, -0.1}, 0, -10, 0, {-0.2, -0.42, -0.25}, {0.2, -0.42, -0.25}},
		                {5, {0, 1.02, -0.1}, 20, -10, 0, {-0.2, -0.42, -0.25}, {0.2, -0.42, -0.25}},
		                {6, stand},
		                {7, stand},
		                {8, {0, 1.2, -0.3}, 0, -25, 0, {-0.18, -0.58, -0.02}, {0.18, -0.58, -0.02}},
		                {10, {0, 1.2, -0.3}, 0, -25, 0, {-0.18, -0.58, -0.02}, {0.18, -0.58, -0.02}},
		                {11, {0, 0.78, -0.5}, 0, -25, 46, {-0.2, -0.45, -0.1}, {0.2, -0.45, -0.1}},
		                {11.5, {0, 0.78, -0.5}, 0, -25, 46, {-0.2, -0.45, -0.1}, {0.2, -0.45, -0.1}},
		                {12.5, stand},
		                {14, stand},
		        },
		        .postures = {{0, 14, posture::standing}},
		        .dance = true,
		});
		res.push_back({
		        .id = "mirar_lados",
		        .title = "Mirar a los lados y girar",
		        .keys = {
		                {0, stand},
		                {1, stand},
		                {1.6, stand, 80, 0, 0},
		                {3.6, stand, 80, 0, 0},
		                {4.2, stand},
		                {5, stand},
		                {5.6, stand, -80, 0, 0},
		                {7.6, stand, -80, 0, 0},
		                {8.2, stand},
		                {9, stand},
		                {10, stand, 95, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 95},
		                {12, stand, 95, 0, 0, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 95},
		                {13, stand},
		                {15, stand},
		        },
		        .postures = {{0, 15, posture::standing}},
		});
		res.push_back({
		        .id = "caminar",
		        .title = "Caminar y parar",
		        .keys = {
		                {0, stand},
		                {1, stand},
		                {1.9, stand + vec3(0, 0, -0.8)},
		                {3, stand + vec3(0, 0, -0.8)},
		                {4, stand + vec3(0.8, 0, -0.8)},
		                {5, stand + vec3(0.8, 0, -0.8)},
		                {6, stand + vec3(0.8, 0, 0)},
		                {7, stand + vec3(0.8, 0, 0)},
		                {8, stand + vec3(0, 0, 0)},
		                {9.5, stand},
		        },
		        .postures = {{0, 9.5, posture::standing}},
		});
	}
	return res;
}
}
