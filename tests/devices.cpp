#include "check.h"
#include "shauna/fbt/simulation/driver/devices.h"

#include <numbers>

using namespace shauna::fbt::simulation;

struct pose_of_grip
{
	body_solver::pose operator()(const grip_offset & offset) const
	{
		return to_grip({{0, 0, 0}, Eigen::Quaternionf::Identity()}, offset);
	}
};

int main()
{
	const char * model = R"({
		"components": {
			"handgrip": { "component_local": { "origin": [0, 0.01, 0.02], "rotate_xyz": [5, 0, 0] } },
			"openxr_grip": { "component_local": { "origin": [-0.007, -0.00182941, 0.1019482], "rotate_xyz": [20.6, 0.0, 0.0] } },
			"tip": { "component_local": { "origin": [0.1, 0, 0] } },
			"button": { "filename": "button.obj" }
		}
	})";
	const auto grip = grip_from_model(model, "openxr_grip");
	CHECK(grip and *grip == *known_grip("oculus_touch", 1));
	CHECK(grip_from_model(model, "handgrip")->rotation[0] == 5);
	CHECK(grip_from_model(model, "tip")->rotation[0] == 0);
	CHECK(not grip_from_model(model, "button"));
	CHECK(not grip_from_model(model, "base"));
	for (const char * wrong: {"", "[]", "{", "{}", R"({"components": []})", R"({"components": {"openxr_grip": 1}})", R"({"components": {"openxr_grip": {"component_local": {"origin": [1, 2]}}}})", R"({"components": {"openxr_grip": {"component_local": {"origin": ["a", 0, 0]}}}})", R"({"components": {"openxr_grip": {"component_local": {"origin": [70, 0, 10]}}}})"})
		CHECK(not grip_from_model(wrong, "openxr_grip"));

	for (const char * type: {"oculus_touch", "knuckles", "vive_controller", "holographic_controller", "hpmotioncontroller"})
	{
		const auto left = known_grip(type, 0), right = known_grip(type, 1);
		CHECK(left and right);
		CHECK(left->position[0] == -right->position[0] and left->position[1] == right->position[1] and left->position[2] == right->position[2]);
		CHECK(left->rotation[0] == right->rotation[0] and left->rotation[1] == -right->rotation[1] and left->rotation[2] == -right->rotation[2]);
		CHECK(left->position[2] > 0.08);
	}
	CHECK(not known_grip("something_new", 0));
	const pose_of_grip still_hand;
	for (const char * type: {"oculus_touch", "knuckles", "vive_controller", "holographic_controller"})
	{
		for (int side: {0, 1})
		{
			const auto real = still_hand(*known_grip(type, side)), general = still_hand(general_grip()), nothing = still_hand({});
			CHECK((real.position - general.position).norm() < 0.03f and real.orientation.angularDistance(general.orientation) < 0.27f);
			CHECK((real.position - nothing.position).norm() > 0.09f);
		}
	}

	const body_solver::pose raw{{1, 2, 3}, Eigen::Quaternionf(Eigen::AngleAxisf(std::numbers::pi_v<float> / 2, Eigen::Vector3f::UnitY()))};
	const auto moved = to_grip(raw, {{0, 0, 0.1f}, {90, 0, 0}});
	CHECK((moved.position - Eigen::Vector3f(1.1, 2, 3)).norm() < 1e-5);
	CHECK((moved.orientation * -Eigen::Vector3f::UnitZ() - Eigen::Vector3f::UnitY()).norm() < 1e-5);
	const auto still = to_grip(raw, {});
	CHECK((still.position - raw.position).norm() < 1e-6 and still.orientation.angularDistance(raw.orientation) < 1e-3);

	const char * rooms = R"({
		"jsonid": "chaperone_info",
		"universes": [
			{ "standing": { "translation": [1, 2.5, 3], "yaw": 0 }, "universeID": "1234567890123456789" },
			{ "standing": { "translation": [1, 0.25, 3], "yaw": 1 }, "universeID": "2" },
			{ "seated": {}, "universeID": "3" }
		]
	})";
	CHECK(height_from_floor(rooms, 1234567890123456789) == 2.5f);
	CHECK(height_from_floor(rooms, 2) == 0.25f);
	CHECK(not height_from_floor(rooms, 3));
	CHECK(not height_from_floor(rooms, 4));
	for (const char * wrong: {"", "[]", "{}", R"({"universes": {}})", R"({"universes": [1, {}]})", "{\"universes\": ["})
		CHECK(not height_from_floor(wrong, 2));
	return finish();
}
