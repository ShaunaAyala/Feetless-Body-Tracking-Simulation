#include "body_scenes.h"
#include "check.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/body_simulation.h"
#include "shauna/fbt/simulation/core/text.h"

#include <random>

using namespace shauna::fbt::simulation;
namespace fs = std::filesystem;

namespace
{
constexpr int64_t step = 11'111'111;
constexpr int64_t start = 1'000'000'000;
constexpr float height = scenes::height;

std::string messages;

bool same(const body_solver::pose & a, const body_solver::pose & b, float up = 0, float tolerance = 0)
{
	const Eigen::Vector3f moved = b.position + Eigen::Vector3f(0, up, 0);
	if (tolerance == 0)
		return a.position == moved and a.orientation.coeffs() == b.orientation.coeffs();
	return (a.position - moved).norm() <= tolerance and a.orientation.angularDistance(b.orientation) <= tolerance;
}

settings with_height()
{
	settings s;
	s.language = "es";
	s.user_height = height;
	return s;
}

body_simulation::input someone(int64_t time, float up = 0)
{
	const Eigen::Vector3f head(0, 0.936f * height + up, 0);
	return {.time = time, .head = body_solver::pose{head, Eigen::Quaternionf::Identity()}, .hands = {body_solver::pose{head + Eigen::Vector3f(-0.22, -0.7, -0.1), Eigen::Quaternionf::Identity()}, body_solver::pose{head + Eigen::Vector3f(0.22, -0.7, -0.1), Eigen::Quaternionf::Identity()}}};
}

void test_scenes(const fs::path & directory)
{
	int frames = 0;
	int different = 0;
	int count = 0;
	for (const auto & scene: scenes::all())
	{
		body_simulation body(directory, {});
		auto s = with_height();
		s.twerk = scene.dance;
		s.body_smoothing = std::array{0.f, 0.4f, 1.f}[++count % 3];
		s.leg_smoothing = std::array{0.5f, 0.f, 1.f, 0.8f}[count % 4];
		s.tpose_calibration = false;
		body.apply(s);

		body_poses poses;
		poses.load({}, {});
		body_solver solver(poses);
		solver.set_height(height);

		int64_t time = start;
		for (float t = 0; t < scene.duration(); t += step * 1e-9f, time += step)
		{
			body_solver::input in{};
			scene.apply(t, in);
			in.time = time;
			in.push = s.push_body;
			in.hip_motion = s.hip_motion;
			in.dance = s.twerk;
			in.detect_all_fours = s.detect_all_fours;
			in.detect_lying_front = s.detect_lying_front;
			in.leg_stretch = s.leg_stretch;
			in.body_smoothing = s.body_smoothing;
			in.leg_smoothing = s.leg_smoothing;
			const auto out = body.update({.time = time, .head = in.head, .hands = in.hands});
			in.head.orientation.normalize();
			for (auto & hand: in.hands)
				hand->orientation.normalize();
			const auto expected = solver.update(in);
			CHECK(out.has_value());
			++frames;
			if (body.floor() != 0)
				break;
			for (int i = 0; i < body_solver::joint_count; ++i)
different += not same(out->joints[i], expected.joints[i]);
			CHECK(out->posture == expected.posture);
		}
	}
	std::printf("%d fotogramas de las escenas, %d articulaciones distintas\n", frames, different);
	CHECK(frames > 1000);
	CHECK(different == 0);
}

void test_floor(const fs::path & directory)
{
	body_simulation a(directory, {}), b(directory, {});
	auto s = with_height();
	a.apply(s);
	s.floor = -1.5;
	b.apply(s);
	std::optional<body_simulation::output> on_floor, below;
	for (int i = 0; i < 300; ++i)
	{
		on_floor = a.update(someone(start + i * step));
		below = b.update(someone(start + i * step, -1.5));
	}
	CHECK(b.floor() == -1.5f);
	for (int i = 0; i < body_solver::joint_count; ++i)
		CHECK(same(below->joints[i], on_floor->joints[i], -1.5, 2e-3f));
	CHECK(on_floor->joints[body_solver::left_foot].position.y() < 0.2);
	CHECK(on_floor->joints[body_solver::hip].position.y() > 0.7);

	s.bed = {.enabled = true, .height = 0.5};
	b.apply(s);
	CHECK(std::abs(b.floor() + 1) < 1e-5 and b.real_floor() == -1.5f);
	for (int i = 300; i < 600; ++i)
		below = b.update(someone(start + i * step, -1));
	for (int i = 0; i < body_solver::joint_count; ++i)
		CHECK(same(below->joints[i], on_floor->joints[i], -1, 0.02f));
	s.bed.enabled = false;
	b.apply(s);
	CHECK(b.floor() == -1.5f and b.real_floor() == -1.5f);

	body_simulation c(directory, {});
	c.apply(with_height());
	int64_t time = start;
	auto in = someone(0, 0.2);
	for (int i = 0; i < 100; ++i, time += step)
	{
		in.time = time;
		c.update(in);
	}
	const Eigen::Vector3f head = in.head->position;
	in.hands[0]->position = head + Eigen::Vector3f(-0.72, -0.25, 0);
	in.hands[1]->position = head + Eigen::Vector3f(0.72, -0.25, 0);
	messages.clear();
	for (int i = 0; i < 400; ++i, time += step)
	{
		in.time = time;
		c.update(in);
	}
	CHECK(std::abs(c.floor() - 0.2f) < 0.03f);
	CHECK(messages.find("Pose en T") != std::string::npos);

	body_simulation d(directory, {});
	d.apply(with_height());
	for (int i = 0; i < 400; ++i)
		d.update(someone(start + i * step, -2));
	CHECK(std::abs(d.floor() + 2) < 0.05f);
}

void test_missing(const fs::path & directory)
{
	body_simulation body(directory, {});
	auto s = with_height();
	body.apply(s);
	CHECK(not body.update({.time = start, .head = {}, .hands = {}}));

	auto in = someone(start);
	std::optional<body_simulation::output> out;
	for (int i = 1; i < 200; ++i)
	{
		in.time = start + i * step;
		out = body.update(in);
	}
	in.hands = {};
	for (int i = 200; i < 400; ++i)
	{
		in.time = start + i * step;
		out = body.update(in);
	}
	CHECK(out and out->joints[body_solver::hip].position.allFinite());
	in.head->position.x() = NAN;
	in.time += step;
	out = body.update(in);
	CHECK(out.has_value());
	for (const auto & joint: out->joints)
		CHECK(joint.position.allFinite() and joint.orientation.coeffs().allFinite());

	s.enabled = false;
	body.apply(s);
	in.time += step;
	CHECK(not body.update(in));

	messages.clear();
	s.enabled = true;
	s.poses[body_posture::chair] = "no existe";
	body.apply(s);
	CHECK(messages.find("no existe") != std::string::npos);
}

void test_recording(const fs::path & directory)
{
	body_simulation body(directory / "grabaciones", {});
	auto s = with_height();
	s.record = true;
	body.apply(s);
	for (int i = 0; i < 200; ++i)
		body.update(someone(start + i * step));
	s.record = false;
	body.apply(s);
	int files = 0;
	for (const auto & entry: fs::directory_iterator(directory / "grabaciones"))
	{
		++files;
		CHECK(entry.file_size() > 1000);
	}
	CHECK(files == 1);
}
}

int main()
{
	set_language("es");
	set_log([](log_level, std::string_view text) { messages += std::string(text) + "\n"; });
	const auto directory = fs::temp_directory_path() / ("fbt-simulacion-" + std::to_string(std::random_device{}()));
	test_scenes(directory);
	test_floor(directory);
	test_missing(directory);
	test_recording(directory);
	fs::remove_all(directory);
	set_log({});
	return finish();
}
