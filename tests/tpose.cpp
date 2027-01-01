#include "shauna/fbt/simulation/core/tpose.h"
#include <cstdio>

using namespace shauna::fbt::simulation;

static int failures = 0;
#define CHECK(x) \
	do { if (not(x)) { ++failures; std::printf("FALLO línea %d: %s\n", __LINE__, #x); } } while (0)

using phase = tpose_detector::phase;
static constexpr int64_t ms = 1'000'000;

static tpose_detector::input arms(float yaw = 0, float pitch = 0, glm::vec3 base = {0, 1.65, 0}, float reach = 0.72, float drop = 0.25)
{
	const glm::quat q = glm::angleAxis(yaw, glm::vec3{0, 1, 0});
	return {
	        .head = tpose_detector::pose{base, q * glm::angleAxis(pitch, glm::vec3{1, 0, 0})},
	        .left = base + q * glm::vec3{-reach, -drop, 0},
	        .right = base + q * glm::vec3{reach, -drop, 0},
	};
}

struct result
{
	int64_t started = -1, held = -1, ended = -1;
	int changes = 0;
};

template <typename F>
static result run(F && at, int64_t duration)
{
	tpose_detector d;
	result r;
	for (int64_t t = 0; t < duration; t += 14 * ms)
	{
		if (auto p = d.update(at(t), t + 1000 * ms))
		{
			++r.changes;
			(*p == phase::started ? r.started : *p == phase::held ? r.held : r.ended) = t;
		}
	}
	return r;
}

int main()
{
	for (float yaw: {0.f, 0.8f, 1.57f, 3.1f, -2.f})
	{
		auto r = run([&](int64_t) { return arms(yaw); }, 10'000 * ms);
		CHECK(r.started >= 250 * ms and r.started < 300 * ms);
		CHECK(r.held >= 2500 * ms and r.held < 2550 * ms);
		CHECK(r.changes == 2 and r.ended == -1);
	}
	{
		auto r = run([&](int64_t t) { return arms(0, 0, {0, 1.65, 0}, t < 2300 * ms ? 0.72 : 0.2, t < 2300 * ms ? 0.25 : 0.8); }, 8000 * ms);
		CHECK(r.held == -1 and r.ended > 2300 * ms);
	}
	{
		auto r = run([&](int64_t t) { bool open = t < 6000 * ms or t > 8000 * ms; return arms(0, 0, {0, 1.65, 0}, open ? 0.72 : 0.2, open ? 0.25 : 0.8); }, 12'000 * ms);
		CHECK(r.ended >= 6000 * ms and r.ended < 6500 * ms);
		CHECK(r.held >= 10'500 * ms and r.held < 10'700 * ms);
		CHECK(r.changes == 5);
	}
	{
		auto lost = [&](int64_t length) {
			return run([=](int64_t t) { auto in = arms(); if (t > 1000 * ms and t < 1000 * ms + length) in.left.reset(); return in; }, 3000 * ms);
		};
		CHECK(lost(150 * ms).held > 0);
		CHECK(lost(1000 * ms).held == -1);
	}
	{
		auto r = run([&](int64_t t) { return arms(0.03 * std::sin(t * 1e-8), 0, {0.02 * std::sin(t * 5e-9), 1.65, 0}); }, 3500 * ms);
		CHECK(r.held > 0);
		r = run([&](int64_t t) { return arms(0, 0, {t * 0.3e-9, 1.65, 0}); }, 8000 * ms);
		CHECK(r.held == -1);
		r = run([&](int64_t t) { return arms(0, 0, {0, 1.65, 0}, 0.72, 0.18 + 0.22 * std::sin(t * 4e-9)); }, 8000 * ms);
		CHECK(r.held == -1);
	}
	CHECK(tpose_detector::is_tpose(arms()));
	CHECK(tpose_detector::is_tpose(arms(0, -0.2)));
	CHECK(not tpose_detector::is_tpose(arms(0, -0.8)));
	CHECK(not tpose_detector::is_tpose(arms(0, 0, {0, 1.65, 0}, 0.25, 0.8)));
	CHECK(not tpose_detector::is_tpose(arms(0, 0, {0, 1.65, 0}, 0.6, -0.4)));
	auto in = arms();
	in.left = glm::vec3{-0.2, 1.4, -0.6};
	in.right = glm::vec3{0.2, 1.4, -0.6};
	CHECK(not tpose_detector::is_tpose(in));
	in = arms();
	in.right = glm::vec3{0.2, 0.9, 0};
	CHECK(not tpose_detector::is_tpose(in));
	in = arms(0, 1.5, {0, 0.2, 0}, 0.72, 0.05);
	CHECK(not tpose_detector::is_tpose(in));
	in = arms();
	std::swap(in.left, in.right);
	CHECK(not tpose_detector::is_tpose(in));

	std::puts(failures ? "HAY FALLOS" : "T-pose: todo correcto");
	return failures != 0;
}
