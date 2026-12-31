#include "shauna/fbt/simulation/core/hand_to_foot.h"

#include <cstdio>

using vec3 = glm::vec3;
static int failures = 0;
#define CHECK(cond)                                                  \
	do                                                           \
	{                                                            \
		if (not(cond))                                       \
		{                                                    \
			++failures;                                  \
			printf("FALLO línea %d: %s\n", __LINE__, #cond); \
		}                                                    \
	} while (0)

static bool near(vec3 a, vec3 b, float tolerance = 1e-3)
{
	return glm::length(a - b) < tolerance;
}

static vec3 movement(const shauna::fbt::simulation::hand_to_foot & feet, int side)
{
	return feet.current(side).position - feet.start(side).position;
}

static void test_feet()
{
	using namespace shauna::fbt::simulation;
	using pose = tracking_pose;
	constexpr uint8_t valid = pose_flags::position_valid | pose_flags::orientation_valid;
	auto make = [&](device_id id, vec3 p, glm::quat q = {1, 0, 0, 0}) {
		pose res{};
		res.pose = {.orientation = {q.x, q.y, q.z, q.w}, .position = {p.x, p.y, p.z}};
		res.device = id;
		res.flags = valid;
		return res;
	};
	auto get = [](const std::vector<pose> & poses, device_id id) {
		for (const auto & i: poses)
			if (i.device == id)
				return hand_to_foot::to_vec(i.pose.position);
		return vec3{99};
	};

	hand_to_foot feet;
	std::vector<pose> poses{make(device_id::HEAD, {0, 1.6, 0}), make(device_id::LEFT_GRIP, {-0.2, 1, -0.3}), make(device_id::RIGHT_GRIP, {0.2, 1, -0.3}), make(device_id::RIGHT_AIM, {0.2, 1, -0.35})};
	CHECK(not feet.process(poses, true));

	feet.set_active(2);
	CHECK(feet.process(poses, true));
	CHECK(near(movement(feet, 1), {}));
	CHECK(feet.is_active(1) and not feet.is_active(0));

	const auto turn = glm::angleAxis(0.5f, vec3{0, 1, 0});
	poses = {make(device_id::HEAD, {0, 1.6, 0}), make(device_id::LEFT_GRIP, {-0.5, 1, 0}), make(device_id::RIGHT_GRIP, {0.3, 1.2, -0.6}, turn), make(device_id::RIGHT_AIM, {0.3, 1.2, -0.65}, turn)};
	CHECK(feet.process(poses, true));
	CHECK(near(movement(feet, 1), {0.1, 0.2, -0.3}));
	CHECK(std::abs(glm::dot(feet.current(1).orientation, turn)) > 0.9999);
	CHECK(near(get(poses, device_id::RIGHT_GRIP), {0.2, 1, -0.3}));
	CHECK(near(get(poses, device_id::RIGHT_AIM), {0.2, 1, -0.35}));
	CHECK(near(get(poses, device_id::LEFT_GRIP), {-0.5, 1, 0}));

	poses = {make(device_id::HEAD, {1, 1.6, 0}), make(device_id::RIGHT_GRIP, {1.3, 1.2, -0.6}, turn)};
	feet.process(poses, false);
	CHECK(near(movement(feet, 1), {0.1, 0.2, -0.3}));
	CHECK(near(get(poses, device_id::RIGHT_GRIP), {1.3, 1.2, -0.6}));

	feet.set_active(0);
	CHECK(not feet.process(poses, true));
	feet.set_active(2);
	feet.process(poses, true);
	CHECK(near(movement(feet, 1), {}));
}

int main()
{
	test_feet();
	printf(failures ? "%d fallos\n" : "todo correcto\n", failures);
	return failures != 0;
}
