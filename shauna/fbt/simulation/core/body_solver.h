#pragma once

#include "shauna/fbt/simulation/core/body_poses.h"

#include <Eigen/Core>
#include <Eigen/Geometry>
#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace shauna::fbt::simulation
{
class body_solver
{
public:
	using posture = body_posture;
	using vec3 = Eigen::Vector3f;
	using quat = Eigen::Quaternionf;

	struct pose
	{
		vec3 position = vec3::Zero();
		quat orientation = quat::Identity();
	};

	struct skeleton
	{
		vec3 hips;
		vec3 neck;
		std::array<vec3, 2> upper_leg;
		std::array<vec3, 2> shoulder;
		std::array<vec3, 2> elbow;
		bool reliable = true;
	};

	struct hand
	{
		pose start;
		pose current;
	};

	struct input
	{
		int64_t time;
		pose head;
		std::optional<skeleton> joints;
		std::array<std::optional<pose>, 2> hands;
		std::array<std::optional<hand>, 2> feet;
		float feet_reach = 1;
		leg_control legs = leg_control::foot;
		bool push = false;
		float hip_motion = 1.5;
		bool dance = false;
		bool detect_all_fours = true;
		bool detect_lying_front = true;
		float leg_stretch = 0;
		float body_smoothing = 0;
		float leg_smoothing = 0.5;
	};

	enum joint
	{
		hip,
		left_knee,
		right_knee,
		left_foot,
		right_foot,
		chest,
		left_elbow,
		right_elbow,
		joint_count,
	};

	struct result
	{
		std::array<pose, joint_count> joints;
		body_posture posture;
		std::array<float, 2> touch{};
		bool dancing = false;
	};

	explicit body_solver(const body_poses & poses) :
	        poses(poses) {}

	void set_posture(posture p)
	{
		forced = p;
	}

	void set_height(float height)
	{
		if (height == chosen_height)
			return;
		chosen_height = height;
		height_known = false;
		blend_requested = true;
	}

	void set_calibration_pose(bool enabled)
	{
		if (enabled == calibration_pose)
			return;
		calibration_pose = enabled;
		blend_requested = true;
		if (enabled)
		{
			before_calibration = current;
			calibrated_at = last_neck;
		}
		else if (before_calibration != posture::standing and (last_neck - calibrated_at).norm() < 0.2)
			current = candidate = before_calibration;
	}

	void calibrate(float eyes);

	static std::optional<float> find_floor(float eyes, float height);

	static float standing_eyes(float height);

	void move_floor(float distance);

	void leave_seat();

	void pose_changed()
	{
		idle_time = 0;
		crawling = true;
		feet_blend_requested = true;
	}

	float follow_pose = 0;

	void reset_pushes();

	result update(const input &);

	posture current_posture() const
	{
		return current;
	}

	float height() const
	{
		return user_height;
	}

	std::string describe(const input &) const;

private:
	struct blend
	{
		vec3 position = vec3::Zero();
		quat orientation = quat::Identity();
		int64_t start = 0;
		int64_t duration = 0;

		void begin(const pose & from, const pose & to, int64_t now, int64_t duration);
		pose apply(const pose & target, int64_t now) const;
	};

	template <typename T>
	struct spring
	{
		T value;
		T speed;

		void update(const T & target, float dt, float stiffness)
		{
			const float decay = std::exp(-stiffness * dt);
			const T error = value - target;
			const T step = (speed + error * stiffness) * dt;
			value = target + (error + step) * decay;
			speed = (speed - step * stiffness) * decay;
		}
	};

	struct foot_state
	{
		pose current;
		pose from;
		pose to;
		int64_t start = 0;
		int64_t duration = 0;
		float lift = 0;
	};

	struct range
	{
		float lowest, highest;
		void include(float x)
		{
			lowest = std::min(lowest, x);
			highest = std::max(highest, x);
		}
		float middle() const
		{
			return (lowest + highest) / 2;
		}
		float clamp(float x) const
		{
			return std::clamp(x, lowest, highest);
		}
	};
	struct leg_limit
	{
		range bent{-0.61, 2.18};
		range open{-0.61, 1.13};
		range twist{-0.785, 1.309};
		float folded = 2.62;
	};

	struct contact
	{
		bool inside = false;
		bool pushing = false;
	};

	const body_poses & poses;
	posture forced = posture::automatic;
	posture current = posture::standing;
	posture candidate = posture::standing;
	int64_t candidate_since = 0;

	bool calibration_pose = false;
	posture before_calibration = posture::standing;
	vec3 calibrated_at = vec3::Zero();

	float user_height = 1.65;
	float chosen_height = 0;
	bool height_known = false;
	float slow_head_height = 0;

	int64_t last_time = 0;
	float last_head_height = 0;
	float vertical_speed = 0;

	struct sample
	{
		int64_t time = 0;
		vec3 neck = vec3::Zero();
	};
	std::array<sample, 100> history{};
	size_t history_next = 0;
	vec3 stood_at = vec3::Zero();
	int64_t stood_time = 0;
	int64_t stood_up = 0;
	int64_t lying_since = 0;
	int64_t changed_at = 0;
	vec3 quick_velocity = vec3::Zero();
	float sitting_for = 0, sitting_paused = 0;
	int64_t sat_at = 0;
	vec3 steady_at = vec3::Zero();
	int64_t steady_since = 0;
	std::array<float, 3> side_score{};
	float fell_forward = 0;
	float fell_aside = 0;
	float lying_side_sign = 1;

	vec3 anchor = vec3::Zero();
	bool anchor_pending = true;
	bool anchor_known = false;
	float seat_height = 0;
	float known_seat = 0;
	int64_t seated_since = 0;
	float roll = 0;
	float realigned = 0;
	float hip_bent = 0;
	float leg_stretch = 0;
	float leg_smoothing = 0.5;
	float body_smoothing = 0;
	std::array<vec3, 2> calm_hip{vec3::Zero(), vec3::Zero()};
	vec3 last_hip_target = vec3::Zero();
	void calm_down(const input &, const vec3 & neck, float dt, bool first, vec3 & hip_position);
	bool turning_lying = false;
	float misaligned = 0;
	vec3 slow_neck = vec3::Zero();
	vec3 drift = vec3::Zero();
	vec3 sway = vec3::Zero();
	vec3 pace = vec3::Zero();
	vec3 slow_pace = vec3::Zero();
	float strides = 0;
	float gait = 0;
	int64_t stepped_at = 0;
	float sway_speed = 0;
	struct
	{
		float sign = 1;
		float since = 0;
		float peak = 0;
		int half_cycles = 0;
	} swing;
	float swinging = 0;
	float hip_stays_ahead = 0, hip_stays_aside = 0;
	vec3 balance = vec3::Zero();
	quat chest_turn = quat::Identity();
	std::array<float, 2> shoulder_lift{};
	bool has_torso = false;
	vec3 last_neck = vec3::Zero();
	vec3 facing{0, 0, -1};
	vec3 chest_facing{0, 0, -1};
	vec3 feet_direction{0, 0, -1};
	bool turning = false;
	float turn_speed = 0;
	float looking_back = 0;
	spring<vec3> lean{vec3::Zero(), vec3::Zero()};
	spring<float> hip_height{0, 0};
	float round_back = 0;
	float support = 0;
	bool teleported = true;
	float jump = 0;
	struct
	{
		bool in_air = false;
		int64_t since = 0;
		float level = 0;
		float tuck = 0;
		float toes = 0;
	} leap;
	float rotation_time = 0.05;
	quat hip_orientation = quat::Identity();
	quat chest_orientation = quat::Identity();
	vec3 velocity = vec3::Zero();
	vec3 last_upright_hip = vec3::Zero();

	struct
	{
		float hands = 0;
		float quiet = 0;
		bool armed = false;
		bool deep = false;
		float stance = 0;
		float amount = 0;
		float thrust = 0;
		std::array<float, 2> slow{}, fast{}, power{}, speed{};
		int64_t last = 0;
		int axis = 0;
		int half_cycles = 0;
		float since = 0;
		float period = 0;
		float sign = 1;
	} dance;

	float turned_for = 0;

	std::array<foot_state, 2> steps;
	std::array<std::optional<pose>, 2> following{};
	std::array<vec3, 2> knee_fix{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> foot_fix{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> fixed_bend{vec3::Zero(), vec3::Zero()};
	std::array<bool, 2> fixed{};
	quat fix_frame = quat::Identity();
	bool fix_lying = false;
	std::array<int, 2> foot_over{-1, -1};
	std::array<bool, 2> coming_down{};
	struct leg_side
	{
		vec3 normal = vec3::UnitX();
		float distance = 100;
	};
	std::array<std::array<leg_side, 3>, 3> sides;
	std::array<vec3, 2> held_knee{vec3::Zero(), vec3::Zero()}, held_foot{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> shown_root{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> shown_knee{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> shown_foot{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> asked_knee{vec3::Zero(), vec3::Zero()}, asked_foot{vec3::Zero(), vec3::Zero()};
	std::array<quat, 2> free_ankle{quat::Identity(), quat::Identity()};
	bool step_now = false;
	int64_t still_since = 0;
	vec3 hip_rested = vec3::Zero();
	int64_t hip_rested_since = 0;
	bool feet_settled = false;
	int64_t rose_at = 0;

	float reclined = 0;
	posture lying_guess = posture::lying_back;
	posture seat_kind = posture::floor;
	std::array<pose, 2> seat_feet{};
	bool seat_feet_known = false;
	void watch_back(const input &, float dt);

	float rolling = 0;
	vec3 rest_neck = vec3::Zero(), rest_head = vec3::Zero();
	float looking_aside = 0;
	float lying_angle(posture) const;
	std::optional<float> head_turn(const quat & head) const;
	std::array<pose, 2> feet_as(posture, const vec3 & towards_feet, const pose & hip, const vec3 & balance);

	quat pose_frame() const;
	body_pose::foot posed_foot(int side) const;
	float floor_seat() const;
	std::optional<vec3> posed_knee(int side) const;
	std::array<bool, 2> exact_knee{};
	float idle_time = 0;

	bool on_all_fours(const input &) const;
	void crawling_torso(const input &, const vec3 & neck, float dt, bool first);
	struct knee_state
	{
		vec3 current = vec3::Zero(), from = vec3::Zero();
		vec3 facing = -vec3::UnitZ(), from_facing = -vec3::UnitZ();
		int64_t start = 0;
		float duration = 0.36f;
	};
	std::array<knee_state, 2> knees;
	bool crawling = false;
	int64_t knees_since = 0;
	struct rocking_state
	{
		vec3 origin = vec3::Zero();
		float direction = 0, extreme = 0;
		std::array<float, 2> turned_at{};
		std::array<int64_t, 2> turned{};
		bool active = false;
	};
	rocking_state rocking;
	bool keep_knees = false;
	struct sweep_state
	{
		int64_t start = 0;
		std::array<float, 2> angle{}, distance{}, height{};
		std::array<vec3, 2> ankle{vec3::Zero(), vec3::Zero()}, knee{vec3::Zero(), vec3::Zero()};
	};
	sweep_state sweep;
	bool sweep_requested = false;
	float settled_turn = 0;
	bool settling_turn = false;
	float upright_seat = 0;
	float away_from_seat = 0;
	std::array<vec3, 2> start_shin{vec3::Zero(), vec3::Zero()};
	int64_t chest_low_since = 0;
	bool reclining = false;
	std::array<vec3, 2> knee_hint{vec3(0, 0, -1), vec3(0, 0, -1)};
	std::array<vec3, 2> last_root{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> last_palm{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> last_bend{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> elbow_hint{vec3(0, -1, 0), vec3(0, -1, 0)};

	std::array<bool, 2> had_offset{};
	float control_height = 0;
	std::array<quat, 2> start_frame{quat::Identity(), quat::Identity()};
	std::array<vec3, 2> start_position{vec3::Zero(), vec3::Zero()};
	std::array<quat, 2> foot_turn{quat::Identity(), quat::Identity()};
	std::array<quat, 2> hand_turn{quat::Identity(), quat::Identity()};
	std::array<float, 2> start_twist{};
	std::array<leg_limit, 2> leg_limits;
	struct eased_leg
	{
		bool active = false;
		float released = 0;
		Eigen::Array4f angles{0, 0, 0, 0};
		Eigen::Array4f speed{0, 0, 0, 0};
		vec3 ankle = vec3::Zero(), ankle_speed = vec3::Zero();
		float thigh = 0, shin = 0;
	};
	std::array<eased_leg, 2> eased;
	std::array<vec3, 4> eased_apart{vec3::Zero(), vec3::Zero(), vec3::Zero(), vec3::Zero()};
	std::array<float, 2> asked_bent{};
	std::array<vec3, 2> shown_thigh{vec3(0, -1, 0), vec3(0, -1, 0)}, shown_shin{vec3(0, -1, 0), vec3(0, -1, 0)};
	std::array<float, 2> shown_stretch{1, 1};
	std::array<quat, 2> shown_ankle{quat::Identity(), quat::Identity()};
	std::array<vec3, 2> taken_knee{vec3(0, -1, 0), vec3(0, -1, 0)};
	std::array<vec3, 2> start_ankle{vec3::Zero(), vec3::Zero()};

	vec3 hip_push = vec3::Zero();
	std::array<contact, 2> contacts;
	std::array<vec3, 2> last_hand{vec3::Zero(), vec3::Zero()};
	std::array<vec3, 2> hand_speed{vec3::Zero(), vec3::Zero()};

	bool blend_requested = false;
	bool feet_blend_requested = false;
	std::array<blend, joint_count> blends;
	std::array<pose, joint_count> last_result;

	void learn_height(float head_height, float dt);
	vec3 neck_position(const pose & head) const;
	quat body_frame() const;

	void watch_movement(const input &, float dt);
	void watch_side(const input &, float dt);
	float moved_back(const vec3 & neck, int64_t time) const;
	bool sitting_down(const input &) const;
	bool resting_low(const input &) const;
	bool lying_down(const input &) const;
	bool getting_up(const input &) const;
	bool bending(const input &) const;
	posture classify_lying() const;
	posture classify_down(const input &) const;
	posture classify(const input &) const;
	void update_posture(const input &);
	void change_posture(const input &, posture);
	vec3 lying_direction(const quat & head) const;
	vec3 fell_origin(const vec3 & neck) const;
	float fell_from(const vec3 & neck) const;
	float fell_to_side(const vec3 & neck) const;
	vec3 seated_knee(int side) const;
	vec3 bend_from_foot(const pose & foot, const vec3 & axis, const vec3 & direction, float weight) const;
	void stretch_legs(const pose & hip, std::array<pose, 2> & feet) const;
	void take_knee(const input &, const pose & hip, int side, pose & foot, vec3 & knee_direction, float stretch, const vec3 & movement, const quat & turned);
	vec3 knee_front(const quat & pelvis, const vec3 & thigh, int side) const;
	vec3 human_shin(const quat & pelvis, const vec3 & thigh, const vec3 & wanted, int side, float slack) const;
	void human_leg(const pose & hip, int side, pose & foot, vec3 & knee_direction, float stretch, bool aim, bool begins, float dt);

	void update_torso(const input &, float dt, std::array<pose, joint_count> &);
	void upright_torso(const input &, const vec3 & neck, float dt, bool first);
	void seated_torso(const input &, const vec3 & neck, float dt, bool first);
	void lying_torso(const input &, const vec3 & neck, float dt, bool first);
	void update_facing(const input &, float dt, bool first);
	quat chest_from_hands(const input &, const vec3 & neck, float dt);
	void calibration_torso(const input &, float dt, std::array<pose, joint_count> &);
	vec3 shoulder_position(const vec3 & neck, const quat & chest, int side) const;

	std::array<pose, 2> feet_targets(const pose & hip, const vec3 & balance) const;
	void walk(const std::array<pose, 2> & targets, int64_t now, float dt, std::array<pose, joint_count> &);
	vec3 stance_center(int64_t now) const;
	void separate(pose & foot, const pose & other, int side, bool ordered) const;
	float foot_distance(const pose &, const pose &) const;
	void step_over(std::array<pose, joint_count> &, float dt, int over = -1);
	void push(const input &, float dt, std::array<pose, joint_count> &, result &);

	void limit_ankle(pose & foot, const vec3 & knee) const;
	quat shin_frame(const pose & foot, const pose & knee) const;
	vec3 ankle_rotation(const pose & foot, const pose & knee) const;
	void human_ankle(pose & foot, const pose & knee, int side) const;
	void watch_dance(const input &, const vec3 & neck, float dt);
	int over_side() const;
	void ease_legs(std::array<pose, joint_count> &, float dt);
	void untangle_legs(std::array<pose, joint_count> &, float dt);
	void remember_sides(const std::array<pose, joint_count> & out);
	void keep_apart(const quat & pelvis, const std::array<vec3, 2> & root, std::array<vec3, 2> & knee, std::array<vec3, 2> & ankle, const std::array<float, 2> & thigh, const std::array<float, 2> & shin, const std::array<vec3, 2> & toes) const;
	void place_legs(std::array<pose, joint_count> &, const std::array<vec3, 2> & knee_directions, float surface, const std::array<float, 2> & stretch, float dt);
	void limit_speed(pose &, int joint, const vec3 & movement, float speed, float dt) const;
	void place_arms(const input &, float dt, std::array<pose, joint_count> &);
	vec3 leg_root(const pose & hip, int side) const;
};

}
