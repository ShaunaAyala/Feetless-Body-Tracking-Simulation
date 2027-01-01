#include "body_scenes.h"
#include "shauna/fbt/simulation/core/body_solver.h"
#include "shauna/fbt/simulation/core/movement_recorder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <magic_enum.hpp>
#include <numbers>
#include <set>
#include <sstream>

using namespace shauna::fbt::simulation;
using posture = body_posture;
using vec3 = Eigen::Vector3f;
using quat = Eigen::Quaternionf;
using S = body_solver;

static int failures = 0;
static const char * section = "";
#define CHECK(cond, ...)                                                   \
	do                                                                 \
	{                                                                  \
		if (not(cond))                                             \
		{                                                          \
			++failures;                                        \
			printf("FALLO línea %d (%s): %s ", __LINE__, section, #cond); \
			printf(__VA_ARGS__);                               \
			printf("\n");                                      \
		}                                                          \
	} while (0)

constexpr float deg = std::numbers::pi_v<float> / 180;
constexpr float H = 1.75;
const vec3 stand{0, 1.65, 0}, chair{0, 1.22, 0.4}, floor_sit{0, 0.82, 0.15};

static quat look(float yaw, float pitch, float roll)
{
	return quat(Eigen::AngleAxisf(yaw * deg, vec3::UnitY()) * Eigen::AngleAxisf(pitch * deg, vec3::UnitX()) * Eigen::AngleAxisf(-roll * deg, vec3::UnitZ()));
}

static vec3 front(const quat & q)
{
	return q * vec3(0, 0, -1);
}

static std::string name(posture p)
{
	return std::string(magic_enum::enum_name(p));
}

struct runner
{
	const body_poses & poses;
	S solver{poses};
	S::input in{};
	S::result last{};
	bool has_last = false;
	float max_speed = 0;
	int worst = 0;
	float worst_at = 0;

	explicit runner(const body_poses & p) :
	        poses(p)
	{
		in.time = 1'000'000'000;
	}

	void step(vec3 head, quat q)
	{
		constexpr float dt = 1 / 90.f;
		in.time += int64_t(dt * 1e9);
		in.head = {head, q};
		auto res = solver.update(in);
		for (int i = 0; i < S::joint_count; ++i)
		{
			CHECK(res.joints[i].position.allFinite() and res.joints[i].orientation.coeffs().allFinite(), "articulación %d", i);
			CHECK(std::abs(res.joints[i].orientation.norm() - 1) < 1e-3, "articulación %d", i);
			if (has_last)
			{
				const float speed = (res.joints[i].position - last.joints[i].position).norm() / dt;
				if (i >= S::left_elbow)
					CHECK(speed < 14, "codo a %.1f m/s", speed);
				else if (speed > max_speed)
				{
					max_speed = speed;
					worst = i;
					worst_at = in.time * 1e-9f - 1;
				}
			}
		}
		has_last = true;
		last = res;
	}

	void sit(vec3 head = chair, quat q = look(0, 0, 0))
	{
		move(stand, look(0, 0, 0), chair, look(0, 0, 0), 1.2, 1);
		move(chair, look(0, 0, 0), head, q, 0.6, 2);
	}

	void stay(vec3 head, quat q, float seconds)
	{
		for (float t = 0; t < seconds; t += 1 / 90.f)
			step(head, q);
	}

	void move(vec3 from, quat qf, vec3 to, quat qt, float duration, float seconds)
	{
		for (float t = 0; t < duration; t += 1 / 90.f)
		{
			const float s = t / duration, k = s * s * (3 - 2 * s);
			step(from + (to - from) * k, qf.slerp(k, qt));
		}
		stay(to, qt, seconds);
	}

	const S::pose & operator[](S::joint j) const
	{
		return last.joints[j];
	}
};

static S::skeleton upright(vec3 head, float yaw, float shoulders_yaw = NAN)
{
	const quat q = look(yaw, 0, 0), s = look(std::isnan(shoulders_yaw) ? yaw : shoulders_yaw, 0, 0);
	auto at = [&](const quat & q, float x, float y, float z) { return vec3(vec3(head.x(), head.y() - 1.65f, head.z()) + q * vec3(x, y, z)); };
	return {
	        .hips = at(q, 0, 0.95, 0.09),
	        .neck = at(q, 0, 1.5, 0.09),
	        .upper_leg = {at(q, -0.09, 0.93, 0.09), at(q, 0.09, 0.93, 0.09)},
	        .shoulder = {at(s, -0.18, 1.45, 0.09), at(s, 0.18, 1.45, 0.09)},
	        .elbow = {at(s, -0.22, 1.18, 0.12), at(s, 0.22, 1.18, 0.12)},
	};
}

static S::skeleton lying(vec3 head, vec3 towards, vec3 face)
{
	const vec3 right = (-towards).cross(-face);
	auto at = [&](float along, float side) { return vec3(head + towards * along + right * side - vec3(0, 0.03, 0)); };
	return {
	        .hips = at(0.75, 0),
	        .neck = at(0.15, 0),
	        .upper_leg = {at(0.78, -0.09), at(0.78, 0.09)},
	        .shoulder = {at(0.2, -0.18), at(0.2, 0.18)},
	        .elbow = {at(0.45, -0.25), at(0.45, 0.25)},
	};
}

static S::hand moved_hand(vec3 movement, quat rotation)
{
	const vec3 start{0.25, -0.6, -0.2};
	return {.start = {start, quat::Identity()}, .current = {start + movement, rotation}};
}

static float horizontal_distance(vec3 a, vec3 b)
{
	return std::hypot(a.x() - b.x(), a.z() - b.z());
}

static void check_body(const runner & r, float floor, const char * what)
{
	const auto & j = r.last.joints;
	for (int side = 0; side < 2; ++side)
	{
		const float shin = (j[S::left_knee + side].position - j[S::left_foot + side].position).norm();
		const float thigh = (j[S::left_knee + side].position - j[S::hip].position).norm();
		const float knee = j[S::left_knee + side].position.y(), foot = j[S::left_foot + side].position.y(), elbow = j[S::left_elbow + side].position.y();
		CHECK(std::abs(shin - 0.24 * H) < 0.04, "%s: espinilla %.2f lado %d", what, shin, side);
		CHECK(thigh > 0.36 and thigh < 0.55, "%s: muslo %.2f lado %d", what, thigh, side);
		CHECK(knee > floor - 0.01, "%s: rodilla bajo el suelo: %.2f lado %d", what, knee, side);
		CHECK(foot > floor - 0.01, "%s: pie bajo el suelo: %.2f", what, foot);
		CHECK(elbow > floor - 0.15, "%s: codo bajo el suelo: %.2f", what, elbow);
	}
	const float back = (j[S::chest].position - j[S::hip].position).norm();
	CHECK(back > 0.25 and back < 0.5, "%s: del pecho a la cadera %.2f", what, back);
	const float head = (j[S::chest].position - r.in.head.position).norm();
	CHECK(head > 0.15 and head < 0.45, "%s: del pecho a la cabeza %.2f", what, head);
}

int main(int argc, char ** argv)
{
	body_poses poses;
	poses.load(body_poses::find_standable(), {});
	const bool has_user_poses = poses.user_height.has_value();
	auto choose_poses = [&] {
		if (has_user_poses)
			return;
		for (auto [p, title]: {std::pair{posture::chair, "SP - Classic"}, {posture::floor, "SP - Long"}, {posture::lying_front, "SP - Classic"}})
		{
			const auto titles = poses.titles(p);
			poses.select(p, std::ranges::find(titles, title) - titles.begin());
		}
	};
	choose_poses();
	printf("poses: silla %zu, suelo %zu, boca arriba %zu, boca abajo %zu, de lado %zu; estatura %.3f\n",
	       poses.count(posture::chair), poses.count(posture::floor), poses.count(posture::lying_back),
	       poses.count(posture::lying_front), poses.count(posture::lying_side), poses.user_height.value_or(0));
	if (not has_user_poses)
		poses.user_height = H;

	section = "posturas";
	const vec3 back{0, 0, 1}, ahead{0, 0, -1};
	struct scenario
	{
		const char * name;
		vec3 head;
		quat rotation;
		posture expected;
		std::optional<S::skeleton> joints{};
		std::optional<float> hands{};
		std::optional<vec3> before{};
	};
	for (const auto & s: {
	             scenario{"de pie", stand, look(0, 0, 0), posture::standing},
	             scenario{"de pie mirando al techo", stand, look(0, 75, 0), posture::standing},
	             scenario{"de pie mirando al suelo", {0, 1.58, -0.1}, look(0, -75, 0), posture::standing},
	             scenario{"en una silla", chair, look(30, 0, 0), posture::chair},
	             scenario{"en una silla mirando abajo", {0, 1.12, 0.25}, look(0, -70, 0), posture::chair, {}, {}, chair},
	             scenario{"en una silla mirando al techo", chair, look(0, 60, 0), posture::chair, upright(chair, 0)},
	             scenario{"en el suelo", floor_sit, look(0, 0, 0), posture::floor},
	             scenario{"en el suelo mirando abajo", {0, 0.75, 0}, look(0, -60, 0), posture::floor},
	             scenario{"boca arriba en el suelo", {0, 0.18, 0.9}, look(0, 85, 0), posture::lying_back, {}, {}, floor_sit},
	             scenario{"boca arriba con almohada, mirando los pies", {0, 0.3, 0.8}, look(0, 35, 0), posture::lying_back, {}, {}, floor_sit},
	             scenario{"boca arriba en la cama", {0, 0.7, 1.1}, look(0, 80, 0), posture::lying_back, {}, {}, chair},
	             scenario{"boca arriba, con el esqueleto", {0, 0.35, 0.8}, look(0, 20, 0), posture::lying_back, lying({0, 0.35, 0.8}, ahead, vec3::UnitY()), {}, floor_sit},
	             scenario{"boca abajo", {0, 0.2, -0.8}, look(0, -70, 0), posture::lying_front, {}, {}, vec3(0, 0.7, -0.5)},
	             scenario{"boca abajo apoyada en los codos", {0, 0.4, -0.6}, look(0, -5, 0), posture::lying_front, lying({0, 0.4, -0.6}, back, -vec3::UnitY()), -0.3},
	             scenario{"boca abajo en los codos, sin esqueleto", {0, 0.38, -0.6}, look(0, 0, 0), posture::lying_front, {}, -0.3},
	             scenario{"boca abajo en la cama", {0, 0.75, -0.8}, look(0, -30, 0), posture::lying_front, lying({0, 0.75, -0.8}, back, -vec3::UnitY())},
	             scenario{"de lado", {0.7, 0.25, 0.1}, look(0, 0, 85), posture::lying_side, {}, {}, floor_sit},
	             scenario{"de lado izquierdo en la cama", {-0.7, 0.72, 0.4}, look(0, 0, -80), posture::lying_side, {}, {}, chair},
	     })
	{
		for (const float calm: {0.f, 1.f})
		{
			runner r(poses);
			r.in.body_smoothing = calm;
			r.in.joints = s.joints ? std::optional(upright(stand, 0)) : std::nullopt;
			r.stay(stand, look(0, 0, 0), 1);
			r.max_speed = 0;
			if (s.hands)
				r.in.hands = {S::pose{s.head + vec3(-0.2, *s.hands, -0.1)}, S::pose{s.head + vec3(0.2, *s.hands, -0.1)}};
			if (s.before)
				r.move(stand, look(0, 0, 0), *s.before, look(0, 0, 0), 1.5, 1);
			r.in.joints = s.joints;
			r.move(s.before.value_or(stand), look(0, 0, 0), s.head, s.rotation, 1.5, 3);
			CHECK(r.last.posture == s.expected, "%s: detecta %s; %s", s.name, name(r.last.posture).c_str(), r.solver.describe(r.in).c_str());
			check_body(r, 0.03, s.name);
			CHECK(r.max_speed < 5.8, "%s: salto de %.1f m/s en %d a los %.2f s", s.name, r.max_speed, r.worst, r.worst_at);

			const vec3 chest = front(r[S::chest].orientation);
			if (s.expected == posture::lying_back)
				CHECK(chest.y() > 0.8, "%s: el pecho mira a %.2f", s.name, chest.y());
			if (s.expected == posture::lying_front)
				CHECK(chest.y() < -0.75, "%s: el pecho mira a %.2f", s.name, chest.y());
			if (s.expected == posture::lying_side)
				CHECK(std::abs(chest.y()) < 0.4, "%s: el pecho mira a %.2f", s.name, chest.y());
			const vec3 feet = (r[S::left_foot].position + r[S::right_foot].position) / 2 - r[S::hip].position;
			if (s.expected == posture::lying_back)
				CHECK(r[S::hip].position.z() < s.head.z() - 0.4 and feet.z() < 0, "%s: cadera en %.2f, pies %.2f", s.name, r[S::hip].position.z(), feet.z());
			if (s.expected == posture::lying_front)
				CHECK(r[S::hip].position.z() > s.head.z() + 0.4 and feet.z() > 0, "%s: cadera en %.2f, pies %.2f", s.name, r[S::hip].position.z(), feet.z());

			r.in.joints.reset();
			r.in.hands = {};
			r.move(s.head, s.rotation, stand, look(0, 0, 0), 1.5, 2.5);
			CHECK(r.last.posture == posture::standing, "%s: no vuelve a estar de pie", s.name);
			CHECK(r[S::left_foot].position.y() < 0.12, "%s: pie en el aire %.2f", s.name, r[S::left_foot].position.y());
			CHECK(r[S::hip].position.y() > 0.85, "%s: cadera a %.2f", s.name, r[S::hip].position.y());
		}
	}

	section = "girar en el suelo";
	{
		runner r(poses);
		const vec3 head{0, 0.25, 0};
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), head, look(0, 80, 0), 1.5, 2);
		CHECK(r.last.posture == posture::lying_back, "%s", name(r.last.posture).c_str());
		r.max_speed = 0;
		const quat side = quat(Eigen::AngleAxisf(-90 * deg, vec3::UnitZ())) * look(0, 80, 0);
		const quat prone = quat(Eigen::AngleAxisf(-90 * deg, vec3::UnitZ())) * side;
		r.move(head, look(0, 80, 0), head, side, 1, 2);
		CHECK(r.last.posture == posture::lying_side, "%s", name(r.last.posture).c_str());
		CHECK(r[S::hip].position.z() < -0.4, "la cadera se va a %.2f", r[S::hip].position.z());
		r.move(head, side, head, prone, 1, 2);
		CHECK(r.last.posture == posture::lying_front, "%s; %s", name(r.last.posture).c_str(), r.solver.describe(r.in).c_str());
		CHECK(r[S::hip].position.z() < -0.4, "la cadera se va a %.2f", r[S::hip].position.z());
		CHECK(r.max_speed < 4, "salto de %.1f m/s en %d", r.max_speed, r.worst);
	}

	section = "agacharse";
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), {0, 1.1, 0}, look(0, 0, 0), 0.4, 0.1);
		r.move({0, 1.1, 0}, look(0, 0, 0), stand, look(0, 0, 0), 0.4, 0);
		CHECK(r.last.posture == posture::standing, "agacharse un momento");
	}

	section = "pies pegados";
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		const vec3 left = r[S::left_foot].position, right = r[S::right_foot].position;
		float moved = 0;
		for (float t = 0; t < 6; t += 1 / 90.f)
		{
			r.step(stand + vec3(0.05 * std::sin(2 * t), -0.02 * std::abs(std::sin(3 * t)), 0.04 * std::sin(1.4 * t)), look(25 * std::sin(1.5 * t), 15 * std::sin(t), 0));
			moved = std::max({moved, (r[S::left_foot].position - left).norm(), (r[S::right_foot].position - right).norm()});
		}
		CHECK(moved < 0.005, "los pies patinan %.3f m", moved);
	}
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		int steps = 0, both = 0, frames = 0;
		float slide = 0, behind = 0, lift = 0;
		std::array<bool, 2> up{};
		for (float t = 0; t < 3.5; t += 1 / 90.f)
		{
			const auto before = r.last;
			const vec3 head = stand + vec3(0, 0, -std::min(t, 3.f));
			r.step(head, look(0, 0, 0));
			int moving = 0;
			for (int side = 0; side < 2; ++side)
			{
				const auto & foot = r.last.joints[S::left_foot + side];
				const vec3 d = foot.position - before.joints[S::left_foot + side].position;
				const bool in_air = foot.position.y() > 0.045 * H + 0.004 or d.norm() > 0.004;
				if (not in_air)
					slide += d.norm();
				lift = std::max(lift, foot.position.y());
				if (in_air and not up[side])
					++steps;
				up[side] = in_air;
				moving += in_air;
			}
			both += moving == 2;
			++frames;
			const vec3 center = (r[S::left_foot].position + r[S::right_foot].position) / 2;
			behind = std::max(behind, std::abs(center.z() - head.z()));
		}
		CHECK(steps >= 5 and steps <= 14, "%d pasos", steps);
		CHECK(both < frames * 0.12, "los dos pies en el aire %d de %d", both, frames);
		CHECK(slide < 0.15, "patina %.2f m", slide);
		CHECK(behind < 0.4, "los pies se quedan a %.2f m", behind);
		CHECK(lift > 0.1 and lift < 0.35, "levanta el pie a %.2f m", lift);
		check_body(r, 0, "caminar");
		r.stay(stand + vec3(0, 0, -3), look(0, 0, 0), 1.5);
		CHECK(std::abs(r[S::left_foot].position.z() - r[S::right_foot].position.z()) < 0.13, "al parar, los pies no se juntan");
	}
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		for (int i = 0; i <= 180; ++i)
			r.step(stand, look(i * 0.5f, 0, 0));
		r.stay(stand, look(90, 0, 0), 1.5);
		for (auto j: {S::left_foot, S::right_foot})
			CHECK(front(r[j].orientation).dot(front(look(90, 0, 0))) > 0.9, "el pie %d no gira", j);
	}

	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), stand + vec3(0, 0.35, 0), look(0, 0, 0), 0.3, 0);
		check_body(r, 0, "saltar");
		CHECK(r[S::left_foot].position.y() > 0.2, "salta y el pie está a %.2f", r[S::left_foot].position.y());
		r.move(stand + vec3(0, 0.35, 0), look(0, 0, 0), stand, look(0, 0, 0), 0.3, 0.5);
		CHECK(r[S::left_foot].position.y() < 0.12, "cae y el pie está a %.2f", r[S::left_foot].position.y());
	}

	section = "sentada";
	for (const vec3 & seat: {chair, floor_sit})
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), seat, look(0, 0, 0), 1.2, 3);
		const vec3 hip = r[S::hip].position, left = r[S::left_foot].position, right = r[S::right_foot].position;
		float feet = 0, hips = 0;
		for (float t = 0; t < 5; t += 1 / 90.f)
		{
			r.step(seat + vec3(0.08 * std::sin(1.5 * t), 0, 0.05 * std::sin(2 * t)), look(25 * std::sin(t), 0, 0));
			feet = std::max({feet, (r[S::left_foot].position - left).norm(), (r[S::right_foot].position - right).norm()});
			hips = std::max(hips, (r[S::hip].position - hip).norm());
		}
		CHECK(feet < 0.02, "los pies patinan %.3f m a %.2f", feet, seat.y());
		CHECK(hips < 0.1, "la cadera patina %.3f m a %.2f", hips, seat.y());
	}

	section = "pecho y codos";
	{
		runner r(poses);
		r.in.joints = upright(stand, 0, 40);
		r.in.hands = {S::pose{stand + vec3(-0.25, -0.35, -0.35)}, S::pose{stand + vec3(0.25, -0.35, -0.35)}};
		r.stay(stand, look(0, 0, 0), 1.5);
		CHECK(front(r[S::chest].orientation).dot(front(look(40, 0, 0))) > 0.95, "el pecho no sigue a los hombros");
		CHECK(front(r[S::hip].orientation).dot(front(look(0, 0, 0))) > 0.95, "la cadera gira con los hombros");
		for (int side = 0; side < 2; ++side)
		{
			const vec3 elbow = r.last.joints[S::left_elbow + side].position;
			const float fore = (elbow - r.in.hands[side]->position).norm();
			CHECK(std::abs(fore - 0.196 * H) < 0.05, "antebrazo %.2f", fore);
			CHECK(elbow.y() < stand.y() - 0.3, "codo a %.2f", elbow.y());
		}
		const vec3 before = r[S::right_elbow].position;
		r.in.hands[1] = S::pose{stand + vec3(0.35, 0.3, -0.1)};
		r.stay(stand, look(0, 0, 0), 0.5);
		CHECK(r[S::right_elbow].position.y() > before.y() + 0.1, "el codo no sube: de %.2f a %.2f", before.y(), r[S::right_elbow].position.y());
	}

	section = "suelo";
	{
		const auto floor = S::find_floor(3.6, H);
		CHECK(floor and std::abs(*floor - (3.6f - 0.936f * H)) < 0.01, "suelo a %.2f", floor.value_or(9));
		runner r(poses);
		const vec3 wrong{0, *floor, 0};
		r.stay(stand + wrong, look(0, 0, 0), 1);
		r.solver.move_floor(*floor);
		r.solver.calibrate(stand.y());
		r.has_last = false;
		r.stay(stand, look(0, 0, 0), 1);
		CHECK(r[S::left_foot].position.y() < 0.12, "pie a %.2f del suelo", r[S::left_foot].position.y());
		r.move(stand, look(0, 0, 0), chair, look(0, 0, 0), 1, 2);
		CHECK(r.last.posture == posture::chair, "calibrado, en una silla");
		r.move(chair, look(0, 0, 0), {0, 0.18, 0.9}, look(0, 85, 0), 1.2, 2);
		CHECK(r.last.posture == posture::lying_back, "calibrado, boca arriba: %s", name(r.last.posture).c_str());
		CHECK(std::abs(S::find_floor(1.22, H).value_or(9) - (1.22f - 0.936f * H)) < 0.01, "en una silla, como si estuviera de pie");
		CHECK(not S::find_floor(80, H) and not S::find_floor(NAN, H), "alturas imposibles");
	}

	section = "estatura";
	{
		runner r(poses);
		r.solver.set_height(1.6);
		r.stay({0, 2.1, 0}, look(0, 0, 0), 5);
		CHECK(std::abs(r.solver.height() - 1.6) < 0.001, "cambia sola a %.2f", r.solver.height());
		r.solver.set_height(0);
		r.stay(stand, look(0, 0, 0), 2);
		CHECK(std::abs(r.solver.height() - *poses.user_height) < 0.03, "estatura %.2f", r.solver.height());

		body_poses none;
		none.load({}, {});
		runner unknown(none);
		unknown.stay({0, 1.75, 0}, look(0, 0, 0), 5);
		CHECK(std::abs(unknown.solver.height() - 1.75 / 0.936) < 0.03, "estatura %.2f", unknown.solver.height());
	}

	section = "postura elegida";
	{
		runner r(poses);
		r.solver.set_posture(posture::floor);
		r.stay(chair, look(0, 0, 0), 2);
		CHECK(r.last.posture == posture::floor, "%s", name(r.last.posture).c_str());
		r.solver.set_posture(posture::lying_any);
		r.stay({0, 0.8, 0}, look(0, -60, 0), 2);
		CHECK(r.last.posture == posture::lying_front, "acostada elegida: %s", name(r.last.posture).c_str());
	}

	section = "calibrar en el juego";
	for (const vec3 & head: {stand, floor_sit})
	{
		runner r(poses);
		r.stay(head, look(40, 0, 0), 2);
		r.max_speed = 0;
		r.solver.set_calibration_pose(true);
		r.stay(head, look(40, 0, 0), 1.2);
		CHECK(r.last.posture == posture::standing, "%s", name(r.last.posture).c_str());
		const float floor = std::min(0.f, head.y() - S::standing_eyes(r.solver.height()));
		for (int side = 0; side < 2; ++side)
		{
			const auto & foot = r.last.joints[S::left_foot + side];
			const vec3 toes = front(foot.orientation);
			CHECK(toes.dot(front(look(40, 0, 0))) > 0.97, "pie %d mira a %.2f %.2f %.2f", side, toes.x(), toes.y(), toes.z());
			CHECK(std::abs(foot.position.y() - floor - 0.08) < 0.05, "pie %d a %.2f, suelo %.2f", side, foot.position.y(), floor);
			CHECK(std::hypot(foot.position.x() - head.x(), foot.position.z() - head.z()) < 0.25, "pie %d lejos", side);
			const vec3 thigh = (r[S::hip].position - foot.position).normalized();
			const vec3 shin = (r.last.joints[S::left_knee + side].position - foot.position).normalized();
			CHECK(thigh.dot(shin) > 0.97, "pierna %d doblada", side);
		}
		CHECK(r.max_speed < 6, "salto de %.1f m/s en %d", r.max_speed, r.worst);
		r.max_speed = 0;
		r.solver.set_calibration_pose(false);
		r.stay(head, look(40, 0, 0), 2);
		CHECK(r.max_speed < 6, "al terminar, salto de %.1f m/s en %d", r.max_speed, r.worst);
	}

	section = "mover un pie";
	struct seat
	{
		const char * name;
		vec3 head;
		quat q;
	};
	for (const auto & s: {
	             seat{"de pie", stand, look(0, 0, 0)},
	             seat{"en una silla", chair, look(0, 0, 0)},
	             seat{"en el suelo", floor_sit, look(0, 0, 0)},
	             seat{"boca arriba", {0, 0.2, 0.8}, look(0, 85, 0)},
	             seat{"boca abajo", {0, 0.2, -0.8}, look(0, -70, 0)},
	     })
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), s.head, s.q, 1.2, 3);
		const auto expected = r.last.posture;
		const vec3 rest = r[S::right_foot].position, other = r[S::left_foot].position;
		r.max_speed = 0;
		r.in.feet[1] = moved_hand(vec3::Zero(), quat::Identity());
		r.stay(s.head, s.q, 0.5);
		CHECK((r[S::right_foot].position - rest).norm() < 0.03, "%s: al empezar, el pie se va %.2f m", s.name, (r[S::right_foot].position - rest).norm());
		const vec3 direction = (r[S::hip].position - rest).normalized();
		const vec3 movement = vec3(direction.x(), std::max(direction.y(), 0.3f), direction.z()).normalized() * 0.2;
		for (int i = 0; i < 90; ++i)
		{
			r.in.feet[1] = moved_hand(movement * std::min(1.f, i / 60.f), quat::Identity());
			r.step(s.head, s.q);
		}
		const vec3 moved = r[S::right_foot].position - rest;
		if (getenv("PIES"))
			printf("%s (%s): el pie va %.2f %.2f %.2f, la mano %.2f %.2f %.2f, el otro pie está en %.2f %.2f %.2f y este en %.2f %.2f %.2f\n", s.name, expected == posture::standing ? "" : poses.get(expected).title.c_str(), moved.x(), moved.y(), moved.z(), movement.x(), movement.y(), movement.z(), other.x(), other.y(), other.z(), rest.x(), rest.y(), rest.z());
		const bool crossed = rest.x() < other.x() + 0.12;
		CHECK((moved - movement).norm() < (crossed and s.head.y() > 0.5 ? 0.14 : 0.04), "%s: el pie se movió %.2f %.2f %.2f y la mano %.2f %.2f %.2f", s.name, moved.x(), moved.y(), moved.z(), movement.x(), movement.y(), movement.z());
		CHECK((r[S::left_foot].position - other).norm() < 0.02, "%s: el otro pie se movió", s.name);
		CHECK(r.last.posture == expected, "%s: cambia de postura a %s", s.name, name(r.last.posture).c_str());
		r.in.feet[1].reset();
		r.stay(s.head, s.q, 1.2);
		CHECK((r[S::right_foot].position - rest).norm() < 0.03, "%s: el pie se queda pegado a %.2f m", s.name, (r[S::right_foot].position - rest).norm());
		CHECK(r.max_speed < 4, "%s: salto de %.1f m/s en %d a los %.2f s", s.name, r.max_speed, r.worst, r.worst_at);
	}
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.in.feet[1] = moved_hand(vec3::Zero(), quat::Identity());
		r.stay(stand, look(0, 0, 0), 0.5);
		r.move(stand, look(0, 0, 0), chair, look(0, 0, 0), 1.2, 3);
		CHECK(r.last.posture == posture::chair, "%s", name(r.last.posture).c_str());
		r.in.feet[1].reset();
		r.stay(chair, look(0, 0, 0), 1.2);
		runner simple(poses);
		simple.stay(stand, look(0, 0, 0), 1.5);
		simple.move(stand, look(0, 0, 0), chair, look(0, 0, 0), 1.2, 4.2);
		const float distance = (r[S::right_foot].position - simple[S::right_foot].position).norm();
		CHECK(distance < 0.06, "el pie se queda a %.2f m de su pose", distance);
	}
	{
		runner r(poses);
		r.in.feet_reach = 1.6;
		r.stay(stand, look(0, 0, 0), 1);
		for (int i = 0; i < 60; ++i)
		{
			const float t = std::min(1.f, i / 30.f);
			r.in.feet[1] = moved_hand(vec3(0, 0.5, -0.45) * t, look(0, 60 * t, 0));
			r.step(stand, look(0, 0, 0));
		}
		const auto & foot = r[S::right_foot];
		CHECK(foot.position.y() > 0.85, "patada a %.2f m de altura", foot.position.y());
		CHECK(foot.position.z() < -0.5, "patada a %.2f m hacia delante", -foot.position.z());
	}
	{
		auto turned = [&](float angle) {
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			r.in.feet[1] = moved_hand({0, 0.3, -0.1}, quat::Identity());
			r.stay(stand, look(0, 0, 0), 0.6);
			const quat before = r[S::right_foot].orientation;
			r.in.feet[1] = moved_hand({0, 0.3, -0.1}, look(angle, 0, 0));
			r.stay(stand, look(0, 0, 0), 0.6);
			if (angle < -60)
				CHECK(front(r[S::right_knee].orientation).x() > 0.3, "la rodilla no gira");
			return r[S::right_foot].orientation.angularDistance(before) / deg;
		};
		const float small = turned(-8), big = turned(-70);
		CHECK(small < 4, "8 grados de muñeca giran el pie %.1f", small);
		CHECK(big > 52 and big < 66, "70 grados de muñeca giran el pie %.1f", big);
	}
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		const vec3 at_start{0.25, -0.6, -0.2}, now{0.25, -0.4, -0.5};
		for (int i = 0; i <= 270; ++i)
		{
			const float yaw = std::min(i, 120) * 0.75f;
			r.in.joints = upright(stand, yaw);
			r.in.feet[1] = S::hand{.start = {at_start, look(0, 0, 0)}, .current = {look(yaw, 0, 0) * now, look(yaw, 0, 0)}};
			r.step(stand, look(yaw, 0, 0));
		}
		const vec3 local = look(-90, 0, 0) * (r[S::right_foot].position - vec3(r[S::hip].position.x(), 0, r[S::hip].position.z()));
		CHECK((local - vec3(0.1, 0.28, -0.3)).norm() < 0.08, "al girar, el pie se va a %.2f %.2f %.2f", local.x(), local.y(), local.z());
		CHECK(front(r[S::right_foot].orientation).dot(front(look(90, 0, 0))) > 0.95, "al girar, el pie no mira hacia delante");
	}

	section = "pies en la silla";
	const size_t own_chair = poses.index(posture::chair);
	for (size_t i = 0; i < poses.count(posture::chair); ++i)
	{
		poses.select(posture::chair, i);
		for (float eyes: {1.05f, 1.28f})
		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			r.move(stand, look(0, 0, 0), {0, eyes, 0.5}, look(0, 0, 0), 1.2, 4);
			const std::string & title = poses.get(posture::chair).title;
			const vec3 left = r[S::left_foot].position, right = r[S::right_foot].position, hip = r[S::hip].position;
			const float lowest = std::min(left.y(), right.y());
			CHECK(r.last.posture == posture::chair, "%s: %s", title.c_str(), name(r.last.posture).c_str());
			const auto & feet = poses.get(posture::chair).feet;
			const bool raised = std::min(feet[0].position.y(), feet[1].position.y()) > -0.3f;
			CHECK(lowest > 0.06 and (raised or lowest < 0.13), "%s, ojos a %.2f: el pie más bajo a %.2f m", title.c_str(), eyes, lowest);
			CHECK(std::abs(left.x() - right.x()) < 0.75, "%s: los pies a %.2f m uno del otro", title.c_str(), std::abs(left.x() - right.x()));
			CHECK(std::max(left.y(), right.y()) < hip.y() + 0.2, "%s, ojos a %.2f: un pie a %.2f m con la cadera a %.2f m", title.c_str(), eyes, std::max(left.y(), right.y()), hip.y());
			r.move({0, eyes, 0.5}, look(0, 0, 0), {0, eyes, 0.47}, look(15, 0, 0), 0.5, 2);
			CHECK((r[S::left_foot].position - left).norm() < 0.03 and (r[S::right_foot].position - right).norm() < 0.03, "%s: los pies se mueven solos %.2f y %.2f m", title.c_str(), (r[S::left_foot].position - left).norm(), (r[S::right_foot].position - right).norm());
		}
	}

	section = "límites del pie";
	for (vec3 axis: {vec3(0, 1, 0), vec3(1, 0, 0), vec3(0, 0, 1)})
	{
		for (float angle: {-175.f, -120.f, 120.f, 175.f, 250.f})
		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			float worst = 0, last = 0, jump = 0;
			quat previous = r[S::right_foot].orientation;
			for (int i = 0; i < 160; ++i)
			{
				const float t = std::min(1.f, i / 110.f);
				r.in.feet[1] = moved_hand(vec3(0, 0.3, -0.1) * std::min(1.f, i / 30.f), quat(Eigen::AngleAxisf(angle * t * deg, axis)));
				r.step(stand, look(0, 0, 0));
				const auto &foot = r[S::right_foot], &knee = r[S::right_knee];
				const vec3 toes = front(foot.orientation), shin = (knee.position - foot.position).normalized();
				const vec3 thigh = (knee.position - r[S::hip].position).normalized();
				const vec3 leg_front = (thigh - shin * shin.dot(thigh)).normalized();
				worst = std::min(worst, toes.dot(leg_front));
				last = std::acos(std::clamp(toes.dot(shin), -1.f, 1.f)) / deg;
				jump = std::max(jump, foot.orientation.angularDistance(previous) * 90 / deg);
				previous = foot.orientation;
			}
			CHECK(worst > -0.1, "giro de %.0f en %.0f%.0f%.0f: los dedos miran hacia atrás (%.2f)", angle, axis.x(), axis.y(), axis.z(), worst);
			CHECK(last > 40 and last < 155, "giro de %.0f: el pie a %.0f grados de la espinilla", angle, last);
			CHECK(jump < 700, "giro de %.0f en %.0f%.0f%.0f: el pie gira de golpe a %.0f grados por segundo", angle, axis.x(), axis.y(), axis.z(), jump);
		}
	}
	{
		auto knee_at = [&](float across) {
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			for (int i = 0; i < 90; ++i)
			{
				r.in.feet[1] = moved_hand(vec3(-across, 0.12, -0.25) * std::min(1.f, i / 45.f), quat::Identity());
				r.step(stand, look(0, 0, 0));
			}
			return front(r[S::right_knee].orientation).x();
		};
		CHECK(knee_at(0.3) < knee_at(0) - 0.08, "al cruzar la pierna la rodilla no gira: %.2f y %.2f", knee_at(0.3), knee_at(0));
	}

	section = "grabar";
	{
		const auto directory = std::filesystem::temp_directory_path() / ("movimientos-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		movement_recorder recorder;
		const auto path = recorder.begin(directory, "test");
		runner r(poses);
		const auto scenes = scenes::all();
		const auto & scene = scenes.front();
		for (float t = 0; t < scene.duration(); t += 1 / 90.f)
		{
			scene.apply(t, r.in);
			r.step(r.in.head.position, r.in.head.orientation);
			recorder.add(r.in, r.last);
		}
		CHECK(std::abs(recorder.seconds() - scene.duration()) <= 1.1, "%d s", recorder.seconds());
		recorder.end();
		std::ifstream file(path);
		std::string line;
		int frames = 0, columns = 0, numbers = 0;
		while (std::getline(file, line))
		{
			if (line.starts_with('#'))
				continue;
			++frames;
			std::istringstream words(line);
			std::string word;
			columns = numbers = 0;
			while (words >> word)
			{
				++columns;
				numbers += word != "-";
			}
		}
		CHECK(std::abs(frames - scene.duration() * 90) < 3, "%d fotogramas", frames);
		CHECK(columns == 2 + 7 * (3 + 4 + 8) and numbers == 2 + 7 * (3 + 8), "%d columnas, %d números", columns, numbers);
		for (int i = 0; i < 8; ++i)
			std::ofstream(directory / ("movimientos_2000-01-0" + std::to_string(i + 1) + "T00-00-00.txt")) << "x";
		std::ofstream(directory / "otra cosa.txt") << "x";
		recorder.begin(directory, "test");
		recorder.end();
		int files = 0;
		for (const auto & i: std::filesystem::directory_iterator(directory))
			files += i.path().filename().string().starts_with("movimientos_");
		CHECK(files <= 5 and std::filesystem::exists(directory / "otra cosa.txt"), "quedan %d grabaciones", files);
		file.close();
		std::filesystem::remove_all(directory);
	}

	section = "mirar a un lado";
	for (bool seen: {false, true})
	{
		auto pose = [&](runner & r, float head, float body) {
			const quat b = look(body, 0, 0);
			const vec3 at = stand + vec3(0, 0, 0);
			for (int side = 0; side < 2; ++side)
				r.in.hands[side] = S::pose{at + vec3(0, 0, 0.08) + b * vec3(side ? 0.2 : -0.2, -0.75, -0.1), b};
			if (seen)
				r.in.joints = upright(at, head * 0.5f + body * 0.5f, body);
			const vec3 eyes{0, 0.1, -0.08};
			r.step(at - eyes + look(head, 0, 0) * eyes, look(head, 0, 0));
		};
		const float direction = seen ? -1 : 1;
		runner r(poses);
		for (int i = 0; i < 90; ++i)
			pose(r, 0, 0);
		const vec3 left = r[S::left_foot].position, right = r[S::right_foot].position;
		auto feet_moved = [&] { return std::max((r[S::left_foot].position - left).norm(), (r[S::right_foot].position - right).norm()); };
		auto yaw = [&](S::joint j) { const vec3 f = front(r[j].orientation); return direction * std::atan2(-f.x(), -f.z()) / deg; };
		for (float angle: {35.f, 60.f, 90.f})
		{
			for (int i = 0; i < 400; ++i)
				pose(r, direction * angle * std::min(1.f, i / 40.f), 0);
			CHECK(feet_moved() < 0.01, "mirando a %.0f grados los pies se mueven %.2f m", angle, feet_moved());
			CHECK(yaw(S::hip) < 12 and yaw(S::hip) > -1, "mirando a %.0f grados la cadera gira %.0f", angle, yaw(S::hip));
			CHECK(yaw(S::chest) < 28, "mirando a %.0f grados el pecho gira %.0f", angle, yaw(S::chest));
			for (int i = 0; i < 100; ++i)
				pose(r, direction * angle * std::max(0.f, 1 - i / 40.f), 0);
		}
		float fastest = 0, last_speed = 0, sudden = 0, before = yaw(S::hip), feet_at = 0;
		for (int i = 0; i < 270; ++i)
		{
			const float k = std::min(1.f, i / 80.f), angle = direction * 100 * k * k * (3 - 2 * k);
			pose(r, angle, angle);
			const float speed = (yaw(S::hip) - before) * 90;
			before = yaw(S::hip);
			fastest = std::max(fastest, std::abs(speed));
			sudden = std::max(sudden, std::abs(speed - last_speed) * 90);
			last_speed = speed;
			if (feet_at == 0 and feet_moved() > 0.03)
				feet_at = angle * direction;
		}
		CHECK(yaw(S::hip) > 88 and yaw(S::hip) < 104 and yaw(S::chest) > 85 and yaw(S::chest) < 110, "al girar 100 grados la cadera acaba a %.0f y el pecho a %.0f", yaw(S::hip), yaw(S::chest));
		CHECK(yaw(S::left_foot) > 70 and yaw(S::right_foot) > 70, "al girar 100 grados los pies acaban a %.0f y %.0f", yaw(S::left_foot), yaw(S::right_foot));
		CHECK(feet_at > 35, "los pies se mueven a los %.0f grados", feet_at);
		CHECK(fastest < 330 and sudden < 4000, "la cadera gira de golpe: %.0f grados/s, %.0f grados/s²", fastest, sudden);
	}

	section = "codos";
	{
		runner r(poses);
		for (int side = 0; side < 2; ++side)
			r.in.hands[side] = S::pose{stand + vec3(side ? 0.77 : -0.77, -0.16, 0.06), quat::Identity()};
		r.stay(stand, look(0, 0, 0), 1.5);
		for (int side = 0; side < 2; ++side)
		{
			const vec3 elbow = r[S::joint(S::left_elbow + side)].position;
			CHECK(elbow.y() > stand.y() - 0.32 and std::abs(elbow.x()) > 0.4, "en T el codo está a %.2f %.2f %.2f", elbow.x(), elbow.y(), elbow.z());
		}
		for (int side = 0; side < 2; ++side)
			r.in.hands[side] = S::pose{stand + vec3(side ? -0.12 : 0.12, side ? -0.34 : -0.4, -0.12), quat::Identity()};
		r.stay(stand, look(0, 0, 0), 1.5);
		CHECK(front(r[S::chest].orientation).x() < 0.15 and front(r[S::chest].orientation).x() > -0.15, "con los brazos cruzados el pecho mira a %.2f", front(r[S::chest].orientation).x());
		for (int side = 0; side < 2; ++side)
		{
			const vec3 elbow = r[S::joint(S::left_elbow + side)].position;
			CHECK(elbow.x() * (side ? 1 : -1) > 0.14, "con los brazos cruzados el codo está a %.2f %.2f %.2f", elbow.x(), elbow.y(), elbow.z());
		}
	}

	section = "empujar";
	choose_poses();
	{
		struct target
		{
			const char * name;
			vec3 head;
			quat q;
			vec3 from;
			bool waist;
		};
		for (const auto & t: {
		             target{"de pie", stand, look(0, 0, 0), {1, 0, 0}, false},
		             target{"en una silla", chair, look(0, 0, 0), {1, 0, 0}, false},
		             target{"en una silla, desde arriba", chair, look(0, 0, 0), {0, 1, 0}, false},
		             target{"en el suelo", floor_sit, look(0, 0, 0), {1, 0, 0}, false},
		             target{"boca arriba", {0, 0.2, 0.8}, look(0, 85, 0), {1, 0, 0}, true},
		             target{"boca arriba, desde arriba", {0, 0.2, 0.8}, look(0, 85, 0), {0, 1, 0}, false},
		             target{"de lado", {0.7, 0.25, 0.1}, look(0, 0, 88), {0, 0, 1}, true},
		     })
		{
			for (const auto joint: {S::hip, S::chest, S::left_knee, S::right_knee, S::left_foot, S::right_foot})
			{
				runner r(poses);
				r.in.push = true;
				r.stay(stand, look(0, 0, 0), 1);
				if (t.head != stand)
					r.move(stand, look(0, 0, 0), t.head, t.q, 1.2, 3);
				const auto rest = r.last.joints;
				float touch = 0;
				for (int i = 0; i < 90; ++i)
				{
					r.in.hands[1] = S::pose{rest[joint].position + t.from * (0.3f - 0.25f * i / 89)};
					r.step(t.head, t.q);
					touch = std::max(touch, r.last.touch[1]);
				}
				r.in.hands[1].reset();
				r.stay(t.head, t.q, 0.3);
				float moved = 0;
				for (int i = 0; i < S::left_elbow; ++i)
					moved = std::max(moved, (r[S::joint(i)].position - rest[i].position).norm());
				if (joint == S::hip and t.waist)
				{
					CHECK(touch > 0.2, "%s: no nota la mano en la cintura", t.name);
					CHECK((r[S::hip].position - rest[S::hip].position).norm() > 0.03, "%s: la cintura solo se mueve %.3f m", t.name, (r[S::hip].position - rest[S::hip].position).norm());
					r.solver.reset_pushes();
					r.stay(t.head, t.q, 1.5);
					CHECK((r[S::hip].position - rest[S::hip].position).norm() < 0.05, "%s: no vuelve a su sitio, %.2f m", t.name, (r[S::hip].position - rest[S::hip].position).norm());
				}
				else
				{
					CHECK(touch == 0, "%s: vibra al tocar %s", t.name, std::string(magic_enum::enum_name(joint)).c_str());
					CHECK(moved < 0.045, "%s: tocar %s mueve el cuerpo %.3f m", t.name, std::string(magic_enum::enum_name(joint)).c_str(), moved);
				}
			}
		}
	}

	section = "tomar el pie otra vez";
	for (const bool down: {false, true})
	{
		std::array<vec3, 2> foot, knee;
		for (const bool again: {false, true})
		{
			runner r(poses);
			r.in.legs = leg_control::mixed;
			r.in.feet_reach = 3;
			const quat turned = look(110, 0, 0);
			const S::hand empty{};
			const vec3 start(0.2, -0.6, -0.2);
			if (again)
			{
				r.stay(stand, turned, 3);
				for (const bool known: {true, false})
				{
					for (int i = 0; i < 30; ++i)
					{
						r.in.feet[1] = known or i > 0 ? S::hand{.start = {turned * start, quat::Identity()}, .current = {turned * start, quat::Identity()}} : empty;
						r.step(stand, turned);
					}
					r.in.feet[1].reset();
					r.stay(stand, turned, 1);
				}
			}
			r.stay(stand, look(0, 0, 0), 4);
			const vec3 head = down ? vec3(0, 0.2, 0.8) : stand;
			const quat q = down ? look(0, 85, 0) : look(0, 0, 0);
			if (down)
				r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
			for (int i = 0; i < 120; ++i)
			{
				const vec3 now = start + vec3(0, 0.15, -0.12) * std::min(1.f, i / 60.f);
				r.in.feet[1] = i > 0 ? S::hand{.start = {start, quat::Identity()}, .current = {now, quat::Identity()}} : empty;
				r.step(head, q);
			}
			foot[again] = r[S::right_foot].position - r[S::hip].position;
			knee[again] = r[S::right_knee].position - r[S::hip].position;
		}
		CHECK((foot[1] - foot[0]).norm() < 0.05 and (knee[1] - knee[0]).norm() < 0.05, "%s: el pie cambia %.2f m y la rodilla %.2f m según hacia dónde se miraba antes", down ? "boca arriba" : "de pie", (foot[1] - foot[0]).norm(), (knee[1] - knee[0]).norm());
	}

	section = "tope de las piernas";
	for (const auto mode: {leg_control::knee, leg_control::foot, leg_control::mixed})
	{
		const std::string how(magic_enum::enum_name(mode));
		for (const bool down: {true, false})
		{
			const vec3 head = down ? vec3(0, 0.2, 0.8) : stand;
			const quat q = down ? look(0, 85, 0) : look(0, 0, 0);
			for (const vec3 & direction: {vec3(0, 1, 0), vec3(0, 1, 1), vec3(0, 0.6, 1), vec3(0, 0.3, -1), vec3(1, 0.5, 0), vec3(-1, 0.5, 0), vec3(0.6, 1, 1), vec3(-0.6, 1, 1), vec3(0, 0, 1)})
			{
				for (const int side: {0, 1})
				{
					runner r(poses);
					r.in.legs = mode;
					r.in.feet_reach = 3;
					r.stay(stand, look(0, 0, 0), 1);
					if (down)
						r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
					float highest = 0, most_bent = -10, backwards = 0, fastest = 0;
					vec3 at = vec3::Zero(), previous = vec3::Zero();
					for (int i = 0; i < 240; ++i)
					{
						r.in.feet[side] = moved_hand(direction.normalized() * 0.6 * std::min(1.f, i / 200.f), quat::Identity());
						r.step(head, q);
						const quat pelvis = r[S::hip].orientation;
						const vec3 root = r[S::hip].position + pelvis * vec3(side ? 0.09 : -0.09, 0, 0);
						const vec3 knee = r[S::joint(S::left_knee + side)].position, foot = r[S::joint(S::left_foot + side)].position;
						const vec3 thigh = pelvis.conjugate() * (knee - root).normalized(), shin = pelvis.conjugate() * (foot - knee).normalized();
						if (i > 60)
						{
							float bent = std::atan2(-thigh.z(), -thigh.y()) / deg;
							if (bent < -135)
								bent += 360;
							if (std::abs(thigh.x()) < 0.8)
								most_bent = std::max(most_bent, bent);
							const vec3 natural = quat::FromTwoVectors(vec3(0, -1, 0), thigh) * vec3(0, 0, -1);
							backwards = std::max(backwards, shin.dot(natural));
							fastest = std::max(fastest, (knee - previous).norm() * 90);
						}
						previous = knee;
						highest = std::max(highest, foot.y());
						at = foot - r[S::hip].position;
					}
					const char * where = down ? "boca arriba" : "de pie";
					CHECK(most_bent < 136, "%s, %s, lado %d hacia %.1f %.1f %.1f: el muslo se dobla %.0f grados", where, how.c_str(), side, direction.x(), direction.y(), direction.z(), most_bent);
					CHECK(backwards < 0.35, "%s, %s, lado %d hacia %.1f %.1f %.1f: la rodilla se dobla al revés %.2f", where, how.c_str(), side, direction.x(), direction.y(), direction.z(), backwards);
					CHECK(fastest < 9, "%s, %s, lado %d hacia %.1f %.1f %.1f: la rodilla va a %.1f m/s", where, how.c_str(), side, direction.x(), direction.y(), direction.z(), fastest);
					if (down and mode != leg_control::knee and direction == vec3(0, 1, 0))
						CHECK(highest > 0.85, "%s, %s, lado %d: el pie solo sube a %.2f m", where, how.c_str(), side, highest);
				}
			}
		}
	}

	section = "patada";
	for (const auto mode: {leg_control::knee, leg_control::foot, leg_control::mixed})
	{
		for (const int side: {0, 1})
		{
			for (const float up: {0.35f, 0.6f, 0.9f})
			{
				for (const float across: {-0.25f, 0.f, 0.25f})
				{
					runner r(poses);
					r.in.legs = mode;
					r.in.feet_reach = 3;
					r.stay(stand, look(0, 0, 0), 1);
					float turned = 0, fastest = 0;
					quat previous = r[S::joint(S::left_foot + side)].orientation;
					for (int i = 0; i < 400; ++i)
					{
						const float t = (1 - std::cos(i * 2 * M_PI / 100)) / 2;
						r.in.feet[side] = moved_hand(vec3(across, up, -1).normalized() * 0.45 * t, quat::Identity());
						r.step(stand, look(0, 0, 0));
						const S::pose & foot = r[S::joint(S::left_foot + side)];
						const vec3 shin = (foot.position - r[S::joint(S::left_knee + side)].position).normalized(), toes = front(foot.orientation);
						const vec3 wanted = quat::FromTwoVectors(vec3(0, -1, 0), shin) * vec3(0, 0, -1), flat = toes - shin * shin.dot(toes);
						if (shin.y() < 0.3 and i > 20)
							turned = std::max(turned, std::acos(std::clamp(flat.normalized().dot(wanted), -1.f, 1.f)) / float(deg));
						fastest = std::max(fastest, previous.angularDistance(foot.orientation) * 90 / float(deg));
						previous = foot.orientation;
					}
					CHECK(turned < 60, "%s, lado %d, %.1f %.2f: los dedos giran %.0f grados", std::string(magic_enum::enum_name(mode)).c_str(), side, up, across, turned);
					CHECK(fastest < 800, "%s, lado %d, %.1f %.2f: el pie gira a %.0f grados/s", std::string(magic_enum::enum_name(mode)).c_str(), side, up, across, fastest);
				}
			}
		}
	}

	section = "codo al rascarse";
	for (const int side: {0, 1})
	{
		runner r(poses);
		const float sign = side ? 1 : -1;
		r.stay(stand, look(0, 0, 0), 1);
		float fastest = 0;
		quat previous = quat::Identity();
		for (int i = 0; i < 720; ++i)
		{
			const float t = i / 90.f;
			const vec3 ear(sign * (0.14f + 0.03f * std::sin(5 * t)), -0.03 + 0.04 * std::sin(3.1 * t), 0.08 + 0.09 * std::sin(1.3 * t));
			const quat wrist = quat::FromTwoVectors(vec3(0, 0.87, 0.5), vec3(sign * (0.3 + 0.5 * std::sin(2 * t)), -1, -0.2).normalized()) * quat(Eigen::AngleAxisf(1.2f * std::sin(4 * t), vec3(0, 0.87, 0.5).normalized()));
			r.in.hands[side] = S::pose{stand + ear, wrist};
			r.step(stand, look(0, 0, 0));
			const quat elbow = r[S::chest].orientation.conjugate() * r[S::joint(S::left_elbow + side)].orientation;
			if (i > 60)
				fastest = std::max(fastest, previous.angularDistance(elbow) * 90 / float(deg));
			previous = elbow;
		}
		CHECK(fastest < 500, "el codo %d gira a %.0f grados/s", side, fastest);
	}

	section = "quieta";
	{
		struct still
		{
			const char * id;
			float from, to, hip, feet;
		};
		for (const auto & s: {still{"silla_quieta", 3.6, 19.8, 0.06, 0.03}, still{"suelo_quieto", 4.2, 19.8, 0.13, 0.03}, still{"acostada_quieta", 9, 21.2, 0.06, 0.12}})
		{
			const auto all = scenes::all();
			const auto scene = std::ranges::find_if(all, [&](const auto & i) { return std::string(i.id) == s.id; });
			CHECK(scene != all.end(), "%s", s.id);
			if (scene == all.end())
				continue;
			runner r(poses);
			std::optional<S::result> first;
			float hip = 0, up = 0, feet = 0, hip_at = 0, feet_at = 0;
			for (float t = 0; t < s.to; t += 1 / 90.f)
			{
				scene->apply(t, r.in);
				r.step(r.in.head.position, r.in.head.orientation);
				if (t < s.from)
					continue;
				if (not first)
					first = r.last;
				const vec3 d = r[S::hip].position - first->joints[S::hip].position;
				up = std::max(up, std::abs(d.y()));
				if (const float h = std::hypot(d.x(), d.z()); h > hip)
				{
					hip = h;
					hip_at = t;
				}
				for (int i: {S::left_foot, S::right_foot})
				{
					if (const float f = (r.last.joints[i].position - first->joints[i].position).norm(); f > feet)
					{
						feet = f;
						feet_at = t;
					}
				}
			}
			printf("%-16s la cadera se va %.3f m (%.1f s) y sube o baja %.3f m, los pies %.3f m (%.1f s)\n", s.id, hip, hip_at, up, feet, feet_at);
			CHECK(hip < s.hip, "%s: la cadera se va %.2f m a los %.1f s", s.id, hip, hip_at);
			CHECK(up < 0.05, "%s: la cadera sube o baja %.2f m", s.id, up);
			CHECK(feet < s.feet, "%s: los pies se van %.2f m a los %.1f s", s.id, feet, feet_at);
		}

		{
			const auto all = scenes::all();
			const auto scene = std::ranges::find_if(all, [&](const auto & i) { return std::string(i.id) == "echarse_rodar"; });
			runner r(poses);
			float behind = 0;
			std::array<vec3, 2> arrived;
			auto next = std::vector<std::pair<float, float>>{{2.7, 0}, {5.85, 90}, {8.75, 180}, {11.65, 90}, {14.05, 0}, {16.35, -90}, {19.15, 0}};
			size_t i = 0;
			for (float t = 0; t < 21 and i < next.size(); t += 1 / 90.f)
			{
				scene->apply(t, r.in);
				r.step(r.in.head.position, r.in.head.orientation);
				if (t < 4)
					behind = std::max(behind, r[S::hip].position.z() - r.in.head.position.z());
				if (t >= next[i].first)
				{
					const quat q = r[S::hip].orientation;
					const vec3 face = front(q);
					const float roll = std::atan2(face.x(), face.y()) / deg, off = std::remainder(roll - next[i].second, 360.f), down = std::acos(std::clamp((q * vec3(0, 1, 0)).y(), -1.f, 1.f)) / deg;
					CHECK(std::abs(off) < 15, "a los %.2f s la cadera mira a %.0f grados, no a %.0f", t, roll, next[i].second);
					CHECK(down > 65, "a los %.2f s la espalda está a %.0f grados", t, down);
					if (i == 0)
						arrived = {r[S::left_foot].position, r[S::right_foot].position};
					++i;
				}
				if (t > 4.5 and t < 4.52)
				{
					for (int side = 0; side < 2; ++side)
						CHECK((r.last.joints[S::left_foot + side].position - arrived[side]).norm() < 0.08, "al acostarse los pies llegan tarde: %.2f m", (r.last.joints[S::left_foot + side].position - arrived[side]).norm());
				}
			}
			CHECK(behind < 0.12, "al echarse la cadera se va %.2f m detrás de la cabeza", behind);
		}

		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			r.move(stand, look(0, 0, 0), floor_sit, look(0, 0, 0), 1.2, 1);
			const vec3 down{0, 0.2, 0.85};
			r.move(floor_sit, look(0, 0, 0), down, look(0, 85, 0), 1.2, 1.5);
			for (float yaw: {70.f, -70.f})
			{
				const quat aside = quat(Eigen::AngleAxisf(-yaw * deg, vec3::UnitZ())) * look(0, 85, 0);
				float most = 0;
				for (int i = 0; i < 270; ++i)
				{
					r.step(down, look(0, 85, 0).slerp(std::min(1.f, i / 50.f), aside));
					const vec3 face = front(r[S::hip].orientation);
					most = std::max(most, std::abs(std::atan2(face.x(), face.y())) / deg);
				}
				CHECK(r.last.posture == posture::lying_back, "mirar a un lado boca arriba no es rodar: %s; %s", name(r.last.posture).c_str(), r.solver.describe(r.in).c_str());
				CHECK(most < 15, "al mirar a un lado boca arriba la cadera gira %.0f grados", most);
				r.move(down, aside, down, look(0, 85, 0), 0.5, 1);
			}
		}

		for (float back: {0.35f, 0.f})
		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			const int64_t start = r.in.time;
			float after = -1;
			for (int i = 0; i < 90 * 5; ++i)
			{
				const float s = std::min(1.f, i / 90.f), k = s * s * (3 - 2 * s);
				r.step(stand + vec3(0, -0.42, back) * k, look(0, 0, 0));
				if (r.last.posture == posture::chair and after < 0)
					after = (r.in.time - start) * 1e-9f;
			}
			if (back > 0)
				CHECK(after > 0 and after < 1.15, "la silla tarda %.2f s", after);
			else
				CHECK(after < 0, "agacharse recto no es sentarse: %.2f s", after);
		}
	}

	section = "escenas";
	poses.select(posture::chair, own_chair);
	body_poses ours;
	ours.load({}, {});
	for (const auto & [scene, with_ours]: [] {
		     std::vector<std::pair<scenes::scene, bool>> res;
		     for (bool with_ours: {false, true})
			     for (const auto & scene: scenes::all())
				     res.emplace_back(scene, with_ours);
		     return res;
	     }())
	{
		runner r(with_ours ? ours : poses);
		int frames = 0, overlap = 0, changes = 0;
		float slide = 0, nearest = 1, shaking = 0, shaking_at = 0, bad_ankle = 0, bad_at = 0;
		std::array<vec3, 2> low{vec3::Constant(9), vec3::Constant(9)}, high{vec3::Constant(-9), vec3::Constant(-9)};
		vec3 last_velocity = vec3::Zero();
		auto previous = posture::standing;
		std::string history;
		std::optional<vec3> settled;
		float wanders = 0, wanders_at = 0;
		for (float t = 0; t < scene.duration(); t += 1 / 90.f)
		{
			const auto before = r.last;
			const bool had = r.has_last;
			scene.apply(t, r.in);
			r.step(r.in.head.position, r.in.head.orientation);
			++frames;
			bool quiet = false;
			for (const auto & e: scene.postures)
			{
				if (t >= e.from + 0.5 and t <= e.to and e.value != posture::standing)
				{
					quiet = true;
					if (not settled)
						settled = r[S::hip].position;
					if (const float d = (r[S::hip].position - *settled).norm(); d > wanders)
					{
						wanders = d;
						wanders_at = t;
					}
				}
				if (t >= e.from and t <= e.to and r.last.posture != e.value and history.size() < 400)
					history += " " + std::to_string(t).substr(0, 4) + "s:" + name(r.last.posture) + "(" + r.solver.describe(r.in) + ")";
			}
			if (not quiet)
				settled.reset();
			if (r.last.posture != previous)
			{
				++changes;
				previous = r.last.posture;
			}

			const auto &left = r[S::left_foot], &right = r[S::right_foot];
			if (std::abs(left.position.y() - right.position.y()) < 0.08 and r.last.posture < posture::lying_back)
			{
				float d = 1;
				for (float a: {-0.05f, 0.f, 0.05f, 0.1f, 0.15f})
				{
					for (float b: {-0.05f, 0.f, 0.05f, 0.1f, 0.15f})
					{
						const vec3 v = left.position + front(left.orientation) * a - right.position - front(right.orientation) * b;
						d = std::min(d, std::hypot(v.x(), v.z()));
					}
				}
				nearest = std::min(nearest, d);
				overlap += d < 0.075;
			}
			for (int side = 0; side < 2; ++side)
			{
				const auto & foot = r.last.joints[S::left_foot + side];
				if (had and r.last.posture == posture::standing and foot.position.y() < 0.045 * H + 0.003)
				{
					const vec3 d = foot.position - before.joints[S::left_foot + side].position;
					if (d.norm() < 0.004)
						slide += d.norm();
				}
				const vec3 shin = (r.last.joints[S::left_knee + side].position - foot.position).normalized();
				const float angle = std::acos(std::clamp(shin.dot(front(foot.orientation)), -1.f, 1.f)) / deg;
				const float bad = std::max(35 - angle, angle - 170);
				if (bad > bad_ankle)
				{
					bad_ankle = bad;
					bad_at = t;
				}
			}
			if (had and frames > 20)
			{
				const vec3 v = (r[S::hip].position - before.joints[S::hip].position) * 90;
				if (const float a = (v - last_velocity).norm() * 90; frames > 21 and a > shaking)
				{
					shaking = a;
					shaking_at = t;
				}
				last_velocity = v;
			}
			if (t > 1 and r.last.posture == posture::standing)
			{
				low[0] = low[0].cwiseMin(r[S::hip].position);
				high[0] = high[0].cwiseMax(r[S::hip].position);
			}
		}
		const vec3 range = high[0] - low[0];
		printf("%-12s pies a %.3f m, resbalan %.3f m, tobillo %.0f (%.1f s), cadera %.2f x %.2f, aceleración %.0f (%.1f s), velocidad %.1f en %d, %d cambios, sentada o acostada se va %.2f m (%.1f s)\n", scene.id, nearest, slide, bad_ankle, bad_at, range.x(), range.z(), shaking, shaking_at, r.max_speed, r.worst, changes, wanders, wanders_at);
		CHECK(history.empty(), "%s:%s", scene.id, history.c_str());
		CHECK(overlap == 0, "%s: los pies se pisan en %d fotogramas, a %.3f m", scene.id, overlap, nearest);
		CHECK(r.max_speed < 6.5, "%s: salto de %.1f m/s en %d a los %.2f s", scene.id, r.max_speed, r.worst, r.worst_at);
		CHECK(shaking < 60, "%s: la cadera da un tirón de %.0f m/s²", scene.id, shaking);
		CHECK(wanders < 0.25, "%s: la cadera se va %.2f m a los %.1f s", scene.id, wanders, wanders_at);
		CHECK(slide < 0.15, "%s: los pies resbalan %.2f m", scene.id, slide);
		CHECK(bad_ankle <= 0, "%s: tobillo imposible por %.0f grados a los %.1f s", scene.id, bad_ankle, bad_at);
	}

	section = "piernas";
	{
		auto clearance = [](const runner & r) {
			std::array<std::array<vec3, 3>, 2> p;
			for (int side = 0; side < 2; ++side)
			{
				const auto & hip = r[S::hip];
				p[side] = {hip.position + hip.orientation * vec3((side ? 0.05f : -0.05f) * H, 0, 0), r.last.joints[S::left_knee + side].position, r.last.joints[S::left_foot + side].position};
			}
			auto radius = [](int part, float t) { return (part == 0 ? std::lerp(0.075f, 0.05f, t) : std::lerp(0.05f, 0.036f, t)); };
			float worst = 1;
			for (int i = 0; i < 2; ++i)
				for (int j = 0; j < 2; ++j)
					for (float a = i ? 0 : 0.35f; a <= 1; a += 0.05f)
						for (float b = j ? 0 : 0.35f; b <= 1; b += 0.05f)
						{
							const vec3 u = p[0][i] + (p[0][i + 1] - p[0][i]) * a, v = p[1][j] + (p[1][j + 1] - p[1][j]) * b;
							worst = std::min(worst, (u - v).norm() - radius(i, a) - radius(j, b));
						}
			return worst;
		};
		for (const auto & [p, seat]: {std::pair{posture::chair, chair}, std::pair{posture::floor, floor_sit}})
		{
			for (size_t i = 0; i < poses.count(p); ++i)
			{
				poses.select(p, i);
				runner r(poses);
				r.stay(stand, look(0, 0, 0), 0.5);
				r.move(stand, look(0, 0, 0), seat, look(0, 0, 0), 1.2, 2.5);
				const float d = clearance(r);
				CHECK(d > -0.02, "%s, pose %zu (%s): las piernas se meten %.3f m una en la otra", name(p).c_str(), i, poses.get(p).title.c_str(), -d);
			}
		}
		for (const auto & [p, middle, head, q]: {
		             std::tuple{posture::lying_back, floor_sit, vec3(0, 0.18, 0.9), look(0, 85, 0)},
		             std::tuple{posture::lying_front, vec3(0, 0.7, -0.5), vec3(0, 0.2, -0.8), look(0, -70, 0)},
		             std::tuple{posture::lying_side, floor_sit, vec3(0.7, 0.25, 0.1), look(0, 0, 85)},
		             std::tuple{posture::lying_side, floor_sit, vec3(-0.7, 0.25, 0.1), look(0, 0, -85)},
		     })
		{
			for (size_t i = 0; i < poses.count(p); ++i)
			{
				poses.select(p, i);
				runner r(poses);
				r.stay(stand, look(0, 0, 0), 0.5);
				r.move(stand, look(0, 0, 0), middle, look(0, 0, 0), 1.5, 0.7);
				r.move(middle, look(0, 0, 0), head, q, 1.5, 2.5);
				const float d = clearance(r);
				CHECK(r.last.posture == p, "%s: detecta %s", name(p).c_str(), name(r.last.posture).c_str());
				CHECK(d > -0.02, "%s, pose %zu (%s): las piernas se meten %.3f m una en la otra", name(p).c_str(), i, poses.get(p).title.c_str(), -d);
			}
		}
	}

	section = "poses SP";
	{
		const auto state = std::filesystem::temp_directory_path() / ("poses-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
		std::ofstream(state) << R"({"floor": "Side Sit", "lying_back": "Lay Back", "lying_side": "SP - Lay Side", "chair": "Unknown"})";
		body_poses saved;
		saved.load({}, state);
		std::filesystem::remove(state);
		CHECK(saved.get(posture::floor).title == "SP - Side Sit", "%s", saved.get(posture::floor).title.c_str());
		CHECK(saved.get(posture::lying_back).title == "SP - Lay Back", "%s", saved.get(posture::lying_back).title.c_str());
		CHECK(saved.get(posture::lying_side).title == "SP - Lay Side", "%s", saved.get(posture::lying_side).title.c_str());
		CHECK(saved.index(posture::chair) == 0, "una pose que no existe no se elige");
	}
	{
		body_poses own;
		own.load({}, {});
		for (auto p: {posture::chair, posture::floor, posture::lying_back, posture::lying_front, posture::lying_side, posture::all_fours})
		{
			CHECK(own.count(p) >= 4, "%s: solo %zu poses", name(p).c_str(), own.count(p));
			CHECK(own.titles(p).size() == own.count(p), "%s: títulos", name(p).c_str());
			for (const auto & title: own.titles(p))
			{
				CHECK(title.starts_with("SP - "), "%s: %s", name(p).c_str(), title.c_str());
				CHECK(std::ranges::count(own.titles(p), title) == 1, "%s: %s está repetida", name(p).c_str(), title.c_str());
			}
			own.select(p, 1000);
			CHECK(own.index(p) == 0, "una pose que no existe no se elige");

			for (size_t i = 0; i < own.count(p); ++i)
			{
				own.select(p, i);
				runner r(own);
				r.solver.set_height(H);
				r.solver.set_posture(p);
				const bool elbows = p == posture::lying_front;
				const vec3 head = p == posture::chair ? chair : p == posture::floor ? floor_sit
				                                        : p == posture::all_fours ? vec3(0, 0.82, -0.6)
				                                        : elbows ? vec3(0, 0.46, -0.75)
				                                                 : vec3(0, 0.2, 0.85);
				const quat q = p == posture::lying_back ? look(0, 85, 0) : p == posture::lying_side ? look(0, 0, 88) : look(0, 0, 0);
				r.stay(stand, look(0, 0, 0), 0.5);
				r.move(stand, look(0, 0, 0), head, q, 1.5, 4);
				CHECK(r.last.posture == p, "%s elegida: %s", name(p).c_str(), name(r.last.posture).c_str());
				const std::string what = name(p) + " " + own.get(p).title;
				check_body(r, 0.03, what.c_str());
				const vec3 before = r[S::left_foot].position;
				float moved = 0, fastest = 0;
				r.max_speed = 0;
				for (int k = 0; k < 360; ++k)
				{
					r.step(head, q);
					moved = std::max(moved, (r[S::left_foot].position - before).norm());
					fastest = std::max(fastest, r.max_speed);
				}
				if (own.get(p).idle == body_pose::motion::none)
					CHECK(moved < 0.02, "%s: el pie se va %.3f m", what.c_str(), moved);
				else
				{
					CHECK(moved > 0.06 and moved < 0.4, "%s: el pie se mueve %.3f m", what.c_str(), moved);
					CHECK(fastest < 0.6, "%s: las piernas se mueven a %.2f m/s", what.c_str(), fastest);
				}
			}
		}

		own.select(posture::all_fours, 0);
		runner r(own);
		r.solver.set_height(H);
		r.solver.set_posture(posture::all_fours);
		r.stay(stand, look(0, 0, 0), 0.5);
		r.move(stand, look(0, 0, 0), {0, 0.82, -0.6}, look(0, 0, 0), 1.5, 3);
		const float hip = r[S::hip].position.y();
		float last_chest = 10;
		for (float y: {0.82f, 0.7f, 0.55f, 0.4f, 0.3f})
		{
			r.move(r.in.head.position, look(0, 0, 0), {0, y, -0.62}, look(0, 0, 0), 0.7, 1.5);
			CHECK(std::abs(r[S::hip].position.y() - hip) < 0.02, "al bajar la cabeza a %.2f m la cadera baja de %.2f a %.2f m", y, hip, r[S::hip].position.y());
			CHECK(r[S::chest].position.y() < last_chest - 0.02 or y == 0.82f, "la cabeza baja a %.2f m y el pecho se queda a %.2f m", y, r[S::chest].position.y());
			last_chest = r[S::chest].position.y();
			for (int side = 0; side < 2; ++side)
			{
				const vec3 knee = r.last.joints[S::left_knee + side].position, foot = r.last.joints[S::left_foot + side].position;
				const vec3 thigh = (r[S::hip].position - knee).normalized(), shin = (foot - knee).normalized();
				CHECK(thigh.y() > 0.93 and std::abs(shin.y()) < 0.2, "las piernas no están en L: muslo %.2f espinilla %.2f", thigh.y(), shin.y());
			}
		}
	}

	section = "rodillas clavadas";
	{
		body_poses own;
		own.load({}, {});
		for (size_t i = 0; i < own.count(posture::all_fours); ++i)
		{
			own.select(posture::all_fours, i);
			const std::string & title = own.get(posture::all_fours).title;
			for (float eyes: {0.82f, 0.6f, 0.36f})
			{
				runner r(own);
				r.solver.set_height(H);
				r.solver.set_posture(posture::all_fours);
				r.stay(stand, look(0, 0, 0), 0.3);
				const vec3 start{0, eyes, -0.6};
				r.move(stand, look(0, 0, 0), start, look(0, 0, 0), 1.5, 3);
				const auto before = r.last;
				float knee = 0, foot = 0;
				auto go = [&](vec3 from, vec3 to) {
					for (float t = 0; t < 1.6; t += 1 / 90.f)
					{
						const float s = std::min(1.f, t / 0.8f);
						r.step(from + (to - from) * s * s * (3 - 2 * s), look(0, 0, 0));
						for (int side = 0; side < 2; ++side)
						{
							knee = std::max(knee, (r.last.joints[S::left_knee + side].position - before.joints[S::left_knee + side].position).norm());
							foot = std::max(foot, (r.last.joints[S::left_foot + side].position - before.joints[S::left_foot + side].position).norm());
						}
					}
				};
				const vec3 back = start + vec3(0, 0, 0.16), ahead = start + vec3(0, 0, -0.14);
				go(start, back);
				const float hip_back = r[S::hip].position.z() - before.joints[S::hip].position.z(), lower = before.joints[S::hip].position.y() - r[S::hip].position.y();
				go(back, ahead);
				const float hip_ahead = before.joints[S::hip].position.z() - r[S::hip].position.z();
				go(ahead, start);
				CHECK(r.last.posture == posture::all_fours, "%s: %s", title.c_str(), name(r.last.posture).c_str());
				const auto & feet = own.get(posture::all_fours).feet;
				const bool heels = own.get(posture::all_fours).hip_height < 0.2, one_ahead = std::abs(feet[0].knee->z() - feet[1].knee->z()) > 0.1;
				CHECK(foot < (heels ? 0.15 : one_ahead ? 0.09 : 0.06) and knee < (heels or one_ahead ? 0.22 : 0.09), "%s, ojos a %.2f m: resbalan los pies %.3f m y las rodillas %.3f m", title.c_str(), eyes, foot, knee);
				CHECK(hip_back > 0.07 and hip_ahead > (heels ? 0.05 : 0.07), "%s, ojos a %.2f m: la cadera va %.2f m atrás y %.2f adelante", title.c_str(), eyes, hip_back, hip_ahead);
				CHECK(lower > -0.03, "%s: atrás, la cadera sube %.2f m", title.c_str(), -lower);
				CHECK((r[S::hip].position - before.joints[S::hip].position).norm() < (heels ? 0.12 : 0.06), "%s: la cadera se queda a %.2f m de su sitio", title.c_str(), (r[S::hip].position - before.joints[S::hip].position).norm());
				if (argc > 2)
					printf("%s ojos %.2f: atrás %.2f (baja %.2f), adelante %.2f, rodillas %.3f, pies %.3f\n", title.c_str(), eyes, hip_back, lower, hip_ahead, knee, foot);
			}
		}

		{
			own.select(posture::all_fours, 1);
			runner r(own);
			r.solver.set_height(H);
			auto go = [&](vec3 from, vec3 to, float time) {
				for (float t = 0; t < time; t += 1 / 90.f)
				{
					const float s = t / time;
					const vec3 head = from + (to - from) * s * s * (3 - 2 * s);
					const bool down = head.y() < 1.1f;
					for (int side = 0; side < 2; ++side)
						r.in.hands[side] = S::pose{down ? vec3(side ? 0.3 : -0.3, 0.06, -0.9) : vec3(side ? 0.25 : -0.25, 1.05, -0.2), quat::Identity()};
					r.step(head, look(0, head.y() < 0.5f ? -8 : -15, 0));
				}
			};
			const vec3 up{0, 1.65, 0}, knees{0, 0.8, -0.58}, low{0, 0.4, -0.75}, back = low + vec3(0, 0, 0.16), ahead = low + vec3(0, 0, -0.14);
			go(up, up, 1);
			go(up, knees, 1.2);
			go(knees, low, 1);
			go(low, low, 1);
			const vec3 foot = r[S::left_foot].position;
			go(low, back, 1);
			go(back, ahead, 1.2);
			go(ahead, ahead, 0.6);
			go(ahead, back, 1.2);
			CHECK(r.last.posture == posture::all_fours, "con el pecho abajo, al mecerse pasa a %s", name(r.last.posture).c_str());
			CHECK((r[S::left_foot].position - foot).norm() < 0.06, "con el pecho abajo, al mecerse los pies resbalan %.3f m", (r[S::left_foot].position - foot).norm());
		}

		own.select(posture::all_fours, 0);
		runner r(own);
		r.solver.set_height(H);
		r.solver.set_posture(posture::all_fours);
		r.stay(stand, look(0, 0, 0), 0.3);
		r.move(stand, look(0, 0, 0), {0, 0.8, -0.6}, look(0, 0, 0), 1.5, 2);
		const float start = r[S::hip].position.z();
		float both = 0, starting = 0;
		auto last = r.last;
		for (float t = 0; t < 4; t += 1 / 90.f)
		{
			r.step({0, 0.8, -0.6f - 0.4f * std::min(t, 3.f)}, look(0, 0, 0));
			const float a = (r[S::left_knee].position - last.joints[S::left_knee].position).norm() * 90, b = (r[S::right_knee].position - last.joints[S::right_knee].position).norm() * 90;
			auto & fastest = t < 1.1 ? starting : both;
			fastest = std::max(fastest, std::min(a, b));
			last = r.last;
		}
		CHECK(std::abs(start - r[S::hip].position.z() - 1.2) < 0.2, "al gatear 1.2 m la cadera va %.2f m", start - r[S::hip].position.z());
		CHECK(both < 0.5, "al gatear, las dos rodillas se deslizan a la vez a %.2f m/s", both);
		CHECK(starting < 1.5, "al empezar a gatear, las dos rodillas se deslizan a la vez a %.2f m/s", starting);
		if (argc > 2)
			printf("gatear: rodilla apoyada a %.2f m/s, al empezar %.2f\n", both, starting);
	}

	section = "codos a cuatro patas";
	for (size_t i = 0; i < poses.count(posture::all_fours); ++i)
	{
		body_poses own;
		own.load({}, {});
		own.select(posture::all_fours, i);
		const std::string title = own.get(posture::all_fours).title;
		struct arms
		{
			float apart, forward, bend, lowest;
		};
		auto measure = [&](float eyes, vec3 hand) {
			runner r(own);
			r.solver.set_height(H);
			r.solver.set_posture(posture::all_fours);
			r.stay(stand, look(0, 0, 0), 0.3);
			const vec3 head{0, eyes, -0.6};
			r.in.hands = {S::pose{{-hand.x(), hand.y(), head.z() + hand.z()}}, S::pose{{hand.x(), hand.y(), head.z() + hand.z()}}};
			r.move(stand, look(0, 0, 0), head, look(0, 0, 0), 1.5, 2);
			const vec3 left = r[S::left_elbow].position, right = r[S::right_elbow].position, wrist = r.in.hands[1]->position;
			const vec3 shoulder = r[S::chest].position + vec3(0.19, 0, -0.1);
			return arms{right.x() - left.x(), head.z() - right.z(), std::acos(std::clamp((wrist - right).normalized().dot((shoulder - right).normalized()), -1.f, 1.f)) / deg, std::min(left.y(), right.y())};
		};
		float last = 0;
		for (float eyes: {0.8f, 0.68f, 0.56f, 0.44f, 0.34f})
		{
			const auto a = measure(eyes, {0.24, 0.06, -0.12});
			CHECK(a.apart > last - 0.005, "%s, ojos a %.2f m: los codos se cierran, de %.2f a %.2f m", title.c_str(), eyes, last, a.apart);
			CHECK(a.lowest > 0.03, "%s, ojos a %.2f m: codo a %.2f m del suelo", title.c_str(), eyes, a.lowest);
			last = a.apart;
		}
		const auto high = measure(0.8, {0.24, 0.06, -0.12}), low = measure(0.34, {0.24, 0.06, -0.12});
		CHECK(low.apart > high.apart + 0.12, "%s: los codos solo se abren de %.2f a %.2f m", title.c_str(), high.apart, low.apart);
		const auto forward = measure(0.34, {0.22, 0.05, -0.5}), aside = measure(0.34, {0.42, 0.05, -0.15});
		CHECK(forward.bend > 145 and forward.forward > 0.1, "%s, manos adelante: codo a %.0f grados y %.2f m", title.c_str(), forward.bend, forward.forward);
		CHECK(aside.bend > 60 and aside.bend < 135 and aside.apart > 0.6, "%s, manos a los lados: codo a %.0f grados, separados %.2f m", title.c_str(), aside.bend, aside.apart);
		if (argc > 2)
			printf("%s: codos a %.2f m arriba y %.2f abajo; adelante %.0f grados, a los lados %.0f grados y %.2f m\n", title.c_str(), high.apart, low.apart, forward.bend, aside.bend, aside.apart);
	}

	section = "mirar atrás";
	for (const vec3 & seat: {chair, floor_sit})
	{
		for (const auto & [head, body, seconds, turns]: {std::tuple{80.f, 0.f, 6.f, false}, {130.f, 60.f, 3.f, false}, {-150.f, -70.f, 2.5f, false}, {60.f, 50.f, 4.f, false}, {60.f, 50.f, 12.f, false}, {90.f, 90.f, 9.f, true}})
		{
			runner r(poses);
			auto hands = [&](float yaw) {
				for (int side = 0; side < 2; ++side)
					r.in.hands[side] = {seat + look(yaw, 0, 0) * vec3(side ? 0.2 : -0.2, -0.45, -0.3), look(yaw, 0, 0)};
			};
			r.stay(stand, look(0, 0, 0), 0.5);
			r.move(stand, look(0, 0, 0), seat, look(0, 0, 0), 1.2, 0);
			hands(0);
			r.stay(seat, look(0, 0, 0), 3);
			const vec3 left = r[S::left_foot].position, right = r[S::right_foot].position;
			float feet = 0;
			for (float t = 0; t < seconds; t += 1 / 90.f)
			{
				const float k = std::min(1.f, t / 0.8f);
				hands(body * k);
				r.step(seat, look(head * k, 0, 0));
				feet = std::max({feet, (r[S::left_foot].position - left).norm(), (r[S::right_foot].position - right).norm()});
			}
			if (turns)
				CHECK(feet > 0.2, "gira con la silla y los pies solo se mueven %.2f m", feet);
			else
				CHECK(feet < (seat == floor_sit and seconds > 10 ? 0.5 : 0.03), "mira a %.0f grados y los pies se mueven %.2f m", head, feet);
		}
	}

	section = "twerk";
	{
		struct dancer
		{
			const char * name;
			vec3 neck, left, right;
			float bounce;
			bool enabled, expected;
			bool skeleton = false;
		};
		const vec3 knee_l{-0.2, -0.58, -0.02}, knee_r{0.2, -0.58, -0.02};
		for (const auto & d: {
		             dancer{"manos en las rodillas", {0, 1.17, -0.25}, knee_l, knee_r, 0.015, true, true},
		             dancer{"con el esqueleto del visor", {0, 1.17, -0.25}, knee_l, knee_r, 0.015, true, true, true},
		             dancer{"manos en los muslos", {0, 1.35, -0.17}, {-0.17, -0.62, 0.08}, {0.17, -0.62, 0.08}, 0.012, true, true},
		             dancer{"muy abajo", {0, 0.98, -0.1}, {-0.22, -0.42, -0.25}, {0.22, -0.42, -0.25}, 0.015, true, true},
		             dancer{"casilla apagada", {0, 1.17, -0.25}, knee_l, knee_r, 0.015, false, false},
		             dancer{"descansa sobre las rodillas", {0, 1.17, -0.25}, knee_l, knee_r, 0, true, false},
		             dancer{"baila de pie", {0, 1.55, 0}, {-0.22, -0.45, -0.26}, {0.22, -0.45, -0.26}, 0.015, true, false},
		             dancer{"se inclina sin apoyarse", {0, 1.33, -0.2}, {-0.3, -0.1, -0.4}, {0.3, -0.1, -0.4}, 0.015, true, false},
		     })
		{
			runner r(poses);
			auto play = [&](float seconds, vec3 from, vec3 to, bool hands_up, float bounce) {
				float low = 9, high = -9;
				for (float t = 0; t < seconds; t += 1 / 90.f)
				{
					const float x = std::min(1.f, t / 1.2f), k = x * x * (3 - 2 * x);
					const vec3 neck = from + (to - from) * k + bounce * std::sin(2 * std::numbers::pi_v<float> * 2 * t) * vec3(0, 1, 0.4);
					r.in.hands = {S::pose{neck + (hands_up ? vec3(-0.15, 0.5, -0.1) : d.left)}, S::pose{neck + (hands_up ? vec3(0.15, 0.5, -0.1) : d.right)}};
					r.in.dance = d.enabled;
					if (d.skeleton)
						r.in.joints = upright(neck + vec3(0, 0.103, -0.082), 0);
					r.step(neck + vec3(0, 0.103, -0.082), look(0, 0, 0));
					if (t > seconds - 1)
					{
						const float pitch = front(r[S::hip].orientation).y();
						low = std::min(low, pitch);
						high = std::max(high, pitch);
					}
				}
				return std::asin(std::clamp(high - low, -1.f, 1.f)) / deg;
			};
			const vec3 up{0, 1.55, 0};
			play(1, up, up, false, 0);
			const float dancing = play(5, up, d.neck, false, d.bounce);
			CHECK(d.expected ? dancing > 25 : dancing < 10, "%s: la cadera gira %.0f grados", d.name, dancing);
			if (d.expected)
			{
				const float apart = std::abs(r[S::left_knee].position.x() - r[S::right_knee].position.x());
				CHECK(apart > 0.35, "%s: las rodillas están a %.2f m", d.name, apart);
				const float raised = play(4, d.neck, d.neck, true, d.bounce);
				CHECK(raised > 25, "%s: con las manos arriba la cadera gira %.0f grados", d.name, raised);
				const float stopped = play(4, d.neck, up, false, 0);
				CHECK(stopped < 3, "%s: al levantarse la cadera sigue girando %.0f grados", d.name, stopped);
				const float feet = (r[S::left_foot].position - r[S::right_foot].position).norm();
				CHECK(feet < 0.25, "%s: al levantarse los pies se quedan a %.2f m", d.name, feet);
			}
			CHECK(r.last.posture == posture::standing, "%s: detecta %s", d.name, name(r.last.posture).c_str());
			CHECK(r.max_speed < 5.8, "%s: salto de %.1f m/s en %d", d.name, r.max_speed, r.worst);
		}
	}

	section = "piernas humanas";
	choose_poses();
	{
		auto apart = [](const S::result & r) {
			std::array<std::array<vec3, 4>, 2> legs;
			for (int side = 0; side < 2; ++side)
			{
				const auto &hip = r.joints[S::hip], &foot = r.joints[S::left_foot + side];
				const vec3 root = hip.position + hip.orientation * vec3((side ? 1 : -1) * 0.09, 0, 0), knee = r.joints[S::left_knee + side].position;
				legs[side] = {root + (knee - root) * 0.45, knee, foot.position, foot.position + foot.orientation * vec3(0, 0, -0.16)};
			}
			float res = 1;
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j)
					for (float s = 0; s <= 1; s += 0.1f)
						for (float u = 0; u <= 1; u += 0.1f)
							res = std::min(res, (legs[0][i] + (legs[0][i + 1] - legs[0][i]) * s - legs[1][j] - (legs[1][j + 1] - legs[1][j]) * u).norm());
			return res;
		};
		for (const auto & [name, head]: {std::pair{"de pie", stand}, {"en una silla", chair}})
		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			r.move(stand, look(0, 0, 0), head, look(0, 0, 0), 1.2, 3);
			float nearest = 1, at = 0;
			r.max_speed = 0;
			for (float t = 0; t < 6; t += 1 / 90.f)
			{
				const float up = std::min(1.f, t), inwards = 0.27f * std::clamp(std::min(t - 1.5f, 5.f - t), 0.f, 1.f);
				for (int side = 0; side < 2; ++side)
					r.in.feet[side] = moved_hand({(side ? -1 : 1) * inwards, 0.35f * up, -0.25f * up}, quat::Identity());
				r.step(head, look(0, 0, 0));
				if (const float d = apart(r.last); d < nearest)
				{
					nearest = d;
					at = t;
				}
			}
			printf("piernas %s (%s): al cruzarlas, sus huesos quedan a %.3f m (%.1f s), %.1f m/s a los %.1f s\n", name, poses.get(posture::chair).title.c_str(), nearest, at, r.max_speed, r.worst_at);
			CHECK(nearest > 0.04, "%s: las piernas se atraviesan, a %.3f m a los %.1f s", name, nearest, at);
			CHECK(r.max_speed < 6, "%s: salto de %.1f m/s en %d", name, r.max_speed, r.worst);

			runner k(poses);
			k.stay(stand, look(0, 0, 0), 1);
			k.move(stand, look(0, 0, 0), head, look(0, 0, 0), 1.2, 3);
			for (float t = 0; t < 2.5; t += 1 / 90.f)
			{
				const float up = std::min(1.f, t);
				k.in.feet[1] = moved_hand({0, 0.75f * up, -0.75f * up}, quat::Identity());
				k.step(head, look(0, 0, 0));
			}
			const vec3 shin = (k[S::right_foot].position - k[S::right_knee].position).normalized(), toes = front(k[S::right_foot].orientation);
			const float raised = std::acos(std::clamp(-shin.y(), -1.f, 1.f)) / deg, bent = std::acos(std::clamp(shin.dot(toes), -1.f, 1.f)) / deg;
			printf("patada %s: la espinilla sube %.0f grados y el pie queda a %.0f grados de ella\n", name, raised, bent);
			CHECK(raised < 40 or (bent > 70 and bent < 115), "%s: con la pierna a %.0f grados el pie queda a %.0f", name, raised, bent);
		}
	}

	section = "rodilla, pie y mixto";
	{
		struct leg
		{
			vec3 hip, knee, foot;
			float bent() const
			{
				return std::acos(std::clamp((hip - knee).normalized().dot((foot - knee).normalized()), -1.f, 1.f)) / deg;
			}
		};
		static constexpr std::array names{"rodilla", "pie", "mixto"};
		const int detail = getenv("PIERNAS") ? atoi(getenv("PIERNAS")) : 0;
		struct place
		{
			std::string name;
			vec3 head;
			quat q;
			posture group;
			size_t pose = 0;
		};
		std::vector<place> places{{"de pie", stand, look(0, 0, 0), posture::standing}};
		for (const place & p: {place{"silla", chair, look(0, 0, 0), posture::chair}, {"suelo", floor_sit, look(0, 0, 0), posture::floor}, {"boca arriba", {0, 0.2, 0.8}, look(0, 85, 0), posture::lying_back}, {"boca abajo", {0, 0.2, -0.8}, look(0, -70, 0), posture::lying_front}})
		{
			for (size_t i = 0; i < poses.count(p.group); ++i)
			{
				poses.select(p.group, i);
				if (poses.get(p.group).idle == shauna::fbt::simulation::body_pose::motion::none and (detail == 2 or poses.get(p.group).title == "SP - Classic"))
					places.push_back({p.name, p.head, p.q, p.group, i});
			}
		}
		for (const auto & at: places)
		{
			const vec3 head = at.head;
			const quat q = at.q;
			if (at.group != posture::standing)
				poses.select(at.group, at.pose);
			const std::string full = at.name + (at.group == posture::standing ? "" : " " + poses.get(at.group).title);
			const char * name = full.c_str();
			for (const auto & [what, direction]: {std::pair{"arriba", vec3(0, 1, 0)}, {"adelante", vec3(0, 0, -1)}, {"patada", vec3(0, 0.7, -0.7)}, {"afuera", vec3(1, 0.3, 0)}, {"abajo", vec3(0, -1, 0)}, {"atrás", vec3(0, 0.2, 1)}})
			{
				for (auto mode: {leg_control::knee, leg_control::foot, leg_control::mixed})
				{
					runner r(poses);
					r.in.legs = mode;
					r.stay(stand, look(0, 0, 0), 1);
					if (head != stand)
						r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
					const auto expected = r.last.posture;
					auto now = [&] { return leg{r[S::hip].position, r[S::right_knee].position, r[S::right_foot].position}; };
					const leg rest = now();
					const vec3 other = r[S::left_foot].position;
					r.max_speed = 0;
					r.in.feet[1] = moved_hand(vec3::Zero(), quat::Identity());
					r.stay(head, q, 0.5);
					if (mode != leg_control::foot)
						CHECK((now().foot - rest.foot).norm() < 0.03 and (now().knee - rest.knee).norm() < 0.04, "%s, %s: al empezar, la rodilla se va %.2f m y el pie %.2f", name, names[int(mode)], (now().knee - rest.knee).norm(), (now().foot - rest.foot).norm());
					if (detail == 2 and what == std::string("arriba"))
						printf("empieza %-26s %-8s rodilla %.2f pie %.2f\n", name, names[int(mode)], (now().knee - rest.knee).norm(), (now().foot - rest.foot).norm());
					std::array<leg, 3> steps;
					for (int i = 0; i <= 180; ++i)
					{
						r.in.feet[1] = moved_hand(direction.normalized() * 0.6 * std::min(1.f, i / 150.f), quat::Identity());
						r.step(head, q);
						if (i == 40 or i == 80 or i == 180)
							steps[i / 80] = now();
					}
					if (detail == 1 and mode != leg_control::foot)
					{
						printf("%-22s %-9s %-8s", name, what, names[int(mode)]);
						for (const auto & s: steps)
						{
							const vec3 k = s.knee - rest.knee, f = s.foot - rest.foot;
							printf(" | rod %+.2f %+.2f %+.2f pie %+.2f %+.2f %+.2f (%.0f)", k.x(), k.y(), -k.z(), f.x(), f.y(), -f.z(), s.bent());
						}
						printf("  %.1f m/s\n", r.max_speed);
					}
					if (mode != leg_control::foot)
						CHECK(r.max_speed < 5, "%s, %s, %s: salto de %.1f m/s en %d a los %.2f s", name, what, names[int(mode)], r.max_speed, r.worst, r.worst_at);
					CHECK(r.last.posture == expected, "%s, %s: cambia de postura", name, what);
					CHECK((r[S::left_foot].position - other).norm() < 0.12, "%s, %s, %s: el otro pie se movió %.2f m", name, what, names[int(mode)], (r[S::left_foot].position - other).norm());
					if (head == stand and direction.y() > 0.9 and mode != leg_control::foot)
					{
						const vec3 k = steps[0].knee - rest.knee, shin = (steps[0].foot - steps[0].knee).normalized();
						CHECK(k.y() > 0.07 and -k.z() > 0.2, "%s: la rodilla sube %.2f y sale %.2f m", names[int(mode)], k.y(), -k.z());
						CHECK(-shin.y() > 0.93, "%s: la espinilla no cuelga", names[int(mode)]);
						CHECK(steps[2].knee.y() - rest.knee.y() > 0.3, "%s: la rodilla solo llega a %.2f m", names[int(mode)], steps[2].knee.y() - rest.knee.y());
					}
					for (int i = 150; i >= 0; --i)
					{
						r.in.feet[1] = moved_hand(direction.normalized() * 0.6 * (i / 150.f), quat::Identity());
						r.step(head, q);
					}
					r.stay(head, q, 0.5);
					if (mode != leg_control::foot)
						CHECK((now().foot - rest.foot).norm() < 0.04 and (now().knee - rest.knee).norm() < 0.05, "%s, %s, %s: al volver, la rodilla queda a %.2f m y el pie a %.2f", name, what, names[int(mode)], (now().knee - rest.knee).norm(), (now().foot - rest.foot).norm());
					r.in.feet[1].reset();
					r.stay(head, q, 1);
					CHECK((now().foot - rest.foot).norm() < 0.03, "%s, %s, %s: al soltarlo, el pie queda a %.2f m", name, what, names[int(mode)], (now().foot - rest.foot).norm());
				}
			}
		}
	}

	for (auto mode: {leg_control::foot, leg_control::mixed})
	{
		runner r(poses);
		r.in.legs = mode;
		r.in.feet_reach = 3;
		r.stay(stand, look(0, 0, 0), 1);
		r.max_speed = 0;
		float highest_knee = 0, at = 0;
		for (int i = 0; i <= 90; ++i)
		{
			r.in.feet[1] = moved_hand(vec3(0, 0.25, -0.3) * std::min(1.f, i / 60.f), quat::Identity());
			r.step(stand, look(0, 0, 0));
			if (i == 20)
				at = r[S::right_knee].position.y();
			highest_knee = std::max(highest_knee, r[S::right_knee].position.y());
		}
		const vec3 thigh = (r[S::hip].position - r[S::right_knee].position).normalized(), shin = (r[S::right_foot].position - r[S::right_knee].position).normalized();
		const float bent = std::acos(std::clamp(thigh.dot(shin), -1.f, 1.f)) / deg;
		printf("patada con la mano, %s: rodilla a %.2f m al empezar y %.2f como mucho, pie a %.2f m con la pierna a %.0f grados, %.1f m/s\n", mode == leg_control::foot ? "pie" : "mixto", at, highest_knee, r[S::right_foot].position.y(), bent, r.max_speed);
		if (mode == leg_control::mixed)
			CHECK(bent > 145 and r[S::right_foot].position.y() > 0.6 and r.max_speed < 8, "la patada mixta no estira la pierna");
	}

	section = "casillas de postura";
	for (const auto [fours, lying_front]: {std::pair{true, true}, {false, true}, {true, false}, {false, false}})
	{
		const std::string what = std::string(fours ? "con" : "sin") + " cuatro patas, " + (lying_front ? "con" : "sin") + " boca abajo";
		for (float bed: {0.f, 0.41f})
		{
			runner r(poses);
			r.in.detect_all_fours = fours;
			r.in.detect_lying_front = lying_front;
			std::set<posture> seen;
			int changes = 0;
			float under = 1, under_at = 0;
			int lowest = 0;
			posture last = posture::standing;
			std::vector<std::string> order;
			auto go = [&](vec3 from, quat a, vec3 to, quat b, float time, float wait, bool hands_down) {
				for (float t = 0; t < time + wait; t += 1 / 90.f)
				{
					float s = std::min(1.f, t / time);
					s = s * s * (3 - 2 * s);
					const vec3 head = from + (to - from) * s;
					for (int side = 0; side < 2; ++side)
						r.in.hands[side] = S::pose{hands_down ? vec3((side ? 0.27 : -0.27), bed + 0.05, head.z() + 0.02) : vec3(head.x() + (side ? 0.25 : -0.25), std::max(bed + 0.1f, head.y() - 0.6f), head.z() - 0.1), quat::Identity()};
					r.step(head, a.slerp(s, b));
					seen.insert(r.last.posture);
					if (r.last.posture != last)
					{
						++changes;
						last = r.last.posture;
						order.push_back(name(last));
					}
					for (auto i: {S::left_knee, S::right_knee, S::left_foot, S::right_foot, S::hip})
					{
						if (r[i].position.y() < under)
						{
							under = r[i].position.y();
							under_at = r.in.time * 1e-9f - 1;
							lowest = i;
						}
					}
				}
			};
			const vec3 knees{0, bed + 0.72f, -0.55}, front{0, bed + 0.17f, -1.0};
			go(stand, look(0, 0, 0), stand, look(0, 0, 0), 0.1, 1, false);
			go(stand, look(0, 0, 0), knees, look(0, -25, 0), 1.3, 1.5, true);
			go(knees, look(0, -25, 0), front, look(0, -20, 0), 1.3, 4, true);
			const auto down = r.last.posture;
			const float hip_down = r[S::hip].position.y();
			std::string path;
			for (const auto & i: order)
				path += " " + i;
			printf("%s, a %.2f m:%s; cadera a %.2f m, %.1f m/s en %d a los %.1f s, lo más bajo %.3f m (%d a los %.1f s)\n", what.c_str(), bed, path.c_str(), hip_down, r.max_speed, r.worst, r.worst_at, under, lowest, under_at);
			if (not fours)
				CHECK(not seen.contains(posture::all_fours), "%s, a %.2f m: se pone a cuatro patas", what.c_str(), bed);
			if (not lying_front)
				CHECK(not seen.contains(posture::lying_front), "%s, a %.2f m: se pone boca abajo", what.c_str(), bed);
			if (fours and not lying_front)
				CHECK(down == posture::all_fours, "%s, a %.2f m: acaba %s", what.c_str(), bed, name(down).c_str());
			if (not fours and not lying_front)
				CHECK(down == posture::lying_side, "%s, a %.2f m: acaba %s", what.c_str(), bed, name(down).c_str());
			if (lying_front)
				CHECK(down == posture::lying_front, "%s, a %.2f m: acaba %s", what.c_str(), bed, name(down).c_str());
			CHECK(changes <= 4, "%s, a %.2f m: cambia %d veces de postura:%s", what.c_str(), bed, changes, path.c_str());
			CHECK(r.max_speed < 7, "%s, a %.2f m: salto de %.1f m/s en %d a los %.1f s", what.c_str(), bed, r.max_speed, r.worst, r.worst_at);
			CHECK(under > 0, "%s, a %.2f m: el cuerpo baja a %.2f m", what.c_str(), bed, under);
		}
		for (auto p: {posture::all_fours, posture::lying_front})
		{
			runner r(poses);
			r.in.detect_all_fours = fours;
			r.in.detect_lying_front = lying_front;
			r.solver.set_posture(p);
			r.stay({0, 0.5, -0.6}, look(0, -20, 0), 2);
			CHECK(r.last.posture == p, "%s: en el menú se elige %s y sale %s", what.c_str(), name(p).c_str(), name(r.last.posture).c_str());
		}
	}

	section = "vuelta de la rodilla";
	{
		for (float period: {0.9f, 1.3f, 2.f})
		{
			runner r(poses);
			r.solver.set_posture(posture::all_fours);
			const vec3 head{0, 0.68, -0.3};
			r.stay(head, look(0, 0, 0), 4);
			float highest = 0, turned = 0;
			for (float t = 0; t < 8; t += 1 / 90.f)
			{
				const float s = std::sin(2 * std::numbers::pi_v<float> * t / period) * std::min(1.f, t);
				const auto before = r.last;
				r.step(head + vec3(0, 0.09 * s, 0.19 * s), look(0, -20, 0));
				for (int i: {S::left_knee, S::right_knee})
				{
					highest = std::max(highest, r.last.joints[i].position.y());
					turned = std::max(turned, before.joints[i].orientation.angularDistance(r.last.joints[i].orientation) * 90 / deg);
				}
			}
			printf("a cuatro patas, cada %.1f s: rodillas hasta %.2f m, giran a %.0f grados/s\n", period, highest, turned);
			CHECK(highest < 0.2, "cada %.1f s una rodilla sube a %.2f m", period, highest);
			CHECK(turned < 330, "cada %.1f s una rodilla gira a %.0f grados/s", period, turned);
		}
		runner r(poses);
		r.solver.set_posture(posture::floor);
		r.stay(floor_sit, look(0, 0, 0), 3);
		const vec3 low = floor_sit + vec3(0, -0.36, -0.55);
		float highest = 0;
		r.max_speed = 0;
		r.solver.set_posture(posture::lying_front);
		for (float t = 0; t < 3; t += 1 / 90.f)
		{
			const float k = std::min(1.f, t / 1.2f);
			r.step(floor_sit + (low - floor_sit) * k, look(0, -20 * k, 0));
			if (t < 0.7)
				highest = std::max({highest, r[S::left_foot].position.y(), r[S::right_foot].position.y()});
		}
		CHECK(highest < 0.3, "al ponerse boca abajo un pie sube a %.2f m", highest);
		CHECK(r.max_speed < 6, "al ponerse boca abajo, salto de %.1f m/s en %d", r.max_speed, r.worst);
	}

	section = "acomodarse sentada";
	for (const vec3 & seat: {chair, floor_sit})
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 0.5);
		r.move(stand, look(0, 0, 0), seat, look(0, 0, 0), 1.2, 6);
		const vec3 moved = seat + vec3(0, seat == chair ? 0 : -0.02, -0.24);
		r.move(seat, look(0, 0, 0), moved, look(0, 0, 0), 1, 14);
		const float behind = r[S::hip].position.z() - (moved.z() + 0.08f);
		CHECK(behind < 0.15, "la cadera se queda %.2f m atrás", behind);
		CHECK(behind > -0.1, "la cadera se va %.2f m adelante", -behind);
	}

	section = "collar";
	const vec3 below{0, -0.103, 0.082};
	for (const auto & [name, way]: {std::pair{"adelante", vec3(0, 0, -1)}, {"atrás", vec3(0, 0, 1)}, {"derecha", vec3(1, 0, 0)}, {"izquierda", vec3(-1, 0, 0)}, {"en diagonal", vec3(0.7, 0, -0.7)}})
	{
		for (const auto & [length, duration]: {std::pair{0.35f, 0.7f}, {0.35f, 1.1f}, {2.f, 2.9f}})
		{
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 2);
			float behind = 0, lean = 0, first_step = -1, crossed = 1;
			int count = 0;
			std::array<bool, 2> up{};
			const float ankle = r[S::left_foot].position.y();
			for (float t = 0; t < duration + 1.5f; t += 1 / 90.f)
			{
				const float ramp = std::min(0.45f, duration / 2), x = std::min(t, duration), total = duration - ramp;
				const float s = x < ramp ? x * x / (2 * ramp) : x > duration - ramp ? total - (duration - x) * (duration - x) / (2 * ramp) : x - ramp / 2;
				const vec3 head = stand + way * (length * s / total), neck = head + below;
				r.step(head, look(0, 0, 0));
				const vec3 feet = (r[S::left_foot].position + r[S::right_foot].position) / 2;
				behind = std::max(behind, (neck - feet).dot(way));
				lean = std::max(lean, std::abs((neck - r[S::hip].position).dot(way)));
				crossed = std::min(crossed, r[S::right_foot].position.x() - r[S::left_foot].position.x());
				for (int side = 0; side < 2; ++side)
				{
					const bool now = r[S::joint(S::left_foot + side)].position.y() > ankle + 0.015f;
					if (now and not up[side])
					{
						++count;
						if (first_step < 0)
							first_step = (head - stand).dot(way);
					}
					up[side] = now;
				}
			}
			const vec3 neck = stand + way * length + below, feet = (r[S::left_foot].position + r[S::right_foot].position) / 2;
			if (argc > 1)
				printf("collar: %-12s %.2f m en %.1f s: pies %.2f m atrás, el primero sale a %.2f m, cadera a %.2f m del cuello, %d pasos, acaba a %.2f m\n", name, length, duration, behind, first_step, lean, count, horizontal_distance(neck, feet));
			CHECK(behind < 0.16, "%s %.2f m en %.1f s: los pies se quedan %.2f m atrás", name, length, duration, behind);
			CHECK(first_step > 0 and first_step < 0.11, "%s %.2f m en %.1f s: el pie espera a que la cabeza avance %.2f m", name, length, duration, first_step);
			CHECK(lean < 0.1, "%s %.2f m en %.1f s: la cadera se queda a %.2f m del cuello", name, length, duration, lean);
			CHECK(count <= (length > 1 ? 11 : 4), "%s %.2f m en %.1f s: %d pasos", name, length, duration, count);
			CHECK(crossed > 0.09, "%s %.2f m en %.1f s: los pies se acercan a %.2f m", name, length, duration, crossed);
			CHECK(horizontal_distance(neck, feet) < 0.11, "%s %.2f m en %.1f s: acaba con los pies a %.2f m", name, length, duration, horizontal_distance(neck, feet));
			CHECK(r.max_speed < 5.8, "%s: salto de %.1f m/s en %d", name, r.max_speed, r.worst);
		}
	}
	for (const auto & [name, size, rate]: {std::tuple{"baila de lado", vec3(0.06, 0, 0), 1.f}, {"baila adelante", vec3(0, 0, 0.05), 1.f}, {"se mece", vec3(0.04, 0, 0.02), 0.5f}, {"tiembla", vec3(0.004, 0.003, 0.004), 6.f}})
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 2);
		const std::array<vec3, 2> start{r[S::left_foot].position, r[S::right_foot].position};
		float moved = 0;
		for (float t = 0; t < 5; t += 1 / 90.f)
		{
			r.step(stand + size * std::sin(2 * std::numbers::pi_v<float> * rate * t), look(0, 0, 0));
			for (int side = 0; side < 2; ++side)
				moved = std::max(moved, (r[S::joint(S::left_foot + side)].position - start[side]).norm());
		}
		CHECK(moved < 0.02, "%s: los pies se mueven %.2f m", name, moved);
	}

	section = "salto";
	for (float height: {0.12f, 0.25f, 0.4f})
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 3);
		const float g = 9.8, speed = std::sqrt(2 * g * height), flight = 2 * speed / g, push = 0.22f * 2 / speed * 1.4f;
		const float ankle = r[S::left_foot].position.y();
		float highest = 0, before = 0, late = 0, tuck = 0, toes = 0, lowest = 1, wrong = 0, shaking = 0;
		vec3 last_hip = r[S::hip].position, last_velocity = vec3::Zero();
		for (float t = 0; t < 1.2f + push + flight + 1.5f; t += 1 / 90.f)
		{
			const float down = 0.6f, a = t - down, b = a - push, c = b - flight;
			auto ease = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); };
			float y;
			if (a < 0)
				y = -0.22f * ease(t / down);
			else if (b < 0)
				y = -0.22f + 0.22f * (a / push) * (a / push) * (1 + 0.f);
			else if (c < 0)
				y = speed * b - g / 2 * b * b;
			else
				y = -speed * c * std::exp(-c / 0.11f);
			const vec3 forward(0, 0, -0.35f * ease(b / flight));
			r.step(stand + forward + vec3(0, y, 0), look(0, 0, 0));
			const auto &left = r[S::left_foot], &right = r[S::right_foot];
			const float up = std::min(left.position.y(), right.position.y()) - ankle;
			if (b < 0)
				before = std::max(before, up);
			else if (c < 0)
			{
				highest = std::max(highest, up);
				wrong = std::max(wrong, y - up);
				tuck = std::max(tuck, std::max(left.position.y(), right.position.y()) - ankle - y);
				toes = std::max(toes, std::asin(std::clamp(-front(left.orientation).y(), -1.f, 1.f)) / deg);
			}
			else if (c > 0.12f)
				late = std::max(late, up);
			lowest = std::min({lowest, left.position.y(), right.position.y()});
			const vec3 v = (r[S::hip].position - last_hip) * 90;
			if (t > 0.05)
				shaking = std::max(shaking, (v - last_velocity).norm() * 90);
			last_velocity = v;
			last_hip = r[S::hip].position;
			CHECK(r.last.posture == posture::standing, "salto de %.2f m a los %.2f s: detecta %s", height, t, name(r.last.posture).c_str());
		}
		const float behind = (r[S::left_foot].position.z() + r[S::right_foot].position.z()) / 2 - (stand.z() - 0.35f);
		printf("salto de %.2f m: los pies suben %.2f m, se recogen %.2f m, puntas a %.0f grados, antes %.3f m, después %.3f m, tirón %.0f m/s²\n", height, highest, tuck, toes, before, late, shaking);
		CHECK(highest > 0.85f * height, "salto de %.2f m: los pies solo suben %.2f m", height, highest);
		CHECK(wrong < 0.06, "salto de %.2f m: los pies van %.2f m por debajo", height, wrong);
		CHECK(before < 0.02 and late < 0.03, "salto de %.2f m: pies a %.2f m antes y %.2f m después", height, before, late);
		CHECK(toes > 20, "salto de %.2f m: las puntas solo bajan %.0f grados", height, toes);
		CHECK(lowest > ankle - 0.02, "salto de %.2f m: un pie baja a %.2f m", height, lowest);
		CHECK(std::abs(behind) < 0.2, "salto de %.2f m: los pies caen a %.2f m del cuerpo", height, behind);
	}

	section = "retraso del twerk";
	for (float frequency: {1.4f, 2.f, 2.8f})
	{
		runner r(poses);
		r.in.dance = true;
		auto neck_at = [&](float t) { return vec3(vec3(0, 1.17, -0.25) + (t > 0 ? 0.015f * std::sin(2 * std::numbers::pi_v<float> * frequency * t) : 0.f) * vec3(0, 1, 0.4)); };
		const vec3 up{0, 1.55, 0};
		float started = -1, sine = 0, cosine = 0;
		for (float t = -5; t < 6; t += 1 / 90.f)
		{
			const float k = std::clamp((t + 4) / 1.2f, 0.f, 1.f);
			const vec3 neck = up + (neck_at(t) - up) * (k * k * (3 - 2 * k));
			r.in.hands = {S::pose{neck + vec3(-0.2, -0.58, -0.02)}, S::pose{neck + vec3(0.2, -0.58, -0.02)}};
			const float before = std::asin(std::clamp(front(r[S::hip].orientation).y(), -1.f, 1.f)) / deg;
			r.step(neck + vec3(0, 0.103, -0.082), look(0, 0, 0));
			const float pitch = std::asin(std::clamp(front(r[S::hip].orientation).y(), -1.f, 1.f)) / deg;
			if (t < 0)
				CHECK(not r.last.dancing, "a %.1f Hz empieza antes de moverse", frequency);
			else if (started < 0 and r.last.dancing and std::abs(pitch - before) > 0.5)
				started = t;
			if (t > 3)
			{
				sine += pitch * std::sin(2 * std::numbers::pi_v<float> * frequency * t);
				cosine += pitch * std::cos(2 * std::numbers::pi_v<float> * frequency * t);
			}
		}
		float late = -std::atan2(cosine, sine) / (2 * std::numbers::pi_v<float> * frequency) * 1000;
		const float half = 500 / frequency;
		late = std::remainder(late, half);
		printf("twerk a %.1f Hz: empieza a los %.2f s y va %.0f ms por detrás de la cabeza\n", frequency, started, late);
		CHECK(started > 0 and started < 0.45f + 0.7f / frequency, "a %.1f Hz empieza a los %.2f s", frequency, started);
		CHECK(late < 5 and late > -75, "a %.1f Hz va %.0f ms por detrás", frequency, late);
	}

	section = "mover el espacio";
	{
		runner r(poses);
		r.stay(stand, look(0, 0, 0), 1);
		r.has_last = false;
		r.stay(stand + vec3(5, 0, 2), look(0, 0, 0), 0.1);
		CHECK(std::abs(r[S::left_foot].position.x() - 5) < 0.3, "los pies se quedan a %.2f m", r[S::left_foot].position.x() - 5);
	}

	if (argc > 1)
	{
		std::ofstream out(std::string(argv[1]) + "/poses.csv");
		struct view
		{
			posture p;
			vec3 head;
			quat q;
		};
		for (const auto & v: {view{posture::standing, stand, look(0, 0, 0)}, view{posture::chair, chair, look(0, 0, 0)}, view{posture::floor, floor_sit, look(0, 0, 0)}, view{posture::lying_back, {0, 0.2, 0.8}, look(0, 85, 0)}, view{posture::lying_front, {0, 0.2, -0.8}, look(0, -75, 0)}, view{posture::lying_front, {0, 0.4, -0.6}, look(0, 0, 0)}, view{posture::lying_side, {0.7, 0.25, 0.1}, look(0, 0, 88)}})
		{
			const size_t count = std::max<size_t>(1, poses.count(v.p));
			for (size_t i = 0; i < count; ++i)
			{
				if (poses.count(v.p))
					poses.select(v.p, i);
				runner r(poses);
				r.stay(stand, look(0, 0, 0), 1);
				const bool elbows = v.head.z() < -0.5;
				if (elbows)
					r.in.hands = {S::pose{v.head + vec3(-0.2, -0.3, -0.1)}, S::pose{v.head + vec3(0.2, -0.3, -0.1)}};
				r.move(stand, look(0, 0, 0), v.head, v.q, 1.5, 3);
				const std::string title = poses.count(v.p) ? poses.get(v.p).title : "";
				CHECK(r.last.posture == v.p, "%s %s", name(v.p).c_str(), title.c_str());
				check_body(r, 0.02, title.c_str());
				out << magic_enum::enum_name(v.p) << ";" << title << ";" << v.head.transpose();
				for (const auto & j: r.last.joints)
				{
					const vec3 f = front(j.orientation), u = j.orientation * vec3(0, 1, 0);
					out << ";" << j.position.transpose() << " " << f.transpose() << " " << u.transpose();
				}
				out << "\n";
			}
		}
	}

	section = "caer de lado";
	for (const float g: {1.f, -1.f})
	{
		runner r(poses);
		std::set<posture> seen;
		const auto go = [&](vec3 from, quat q, vec3 to, quat q2, float duration, float hold) {
			for (float t = 0; t < duration + hold; t += 1 / 90.f)
			{
				const float x = std::min(1.f, t / duration), k = x * x * (3 - 2 * x);
				r.step(from + (to - from) * k, q.slerp(k, q2));
				seen.insert(r.last.posture);
			}
		};
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), floor_sit, look(0, 0, 0), 1.4, 2);
		const vec3 leaning = floor_sit + vec3(g * 0.18, -0.03, 0);
		go(floor_sit, look(0, 0, 0), leaning, look(0, 0, g * 12), 0.8, 2);
		CHECK(seen == std::set{posture::floor}, "inclinarse un poco a un lado cambia a %s", name(r.last.posture).c_str());
		go(leaning, look(0, 0, g * 12), floor_sit, look(0, 0, 0), 0.8, 1);
		seen.clear();
		r.max_speed = 0;
		const vec3 elbow = floor_sit + vec3(g * 0.48, -0.3, 0), pillow = floor_sit + vec3(g * 0.66, -0.55, 0);
		go(floor_sit, look(0, 0, 0), elbow, look(0, 0, g * 20), 1.2, 3);
		CHECK((seen == std::set{posture::floor, posture::lying_side}), "en el codo pasa por %zu posturas y acaba en %s", seen.size(), name(r.last.posture).c_str());
		go(elbow, look(0, 0, g * 20), pillow, look(0, 0, g * 75), 1, 3);
		CHECK(r.last.posture == posture::lying_side and seen.size() == 2, "en la almohada: %s", name(r.last.posture).c_str());
		const float right = (r[S::hip].orientation * vec3::UnitX()).y() * g;
		CHECK(right < -0.8, "se tumba sobre el otro lado: %.2f", right);
		CHECK(r.max_speed < 5, "salto de %.1f m/s en %d a los %.2f s", r.max_speed, r.worst, r.worst_at);
		check_body(r, 0, "caer de lado");
	}

	section = "empujar la cintura acostada";
	for (const auto & [head, q]: {std::pair{vec3(0, 0.2, 0.8), look(0, 85, 0)}, std::pair{vec3(0.7, 0.25, 0.1), look(0, 0, 88)}})
	{
		runner r(poses);
		r.in.push = true;
		r.stay(stand, look(0, 0, 0), 1);
		r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
		const auto rest = r.last.joints;
		const vec3 along = (rest[S::hip].orientation * vec3::UnitY()).cross(vec3::UnitY()).normalized();
		for (int i = 0; i < 90; ++i)
		{
			r.in.hands[1] = S::pose{rest[S::hip].position + along * (0.3f - 0.25f * i / 89)};
			r.step(head, q);
		}
		const auto moved = [&](S::joint j) { return (r[j].position - rest[j].position).norm(); };
		CHECK(moved(S::hip) > 0.03 and moved(S::hip) < 0.09, "la cadera se mueve %.3f m", moved(S::hip));
		CHECK(std::max(moved(S::left_foot), moved(S::right_foot)) < 0.11, "los pies se van %.3f y %.3f m", moved(S::left_foot), moved(S::right_foot));
	}

	section = "mano en la cabeza";
	for (const auto & [title, at, forearm]: {
	             std::tuple{"coronilla", vec3(0.05, 0.17, 0.08), vec3(0.8, -0.35, -0.1)},
	             std::tuple{"detrás de la cabeza", vec3(0.08, 0.10, 0.22), vec3(0.8, -0.2, -0.3)},
	             std::tuple{"nuca", vec3(0.06, -0.08, 0.24), vec3(0.8, 0.3, -0.4)},
	             std::tuple{"sien", vec3(0.13, 0.06, 0.05), vec3(0.3, -1, -0.1)},
	             std::tuple{"oreja", vec3(0.14, -0.03, 0.10), vec3(0.2, -1, -0.2)},
	     })
	{
		for (const bool skeleton: {false, true})
		{
			runner r(poses);
			const vec3 low{0.25, -0.7, -0.1};
			const quat turned = quat::FromTwoVectors(vec3(0, 0.87, 0.5), forearm.normalized());
			float fastest = 0;
			vec3 previous = vec3::Zero();
			for (float t = 0; t < 4; t += 1 / 90.f)
			{
				const float x = std::clamp((t - 1) / 0.7f, 0.f, 1.f), k = x * x * (3 - 2 * x);
				const vec3 scratch = t > 2 ? vec3(0.012 * std::sin(25 * t), 0.012 * std::cos(25 * t), 0) : vec3(0, 0, 0);
				r.in.hands = {S::pose{stand + vec3(-0.25, -0.7, -0.1), quat::Identity()}, S::pose{stand + low + (at - low) * k + scratch, quat::Identity().slerp(k, turned)}};
				if (skeleton)
				{
					S::skeleton joints{.hips = stand - vec3(0, 0.72, -0.05), .neck = stand - vec3(0, 0.1, -0.08), .reliable = false};
					joints.shoulder = {stand + vec3(-0.18, -0.2, 0.08), stand + vec3(0.18, -0.2, 0.08)};
					joints.elbow = {stand + vec3(-0.25, -0.48, 0.08), stand + vec3(0.2, -0.25, 0.36)};
					r.in.joints = joints;
				}
				r.step(stand, look(0, 0, 0));
				const vec3 elbow = r[S::right_elbow].position;
				if (t > 2.3)
					fastest = std::max(fastest, (elbow - previous).norm() * 90);
				previous = elbow;
			}
			const quat chest = r[S::chest].orientation;
			const vec3 elbow = chest.conjugate() * (r[S::right_elbow].position - (stand + vec3(0, -0.12, 0.08) + chest * vec3(0.19, 0, 0)));
			CHECK(elbow.z() < 0.1 and elbow.x() > 0.03, "%s, esqueleto %d: el codo queda a %.2f %.2f %.2f del hombro", title, skeleton, elbow.x(), elbow.y(), elbow.z());
			CHECK(fastest < 1.2, "%s, esqueleto %d: el codo tiembla a %.1f m/s", title, skeleton, fastest);
		}
	}

	section = "piernas estiradas";
	for (auto p: {posture::chair, posture::floor})
	{
		for (size_t i = 0; i < std::max<size_t>(1, poses.count(p)); ++i)
		{
			if (poses.count(p))
				poses.select(p, i);
			const std::string title = poses.count(p) ? poses.get(p).title : "";
			runner r(poses);
			r.stay(stand, look(0, 0, 0), 1);
			const vec3 head = p == posture::chair ? chair : floor_sit;
			r.move(stand, look(0, 0, 0), head, look(0, 0, 0), 1.4, 4);
			const auto before = r.last.joints;
			r.max_speed = 0;
			for (float stretch: {0.5f, 1.f})
			{
				r.in.leg_stretch = stretch;
				r.stay(head, look(0, 0, 0), 2);
				check_body(r, 0, title.c_str());
				const bool low = p == posture::floor;
				for (int side = 0; side < 2; ++side)
				{
					const vec3 hip = r[S::hip].position, knee = r[S::joint(S::left_knee + side)].position, foot = r[S::joint(S::left_foot + side)].position;
					const vec3 old_knee = before[S::left_knee + side].position, old_foot = before[S::left_foot + side].position;
					CHECK(knee.y() < old_knee.y() + 0.06, "%s a %.1f: la rodilla sube de %.2f a %.2f", title.c_str(), stretch, old_knee.y(), knee.y());
					CHECK((foot - hip).norm() > (old_foot - hip).norm() - 0.06, "%s a %.1f: la pierna se encoge de %.2f a %.2f", title.c_str(), stretch, (old_foot - hip).norm(), (foot - hip).norm());
					if (low and old_knee.y() < before[S::hip].position.y() + 0.04)
						CHECK((foot - old_foot).norm() < 0.03, "%s a %.1f: una pierna doblada debajo se mueve %.2f m", title.c_str(), stretch, (foot - old_foot).norm());
				}
			}
			CHECK(r.max_speed < 4, "%s: salto de %.1f m/s en %d", title.c_str(), r.max_speed, r.worst);
		}
	}

	section = "suelo sin panza";
	{
		body_poses own;
		own.load({}, {});
		own.user_height = H;
		auto between = [](const vec3 & a, const vec3 & b, const vec3 & c, const vec3 & d) {
			float nearest = 10;
			for (int i = 0; i <= 16; ++i)
				for (int j = 0; j <= 16; ++j)
					nearest = std::min(nearest, (a + (b - a) * (i / 16.f) - c - (d - c) * (j / 16.f)).norm());
			return nearest;
		};
		for (size_t i = 0; i < own.count(posture::floor); ++i)
		{
			own.select(posture::floor, i);
			const std::string title = own.get(posture::floor).title;
			for (float eyes: {0.62f, 0.67f, 0.74f, 0.8f})
			{
				const vec3 head(0, eyes, 0.15);
				runner r(own);
				r.stay(stand, look(0, 0, 0), 0.5);
				r.move(stand, look(0, 0, 0), head, look(0, 0, 0), 1.4, 5);
				const vec3 hip = r[S::hip].position;
				auto leans = [&](S::joint j) { const vec3 v = r[j].orientation * vec3(0, 1, 0); return std::atan2(v.z(), v.y()) / deg; };
				const float pelvis = leans(S::hip), chest = leans(S::chest);
				CHECK(pelvis > (eyes < 0.75 ? 12 : -2) and pelvis < 60, "%s con los ojos a %.2f m: la pelvis se inclina %.0f grados", title.c_str(), eyes, pelvis);
				CHECK(chest < pelvis + 3, "%s con los ojos a %.2f m: saca la panza, pelvis %.0f y pecho %.0f grados", title.c_str(), eyes, pelvis, chest);
				CHECK(hip.y() > 0.14 and hip.y() < 0.26, "%s con los ojos a %.2f m: la cadera queda a %.2f m", title.c_str(), eyes, hip.y());
				std::array<vec3, 2> knee, foot, root;
				for (int side = 0; side < 2; ++side)
				{
					knee[side] = r[S::joint(S::left_knee + side)].position;
					foot[side] = r[S::joint(S::left_foot + side)].position;
					root[side] = hip + r[S::hip].orientation * vec3(side ? 0.089 : -0.089, 0, 0);
					CHECK(foot[side].y() < 0.18 and foot[side].y() > 0.02, "%s con los ojos a %.2f m: un pie queda a %.2f m", title.c_str(), eyes, foot[side].y());
					if (title == "SP - Lotus" or title == "SP - Cute" or title == "SP - Kneel" or title == "SP - Mermaid" or title == "SP - Butterfly")
						CHECK(knee[side].y() < 0.11 and knee[side].y() < hip.y() - 0.04, "%s con los ojos a %.2f m: una rodilla queda a %.2f m", title.c_str(), eyes, knee[side].y());
				}
				CHECK(between(knee[0], foot[0], knee[1], foot[1]) > 0.075, "%s con los ojos a %.2f m: las piernas se atraviesan, %.3f m", title.c_str(), eyes, between(knee[0], foot[0], knee[1], foot[1]));
				for (int side = 0; side < 2; ++side)
					CHECK(between(root[side], hip, knee[1 - side], foot[1 - side]) > 0.12, "%s con los ojos a %.2f m: una pierna atraviesa la pelvis, %.3f m", title.c_str(), eyes, between(root[side], hip, knee[1 - side], foot[1 - side]));
			}
		}
	}

	section = "piernas suaves boca arriba";
	for (const auto mode: {leg_control::knee, leg_control::foot, leg_control::mixed})
	{
		const std::string how(magic_enum::enum_name(mode));
		const vec3 head(0, 0.2, 0.8);
		const quat q = look(0, 85, 0);
		for (int variant = 0; variant < 6; ++variant)
		{
			runner r(poses);
			r.in.legs = mode;
			r.in.feet_reach = 3;
			r.stay(stand, look(0, 0, 0), 1);
			r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
			float fastest = 0, turning = 0, shaking = 0;
			std::array<vec3, 4> before, speed;
			std::array<quat, 4> turned;
			bool first = true;
			auto follow = [&](float seconds, auto && place) {
				for (float t = 0; t < seconds; t += 1 / 90.f)
				{
					for (int side = 0; side < 2; ++side)
						r.in.feet[side] = place(t, side);
					r.step(head, q);
					for (int k = 0; k < 4; ++k)
					{
						const auto & joint = r[S::joint(S::left_knee + k)];
						const vec3 at = joint.position - r[S::hip].position;
						if (not first)
						{
							const vec3 now = (at - before[k]) * 90;
							fastest = std::max(fastest, now.norm());
							turning = std::max(turning, joint.orientation.angularDistance(turned[k]) * 90);
							shaking = std::max(shaking, (now - speed[k]).norm() * 90);
							speed[k] = now;
						}
						else
							speed[k] = vec3::Zero();
						before[k] = at;
						turned[k] = joint.orientation;
					}
					first = false;
				}
			};
			const float a = 0.6f + 0.25f * variant, phase = 1.1f * variant;
			follow(8, [&](float t, int side) {
				const float start = std::min(1.f, t);
				const vec3 to = start * vec3(0.22f * std::sin(a * 2 * t + phase + 2 * side), 0.16f + 0.16f * std::sin(a * 1.7f * t + side), 0.2f * std::sin(a * 2.3f * t + phase));
				return moved_hand(to, look(50 * start * std::sin(a * 1.9f * t), 40 * start * std::sin(a * 2.1f * t + side), 60 * start * std::sin(a * 1.3f * t)));
			});
			CHECK(fastest < 4.5, "%s, %d: las piernas van a %.1f m/s", how.c_str(), variant, fastest);
			CHECK(turning < 16.5, "%s, %d: las piernas giran a %.0f grados por segundo", how.c_str(), variant, turning / deg);
			CHECK(shaking < 185, "%s, %d: las piernas dan tirones de %.0f m/s²", how.c_str(), variant, shaking);
			const vec3 last(0.1f - 0.04f * variant, 0.2, 0.05f * variant - 0.1f);
			follow(3, [&](float, int) { return moved_hand(last, quat::Identity()); });
			fastest = 0;
			follow(1, [&](float, int) { return moved_hand(last, quat::Identity()); });
			CHECK(fastest < 0.05, "%s, %d: con la mano quieta, las piernas van a %.2f m/s", how.c_str(), variant, fastest);
			fastest = turning = 0;
			for (float t = 0; t < 4; t += 1 / 90.f)
			{
				r.in.feet = {};
				const auto old = r.last.joints;
				r.step(head, q);
				for (int k = S::left_knee; k <= S::right_foot; ++k)
				{
					fastest = std::max(fastest, (r.last.joints[k].position - old[k].position).norm() * 90);
					turning = std::max(turning, r.last.joints[k].orientation.angularDistance(old[k].orientation) * 90);
				}
			}
			CHECK(fastest < 4.5 and turning < 12, "%s, %d: al soltar, las piernas van a %.1f m/s y giran a %.0f grados por segundo", how.c_str(), variant, fastest, turning / deg);
		}
	}

	section = "barras de suavizado";
	{
		for (const bool lying: {true, false})
		{
			std::array<float, 3> jerk{}, late{};
			std::array<vec3, 3> end;
			for (int level = 0; level < 3; ++level)
			{
				const vec3 head = lying ? vec3(0, 0.2, 0.8) : stand;
				const quat q = lying ? look(0, 85, 0) : look(0, 0, 0);
				runner r(poses);
				r.in.legs = leg_control::foot;
				r.in.feet_reach = 1.5;
				r.in.leg_smoothing = level / 2.f;
				r.stay(stand, look(0, 0, 0), 1);
				if (lying)
					r.move(stand, look(0, 0, 0), head, q, 1.2, 3);
				r.in.feet[1] = moved_hand(vec3::Zero(), quat::Identity());
				r.stay(head, q, 1);
				const vec3 from = r[S::right_foot].position - r[S::hip].position;
				vec3 before = from, speed = vec3::Zero();
				std::vector<vec3> path;
				for (int i = 0; i < 360; ++i)
				{
					const float k = std::min(1.f, i / 27.f);
					r.in.feet[1] = moved_hand(vec3(0, 0.2, lying ? 0.05 : -0.15) * k * k * (3 - 2 * k), quat::Identity());
					r.step(head, q);
					const vec3 at = r[S::right_foot].position - r[S::hip].position, now = (at - before) * 90;
					jerk[level] = std::max(jerk[level], (now - speed).norm() * 90);
					before = at;
					speed = now;
					path.push_back(at);
				}
				end[level] = path.back();
				late[level] = std::ranges::find_if(path, [&](const vec3 & p) { return (p - path.back()).norm() < 0.2f * (from - path.back()).norm(); }) - path.begin();
			}
			const char * where = lying ? "boca arriba" : "de pie";
			CHECK(1.2f * jerk[0] > jerk[1] and jerk[0] > 1.5f * jerk[2], "%s: tirón %.0f, %.0f y %.0f m/s² al 0, 50 y 100 %%", where, jerk[0], jerk[1], jerk[2]);
			CHECK(late[0] <= late[1] and late[1] < late[2] and late[2] < 135, "%s: llega a los %.0f, %.0f y %.0f ms", where, late[0] / 0.09, late[1] / 0.09, late[2] / 0.09);
			CHECK((end[0] - end[1]).norm() < 0.03 and (end[2] - end[1]).norm() < 0.03, "%s: el pie termina a %.3f y %.3f m", where, (end[0] - end[1]).norm(), (end[2] - end[1]).norm());
			printf("suavizado %s: tirón %.0f, %.0f y %.0f m/s²; llega a los %.0f, %.0f y %.0f ms\n", where, jerk[0], jerk[1], jerk[2], late[0] / 0.09, late[1] / 0.09, late[2] / 0.09);
		}
		struct movement
		{
			const char * name;
			vec3 from, to;
			quat qf, qt;
		};
		for (const auto & m: {movement{"sentarse en la silla", stand, chair, look(0, 0, 0), look(0, 0, 0)}, movement{"sentarse en el suelo", stand, floor_sit, look(0, 0, 0), look(0, 0, 0)}, movement{"acostarse", floor_sit, vec3(0, 0.2, 0.9), look(0, 0, 0), look(0, 80, 0)}, movement{"girar de pie", stand, stand, look(0, 0, 0), look(120, 0, 0)}, movement{"caminar", stand, stand + vec3(0, 0, -1.5), look(0, 0, 0), look(0, 0, 0)}})
		{
			std::array<float, 3> turning{}, fastest{};
			std::array<vec3, 3> end;
			for (int level = 0; level < 3; ++level)
			{
				runner r(poses);
				r.in.body_smoothing = level / 2.f;
				r.stay(stand, look(0, 0, 0), 1);
				if (m.from != stand)
					r.move(stand, look(0, 0, 0), m.from, m.qf, 1.4, 3);
				r.max_speed = 0;
				float farthest = 0, lowest = 1, longest = 0;
				auto follow = [&](vec3 h, quat q) {
					const auto old = r.last.joints;
					r.step(h, q);
					turning[level] = std::max(turning[level], r[S::hip].orientation.angularDistance(old[S::hip].orientation) * 90);
					fastest[level] = std::max(fastest[level], (r[S::hip].position - old[S::hip].position).norm() * 90);
					lowest = std::min({lowest, r[S::hip].position.y(), r[S::left_knee].position.y(), r[S::right_knee].position.y()});
					longest = std::max(longest, (r[S::chest].position - r[S::hip].position).norm());
					farthest = std::max(farthest, std::hypot(r[S::hip].position.x() - h.x(), r[S::hip].position.z() - h.z()));
				};
				for (float t = 0; t < 1.3; t += 1 / 90.f)
				{
					const float k = t / 1.3f, s = k * k * (3 - 2 * k);
					follow(m.from + (m.to - m.from) * s, m.qf.slerp(s, m.qt));
				}
				for (float t = 0; t < 5; t += 1 / 90.f)
					follow(m.to, m.qt);
				end[level] = r[S::hip].position;
				CHECK(r.max_speed < 6, "%s al %d %%: salto de %.1f m/s en %d", m.name, level * 50, r.max_speed, r.worst);
				CHECK(lowest > 0.03, "%s al %d %%: algo baja a %.2f m", m.name, level * 50, lowest);
				CHECK(longest < 0.42, "%s al %d %%: la espalda se estira a %.2f m", m.name, level * 50, longest);
				if (m.from == stand and m.to.y() == stand.y())
					CHECK(farthest < 0.25, "%s al %d %%: la cadera se queda a %.2f m", m.name, level * 50, farthest);
			}
			CHECK((end[0] - end[2]).norm() < 0.06, "%s: con suavizado termina a %.2f m", m.name, (end[0] - end[2]).norm());
			CHECK(turning[2] < std::max(turning[0] + 0.05f, 1.6f) and fastest[2] < fastest[0] + 0.05, "%s: con suavizado va más rápido, gira %.1f y %.1f, va a %.1f y %.1f", m.name, turning[0], turning[2], fastest[0], fastest[2]);
			printf("suavizado del cuerpo, %s: la cadera va a %.1f, %.1f y %.1f m/s y gira a %.0f, %.0f y %.0f grados/s\n", m.name, fastest[0], fastest[1], fastest[2], turning[0] / deg, turning[1] / deg, turning[2] / deg);
		}
	}

	printf(failures ? "%d fallos\n" : "todo correcto\n", failures);
	return failures != 0;
}
