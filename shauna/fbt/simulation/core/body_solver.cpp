#include "shauna/fbt/simulation/core/body_solver.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <tuple>

namespace
{
using vec3 = Eigen::Vector3f;
using quat = Eigen::Quaternionf;

constexpr float eye_height = 0.936;
constexpr float neck_below_eyes = 0.055;
constexpr float neck_behind_eyes = 0.05;
constexpr float torso_length = 0.345;
constexpr float hip_half_width = shauna::fbt::simulation::body_pose::hip_half_width;
constexpr float shoulder_half_width = 0.108;
constexpr float shoulder_below_neck = 0.07;
constexpr float upper_arm_length = 0.166;
constexpr float forearm_length = 0.180;
constexpr float chest_fraction = 0.56;
constexpr float thigh_length = shauna::fbt::simulation::body_pose::thigh_length;
constexpr float seat_level = 0.555;
constexpr float shin_length = shauna::fbt::simulation::body_pose::shin_length;
constexpr float ankle_height = 0.045;
constexpr float foot_front = 0.095;
constexpr float foot_back = 0.03;
constexpr float foot_gap = 0.062;
constexpr float leg_length = shauna::fbt::simulation::body_pose::leg_length;

constexpr float lying_height = 0.055;
constexpr float floor_height = 0.088;
constexpr float lowest_floor_seat = 0.066;

constexpr float deg = std::numbers::pi_v<float> / 180;
constexpr int64_t ms = 1'000'000;

const vec3 up = vec3::UnitY();

vec3 horizontal(const vec3 & v)
{
	return {v.x(), 0, v.z()};
}

vec3 safe_normalized(const vec3 & v, const vec3 & fallback)
{
	const float n = v.norm();
	return n > 1e-4 ? vec3(v / n) : fallback;
}

quat basis(const vec3 & y_axis, const vec3 & forward)
{
	const vec3 y = safe_normalized(y_axis, up);
	vec3 z = -(forward - y * y.dot(forward));
	if (z.norm() < 1e-3)
		z = y.unitOrthogonal();
	z.normalize();
	Eigen::Matrix3f m;
	m << y.cross(z), y, z;
	return quat(m).normalized();
}

float smoothing(float dt, float time_constant)
{
	return 1 - std::exp(-dt / time_constant);
}

float smoothstep(float x)
{
	x = std::clamp(x, 0.f, 1.f);
	return x * x * (3 - 2 * x);
}

float yaw_between(const vec3 & from, const vec3 & to)
{
	return std::atan2(from.cross(to).y(), from.dot(to));
}

vec3 turn(const vec3 & from, const vec3 & to, float amount)
{
	const vec3 res = Eigen::AngleAxisf(yaw_between(from, to) * amount, up) * from;
	return safe_normalized(horizontal(res), to);
}

vec3 heading(const quat & head, const vec3 & fallback)
{
	const auto r = head.toRotationMatrix();
	const vec3 crown = r.col(1), forward = -r.col(2);
	const vec3 res = horizontal(forward) * crown.y() - horizontal(crown) * forward.y();
	return res.norm() > 0.15 ? vec3(res.normalized()) : fallback;
}

quat soften(const quat & q)
{
	const float sine = q.vec().norm();
	if (sine < 1e-5)
		return quat::Identity();
	const float angle = 2 * std::atan2(sine, q.w());
	constexpr float soft = 12 * deg;
	return quat(Eigen::AngleAxisf(std::min(std::sqrt(angle * angle + soft * soft) - soft, 130 * deg), q.vec() / sine));
}

vec3 rotation_vector(quat q)
{
	if (q.w() < 0)
		q.coeffs() = -q.coeffs();
	const float sine = q.vec().norm();
	return sine < 1e-5 ? vec3(2 * q.vec()) : vec3(q.vec() / sine * 2 * std::atan2(sine, q.w()));
}

bool is_lying(shauna::fbt::simulation::body_posture p)
{
	using enum shauna::fbt::simulation::body_posture;
	return p == lying_back or p == lying_front or p == lying_side;
}

vec3 limit(const vec3 & v, float length)
{
	const float n = v.norm();
	return n > length ? vec3(v * (length / n)) : v;
}

vec3 raise_knee(const vec3 & bend, const vec3 & axis, float center, float away, float lowest, const vec3 & previous)
{
	const vec3 highest = up - axis * axis.y();
	if (center + away * bend.y() >= lowest or highest.norm() <= 0.05 or away <= 0.01)
		return bend;
	const vec3 e1 = highest.normalized();
	const vec3 e2 = axis.cross(e1);
	const float a = std::clamp((lowest - center) / (away * e1.y()), -1.f, 1.f);
	const float side = bend.dot(e2) + 0.35f * std::clamp(previous.dot(e2) * 5, -1.f, 1.f);
	return a * e1 + std::copysign(std::sqrt(1 - a * a), side) * e2;
}

float knee_turn(const vec3 & from, const vec3 & to, const vec3 & axis, float center, float away, float lowest)
{
	const float shortest = std::atan2(axis.dot(from.cross(to)), from.dot(to));
	const vec3 highest = up - axis * axis.y();
	if (highest.norm() <= 0.5f or center - away * highest.norm() > lowest - 0.25f * away)
		return shortest;
	const vec3 e1 = highest.normalized(), e2 = axis.cross(e1);
	return std::atan2(to.dot(e2), to.dot(e1)) - std::atan2(from.dot(e2), from.dot(e1));
}

struct leg_shape
{
	std::array<vec3, 4> joints;
	float height;

	struct point
	{
		vec3 position;
		float knee, ankle;
		float radius;
	};

	point at(int part, float t) const
	{
		if (part == 0)
			t = 0.35f + 0.65f * t;
		constexpr std::array from{0.0555f, 0.031f, 0.02f}, to{0.031f, 0.021f, 0.02f};
		return {
		        .position = joints[part] + (joints[part + 1] - joints[part]) * t,
		        .knee = part == 0 ? t : part == 1 ? 1 - t : 0,
		        .ankle = part == 0 ? 0 : part == 1 ? t : 1,
		        .radius = std::lerp(from[part], to[part], t) * height * (part == 0 ? 0.9f : 1.f),
		};
	}

	std::pair<point, point> closest(int part, const leg_shape & other, int other_part) const
	{
		const vec3 a = at(part, 0).position, u = at(part, 1).position - a;
		const vec3 b = other.at(other_part, 0).position, v = other.at(other_part, 1).position - b, w = a - b;
		const float uu = std::max(u.squaredNorm(), 1e-7f), uv = u.dot(v), vv = std::max(v.squaredNorm(), 1e-7f), uw = u.dot(w), vw = v.dot(w), det = uu * vv - uv * uv;
		float s = det > 1e-7f ? std::clamp((uv * vw - vv * uw) / det, 0.f, 1.f) : 0.5f;
		const float t = std::clamp((uv * s + vw) / vv, 0.f, 1.f);
		s = std::clamp((uv * t - uw) / uu, 0.f, 1.f);
		return {at(part, s), other.at(other_part, t)};
	}
};

float thigh_twist(const quat & pelvis, const vec3 & thigh, const vec3 & shin, int side)
{
	const quat to_pelvis = pelvis.conjugate();
	const vec3 t = to_pelvis * thigh.normalized(), hinge = to_pelvis * shin.cross(thigh);
	if (hinge.norm() < 1e-4f or t.y() > 0.98f)
		return 0;
	const vec3 natural = quat::FromTwoVectors(vec3(0, -1, 0), t) * vec3(1, 0, 0);
	const float angle = std::atan2(t.dot(natural.cross(hinge)), natural.dot(hinge));
	return side == 0 ? -angle : angle;
}

vec3 natural_bend(const quat & pelvis, const vec3 & axis)
{
	return pelvis * (quat::FromTwoVectors(vec3(0, -1, 0), pelvis.conjugate() * axis) * vec3(0, 0, -1));
}

std::array<float, 2> thigh_angles(const quat & pelvis, const vec3 & thigh, int side)
{
	const vec3 t = pelvis.conjugate() * safe_normalized(thigh, pelvis * vec3(0, -1, 0));
	float bent = std::atan2(-t.z(), -t.y());
	if (bent < -135 * deg)
		bent += 2 * std::numbers::pi_v<float>;
	return {bent, std::asin(std::clamp(side == 0 ? -t.x() : t.x(), -1.f, 1.f))};
}

vec3 thigh_direction(const quat & pelvis, float bent, float open, int side)
{
	return pelvis * vec3((side == 0 ? -1 : 1) * std::sin(open), -std::cos(bent) * std::cos(open), -std::sin(bent) * std::cos(open));
}

float turn_next_to(float angle, float other)
{
	constexpr float turn = 2 * std::numbers::pi_v<float>;
	return angle + turn * std::round((other - angle) / turn);
}

vec3 move_thigh(const quat & pelvis, const vec3 & from, float bent, float open, float middle, float most, int side)
{
	auto [last_bent, last_open] = thigh_angles(pelvis, from, side);
	last_bent = turn_next_to(last_bent, middle);
	const float x = bent - last_bent, y = open - last_open, distance = std::hypot(x, y), amount = distance > most ? most / distance : 1;
	return thigh_direction(pelvis, last_bent + x * amount, last_open + y * amount, side);
}

vec3 turn_towards(const vec3 & from, const vec3 & to, float most)
{
	const float angle = std::acos(std::clamp(from.dot(to), -1.f, 1.f));
	return angle > most ? vec3(quat::Identity().slerp(most / angle, quat::FromTwoVectors(from, to)) * from) : to;
}

vec3 human_knee(const vec3 & bend, const quat & pelvis, const vec3 & axis, float along, float away, float length, int side, float start)
{
	const float straight = 1 - smoothstep((away / length - 0.06f) / 0.16f);
	const float lowest = std::lerp(std::min(-45 * deg, start), -20 * deg, straight), highest = std::lerp(std::max(75 * deg, start), 30 * deg, straight);
	const float bent = std::max(away, 0.12f * length);
	auto excess = [&](float angle) {
		const vec3 thigh = axis * along + Eigen::AngleAxisf(angle, axis) * bend * bent;
		const float twist = thigh_twist(pelvis, thigh, axis * length - thigh, side);
		return std::max({0.f, lowest - twist, twist - highest});
	};
	if (excess(0) <= 0)
		return bend;
	float best = 0, least = excess(0);
	for (int i = 1; i <= 45 and least > 0.01f; ++i)
	{
		for (float sign: {1.f, -1.f})
		{
			if (const float e = excess(sign * 4 * i * deg); e < least - 0.01f)
			{
				least = e;
				best = sign * 4 * i * deg;
			}
		}
	}
	return Eigen::AngleAxisf(best, axis) * bend;
}

float soft_limit(float x, float noise, float limit)
{
	const float a = std::sqrt(x * x + noise * noise) - noise;
	return limit > 0 ? std::copysign(limit * std::tanh(a / limit), x) : 0;
}

vec3 right_of(const vec3 & facing)
{
	return facing.cross(up);
}

float resting_ankle(const quat & foot)
{
	const float sole = std::max(0.f, (foot * vec3(0, 1, 0)).y()), sideways = std::abs((foot * vec3(1, 0, 0)).y()), toes_up = std::max(0.f, (foot * vec3(0, 0, -1)).y());
	return std::max({0.025f, sole * ankle_height + sideways * 0.012f, toes_up * 0.03f + sole * 0.04f});
}

float segment_distance(const vec3 & a, const vec3 & b, const vec3 & c, const vec3 & d)
{
	auto cross = [](const vec3 & u, const vec3 & v) { return u.x() * v.z() - u.z() * v.x(); };
	const vec3 ab = horizontal(b - a), cd = horizontal(d - c), ac = horizontal(c - a);
	if (const float k = cross(ab, cd); std::abs(k) > 1e-7)
	{
		const float t = cross(ac, cd) / k, u = cross(ac, ab) / k;
		if (t >= 0 and t <= 1 and u >= 0 and u <= 1)
			return 0;
	}
	auto point = [](const vec3 & p, const vec3 & a, const vec3 & ab) {
		const vec3 ap = horizontal(p - a);
		return (ap - ab * std::clamp(ap.dot(ab) / std::max(ab.squaredNorm(), 1e-6f), 0.f, 1.f)).norm();
	};
	return std::min({point(a, c, cd), point(b, c, cd), point(c, a, ab), point(d, a, ab)});
}
}

namespace shauna::fbt::simulation
{
void body_solver::blend::begin(const pose & from, const pose & to, int64_t now, int64_t duration_)
{
	position = from.position - to.position;
	orientation = (from.orientation * to.orientation.conjugate()).normalized();
	start = now;
	duration = duration_;
}

body_solver::pose body_solver::blend::apply(const pose & target, int64_t now) const
{
	if (duration == 0 or now >= start + duration)
		return target;
	const float remaining = 1 - smoothstep(float(now - start) / duration);
	return {
	        .position = target.position + position * remaining,
	        .orientation = (quat::Identity().slerp(remaining, orientation) * target.orientation).normalized(),
	};
}

void body_solver::learn_height(float head_height, float dt)
{
	if (not height_known)
	{
		if (chosen_height > 0)
			user_height = chosen_height;
		else if (poses.user_height)
			user_height = *poses.user_height;
		height_known = true;
	}

	if (chosen_height > 0 or poses.user_height)
		return;

	slow_head_height += (head_height - slow_head_height) * smoothing(dt, 1);
	const float height = slow_head_height / eye_height;
	if (height > user_height + 0.02 and head_height / eye_height > user_height)
		user_height = std::min(height, 2.2f);
}

void body_solver::calibrate(float eyes)
{
	slow_head_height = eyes;
	if (chosen_height == 0 and not poses.user_height)
		user_height = std::clamp(eyes / eye_height, 1.2f, 2.2f);
	else
		height_known = false;
	reset_pushes();
	blend_requested = true;
}

float body_solver::standing_eyes(float height)
{
	return height * eye_height;
}

std::optional<float> body_solver::find_floor(float eyes, float height)
{
	const float floor = eyes - standing_eyes(height);
	if (not std::isfinite(floor) or std::abs(floor) > 5)
		return std::nullopt;
	return floor;
}

void body_solver::move_floor(float distance)
{
	slow_head_height -= distance;
	last_head_height -= distance;
	control_height -= distance;
	last_neck.y() -= distance;
	last_upright_hip.y() -= distance;
	support -= distance;
	anchor.y() -= distance;
	seat_height -= distance;
	stood_at.y() -= distance;
	for (auto & i: history)
		i.neck.y() -= distance;
	for (auto & i: last_result)
		i.position.y() -= distance;
	for (auto & i: last_hand)
		i.y() -= distance;
	has_torso = false;
	blend_requested = true;
}

void body_solver::leave_seat()
{
	before_calibration = posture::standing;
	if (current == posture::standing)
		return;
	current = candidate = posture::standing;
	hip_push = vec3::Zero();
	step_now = true;
}

void body_solver::reset_pushes()
{
	if (current != posture::standing)
		anchor -= hip_push;
	realigned = hip_bent = 0;
	hip_push = vec3::Zero();
	contacts.fill({.inside = true, .pushing = false});
	blend_requested = true;
}

body_solver::vec3 body_solver::neck_position(const pose & head) const
{
	return head.position + head.orientation * vec3(0, -neck_below_eyes, neck_behind_eyes) * user_height;
}

body_solver::quat body_solver::body_frame() const
{
	return basis(up, is_lying(current) ? feet_direction : facing);
}

void body_solver::watch_movement(const input & in, float dt)
{
	const vec3 neck = neck_position(in.head);
	const float height = in.head.position.y() / (user_height * eye_height);

	if (const vec3 moved = horizontal(neck - last_neck); has_torso and moved.norm() > 0.5)
	{
		stood_at += moved;
		for (auto & i: history)
			i.neck += moved;
	}

	if (stood_time == 0)
	{
		stood_at = neck;
		stood_time = in.time;
	}
	if (height > 0.93 and vertical_speed > -0.25)
	{
		stood_at = neck;
		stood_time = in.time;
	}

	if (dt > 0)
	{
		quick_velocity += ((has_torso ? vec3((neck - last_neck) / dt) : vec3::Zero()) - quick_velocity) * smoothing(dt, 0.03);
		const float speed = quick_velocity.norm(), level = neck.y() / user_height;
		const float direction = speed > 0.05 ? (-2 * quick_velocity.dot(facing) - quick_velocity.y()) / (std::sqrt(5.f) * speed) : 0;
		const float window = std::clamp(std::min((level - 0.54f) / 0.06f, (0.86f - level) / 0.06f), 0.f, 1.f);
		if (direction > 0.78 and smoothstep(window * direction * std::min(speed / 1.35f, 1.f)) > 0.2)
		{
			sitting_for += dt;
			sitting_paused = 0;
			if (sitting_for > 0.2)
				sat_at = in.time;
		}
		else if ((sitting_paused += dt) > 0.025)
			sitting_for = 0;
	}

	if (steady_since == 0 or horizontal(neck - steady_at).norm() > 0.07 or std::abs(neck.y() - steady_at.y()) > 0.06)
	{
		steady_at = neck;
		steady_since = in.time;
	}

	if (const auto & newest = history[(history_next + history.size() - 1) % history.size()]; in.time - newest.time >= 45 * ms)
	{
		history[history_next] = {in.time, neck};
		history_next = (history_next + 1) % history.size();
	}
	watch_side(in, dt);
}

float body_solver::moved_back(const vec3 & neck, int64_t time) const
{
	float res = 0;
	for (const auto & i: history)
	{
		if (i.time and last_time - i.time < time)
			res = std::max(res, (i.neck - neck).dot(facing));
	}
	return res;
}

bool body_solver::sitting_down(const input & in) const
{
	const vec3 neck = neck_position(in.head);
	const float height = in.head.position.y() / (user_height * eye_height);
	if (height < seat_level or height > 0.88)
		return false;
	for (const auto & i: history)
	{
		if (i.time and last_time - i.time < 2000 * ms and neck.y() - i.neck.y() > 0.1f * user_height)
			return false;
	}
	if (sat_at and in.time - sat_at < 1500 * ms)
		return true;
	const float from_feet = (stood_at - neck).dot(facing);
	const int64_t low_for = in.time - stood_time;
	if (low_for < 4000 * ms)
		return from_feet > 0.075f * user_height and moved_back(neck, 2000 * ms) > 0.05f * user_height;
	const bool walked = horizontal(neck - stood_at).norm() > 1;
	return moved_back(neck, 1300 * ms) > 0.085f * user_height and (walked or from_feet > 0.02f * user_height);
}

bool body_solver::resting_low(const input & in) const
{
	const float height = in.head.position.y() / (user_height * eye_height);
	if (height < 0.57 or height > 0.76 or bending(in))
		return false;
	const vec3 from_feet = horizontal(stood_at - neck_position(in.head));
	const bool away = from_feet.dot(facing) > 0.06f * user_height or from_feet.norm() > 0.2f * user_height;
	const bool ahead = from_feet.dot(facing) < -0.08f * user_height and from_feet.norm() < 0.35f * user_height;
	return not ahead and in.time - steady_since > (away ? 2500 : 7000) * ms;
}

bool body_solver::bending(const input & in) const
{
	const float forward_y = -in.head.orientation.toRotationMatrix()(1, 2);
	const vec3 from = current == posture::chair or current == posture::floor ? anchor : stood_at;
	return forward_y < -0.35 and horizontal(neck_position(in.head) - from).dot(facing) > 0.1f * user_height;
}

bool body_solver::lying_down(const input & in) const
{
	const auto r = in.head.orientation.toRotationMatrix();
	const float right_y = std::abs(r(1, 0)), forward_y = -r(1, 2);
	const float height = in.head.position.y() / (user_height * eye_height);

	if (height < 0.2)
		return true;
	if (height < 0.29)
		return not bending(in) or in.time - stood_time > 5000 * ms;
	if (height > 0.58)
		return false;
	if (current == posture::floor and height < 0.37 and forward_y > -0.15 and horizontal(anchor - neck_position(in.head)).dot(facing) > 0.3f * torso_length * user_height)
		return true;

	if (in.joints and in.joints->reliable and height < 0.52 and safe_normalized(in.joints->neck - in.joints->hips, up).y() < 0.4)
		return true;

	if ((current == posture::chair or current == posture::floor) and reclined > 0.45)
		return true;

	const bool high = height > 0.43;
	const bool head_down = forward_y > (high ? 0.7 : 0.6) or right_y > (high ? 0.78 : 0.62) or (height < 0.36 and forward_y < -0.6 and not bending(in));
	if (not head_down or (high and bending(in)))
		return false;

	const vec3 neck = neck_position(in.head);
	if (current == posture::chair or current == posture::floor)
		return neck.y() - seat_height < 0.48f * torso_length * user_height;
	for (const auto & i: history)
	{
		if (i.time and last_time - i.time < 4500 * ms and i.neck.y() - neck.y() > 0.12f * user_height and horizontal(i.neck - neck).norm() > 0.1f * user_height)
			return true;
	}
	return height < 0.35;
}

float body_solver::lying_angle(posture p) const
{
	constexpr float half_turn = std::numbers::pi_v<float>;
	return p == posture::lying_front ? half_turn : p == posture::lying_side ? lying_side_sign * half_turn / 2 : 0;
}

std::optional<float> body_solver::head_turn(const quat & head) const
{
	const vec3 look = head * vec3(0, 0, -1), left_side_front = (-feet_direction).cross(up);
	const float across = look.dot(left_side_front), above = look.y();
	if (std::hypot(across, above) < 0.45)
		return {};
	return std::remainder(std::atan2(across, above) - lying_angle(current), 2 * std::numbers::pi_v<float>);
}

void body_solver::watch_back(const input & in, float dt)
{
	const bool lying = is_lying(current), seated = current == posture::chair or current == posture::floor;
	float wanted = 0;
	if (current == posture::lying_front or current == posture::lying_side or (lying and anchor_pending))
		wanted = 1;
	else if ((lying or seated) and not anchor_pending)
	{
		const float length = torso_length * user_height;
		const vec3 back = neck_position(in.head) - vec3(anchor.x(), lying ? support : seat_height, anchor.z());
		const float upright = back.y() / std::max(back.norm(), 0.5f * length);
		wanted = smoothstep((1 - upright - 0.2f) / 0.28f);
		if (seated and (back.dot(facing) > 0.3f * horizontal(back).norm() or bending(in)))
			wanted = 0;
	}
	reclined += (wanted - reclined) * smoothing(dt, 0.07);
	if (seated and reclined < 0.02)
	{
		lying_guess = classify_lying();
		if (lying_guess == posture::lying_front and not in.detect_lying_front)
			lying_guess = posture::lying_side;
	}
}

bool body_solver::getting_up(const input & in) const
{
	const auto r = in.head.orientation.toRotationMatrix();
	const float height = in.head.position.y() / (user_height * eye_height);
	const float raised = neck_position(in.head).y() - support;
	if (height > 0.7)
		return true;
	return r(1, 1) > 0.7 and raised > 0.72f * torso_length * user_height;
}

void body_solver::watch_side(const input & in, float dt)
{
	const auto r = in.head.orientation.toRotationMatrix();
	const float right_y = r(1, 0), forward_y = -r(1, 2);
	const vec3 neck = neck_position(in.head);
	const bool lying = is_lying(current);
	const vec3 feet = lying ? feet_direction : lying_direction(in.head.orientation);
	const vec3 left_side_front = (-feet).cross(up);

	std::array<float, 3> score{
	        1.3f * forward_y + 0.05f,
	        -1.3f * forward_y,
	        2.4f * (std::abs(right_y) - 0.52f),
	};

	float above = 0, sides = 0;
	std::array<float, 2> across{};
	int count = 0;
	for (int side = 0; side < 2; ++side)
	{
		if (not in.hands[side] or in.feet[side] or had_offset[side])
			continue;
		const vec3 hand = in.hands[side]->position - neck;
		above += hand.y();
		across[side] = hand.dot(left_side_front);
		++count;
	}
	if (count)
	{
		const float h = 0.55f * std::clamp((above / count + 0.02f) / 0.18f, -1.f, 1.f);
		score[0] += h;
		score[1] -= h;
	}
	if (count == 2)
	{
		const float nearest = std::min(std::abs(across[0]), std::abs(across[1]));
		const float sure = smoothstep((nearest - 0.04f) / 0.14f);
		if (across[0] * across[1] > 0)
		{
			sides = std::copysign(sure, across[0]);
			score[2] += 0.85f * sure;
		}
		else
			score[2] -= 0.5f * sure;
	}

	if (in.joints and in.joints->reliable)
	{
		const vec3 front = (in.joints->neck - in.joints->hips).cross(in.joints->shoulder[1] - in.joints->shoulder[0]);
		if (front.norm() > 1e-3)
		{
			const float y = front.normalized().y();
			score[0] += y;
			score[1] -= y;
		}
	}

	if (lying)
	{
		const float remembered = in.time - lying_since < 8000 * ms ? 0.75f : 0.35f;
		score[0] -= remembered * fell_forward;
		score[1] += remembered * fell_forward;
		score[2] += 1.2f * remembered * std::abs(fell_aside);
	}

	if (lying)
	{
		const auto turned = head_turn(in.head.orientation);
		const float angle = turned ? std::abs(*turned) : 0;
		const bool just_lying = in.time - lying_since < 1000 * ms;
		if (just_lying or angle < 25 * deg)
		{
			const float amount = just_lying ? 1 : smoothing(dt, 0.4);
			rest_neck += (neck - rest_neck) * amount;
			rest_head += (in.head.position - rest_head) * amount;
		}
		looking_aside = angle > 72 * deg ? looking_aside + dt : 0;
		auto across_body = [&](const vec3 & v) { return Eigen::Vector2f(v.y(), v.dot(left_side_front)); };
		const Eigen::Vector2f of_neck = across_body(neck - rest_neck), along = across_body(in.head.position - rest_head) - of_neck;
		const float fixed = along.squaredNorm() > 1e-6 ? std::clamp(-of_neck.dot(along) / along.squaredNorm(), 0.f, 1.f) : 0;
		float evidence = smoothstep(((of_neck + fixed * along).norm() - 0.025f) / 0.055f);
		evidence = std::max(evidence, smoothstep((angle - 100 * deg) / (20 * deg)));
		if (in.joints and in.joints->reliable)
			evidence = 1;
		if (count == 2 and turned and sides * std::sin(lying_angle(current) + *turned) > 0)
			evidence = std::max(evidence, std::abs(sides));
		if (looking_aside > 3)
			evidence = 1;
		rolling += ((just_lying ? 1 : evidence) - rolling) * smoothing(dt, 0.06);
		for (int i = 0; i < 3; ++i)
		{
			if (i != int(current) - int(posture::lying_back))
				score[i] -= 1.1f * (1 - rolling);
		}
	}
	else
		rolling = 1;

	float amount = dt > 0 ? smoothing(dt, lying and rolling > 0.7 ? 0.09 : 0.15) : 1;
	if (lying)
		amount *= 1 - 0.97f * smoothstep((r(1, 1) - 0.8f) / 0.12f);
	for (int i = 0; i < 3; ++i)
		side_score[i] += (score[i] - side_score[i]) * amount;

	const float left = right_y + 0.6f * sides + (lying and in.time - lying_since < 8000 * ms ? 0.3f * fell_aside : 0.f);
	if (std::abs(left) > 0.35)
		lying_side_sign = left > 0 ? 1 : -1;
}

body_solver::posture body_solver::classify_lying() const
{
	constexpr std::array sides{posture::lying_back, posture::lying_front, posture::lying_side};
	auto score = side_score;
	for (int i = 0; i < 3; ++i)
	{
		if (current == sides[i])
			score[i] += 0.45;
	}
	if (not is_lying(current))
	{
		const float fell = fell_from(last_neck);
		score[0] -= 1.1f * fell;
		score[1] += 1.1f * fell;
		const float aside = std::abs(fell_to_side(last_neck));
		score[1] -= aside;
		score[2] += 2 * aside;
	}
	return sides[std::ranges::max_element(score) - score.begin()];
}

body_solver::posture body_solver::classify_down(const input & in) const
{
	const auto res = classify_lying();
	if (res != posture::lying_front or in.detect_lying_front)
		return res;
	return in.detect_all_fours ? posture::all_fours : posture::lying_side;
}

bool body_solver::on_all_fours(const input & in) const
{
	if (not in.detect_all_fours or not in.hands[0] or not in.hands[1] or in.feet[0] or in.feet[1])
		return false;
	const vec3 neck = neck_position(in.head);
	const float height = in.head.position.y() / (user_height * eye_height), level = neck.y() / user_height;
	if (height > 0.68 or level < 0.31 or (current != posture::lying_front and level < 0.35))
		return false;
	for (const auto & hand: in.hands)
	{
		const vec3 from_neck = hand->position - neck;
		if (hand->position.y() > 0.13f * user_height or horizontal(from_neck).norm() > 0.42f * user_height)
			return false;
	}
	switch (current)
	{
		case posture::standing:
			return horizontal(neck - stood_at).norm() > 0.2f * user_height;
		case posture::floor:
			return (neck - anchor).dot(facing) > 0.5f * torso_length * user_height;
		case posture::lying_front:
			return true;
		default:
			return false;
	}
}

body_solver::posture body_solver::classify(const input & in) const
{
	if (calibration_pose)
		return posture::standing;
	if (forced == posture::lying_any)
		return classify_lying();
	if (forced != posture::automatic)
		return forced;
	if (dance.armed)
		return posture::standing;

	const float height = in.head.position.y() / (user_height * eye_height);
	if (current == posture::all_fours and in.detect_all_fours)
	{
		const vec3 neck = neck_position(in.head);
		const auto r = in.head.orientation.toRotationMatrix();
		if (height > 0.74)
			return posture::standing;
		if (in.hands[0] and in.hands[1] and height > 0.45 and (in.detect_lying_front or not lying_down(in)) and std::min(in.hands[0]->position.y(), in.hands[1]->position.y()) > 0.24f * user_height)
			return height < 0.67 ? posture::floor : posture::standing;
		if (neck.y() < 0.26f * user_height)
		{
			const float farthest = (in.time - chest_low_since < 1500 * ms and not rocking.active ? 0.44f : 0.53f) * user_height;
			if ((neck - (knees[0].current + knees[1].current) / 2).dot(facing) > farthest and in.detect_lying_front)
				return posture::lying_front;
			if (std::abs(r(1, 0)) > 0.85 or -r(1, 2) > 0.8)
				return classify_down(in);
		}
		return posture::all_fours;
	}
	if (on_all_fours(in))
		return posture::all_fours;
	if (is_lying(current) ? not getting_up(in) : lying_down(in))
		return classify_down(in);
	if (height > (current == posture::standing ? 0.8 : 0.9))
		return posture::standing;

	const bool on_floor = height < seat_level and not bending(in);
	switch (current)
	{
		case posture::chair:
			if (anchor.y() > seat_height + 0.07f * user_height and height > 0.7)
				return posture::standing;
			return on_floor and (height < 0.48 or in.time - seated_since < 3000 * ms) ? posture::floor : posture::chair;
		case posture::floor:
			return height > 0.67 ? posture::standing : posture::floor;
		case posture::lying_back:
		case posture::lying_front:
		case posture::lying_side:
			if (support > 0.17f * user_height)
				return posture::chair;
			return height < 0.67 and current != posture::lying_front ? posture::floor : posture::standing;
		default:
			if (sitting_down(in) or resting_low(in))
				return posture::chair;
			if (on_floor and in.time - stood_time < 6000 * ms and (neck_position(in.head) - stood_at).dot(facing) > 0.24f * user_height)
				return height < 0.36 ? classify_down(in) : posture::standing;
			return on_floor ? posture::floor : posture::standing;
	}
}

void body_solver::update_posture(const input & in)
{
	const bool controlled = in.feet[0] or in.feet[1];
	if (not controlled)
		control_height = in.head.position.y();
	else if (forced == posture::automatic and not calibration_pose and std::abs(in.head.position.y() - control_height) < 0.3)
		return;

	const auto detected = classify(in);
	if (detected == current)
	{
		candidate = current;
		return;
	}
	if (detected != candidate)
	{
		candidate = detected;
		candidate_since = in.time;
	}

	int64_t delay = 0;
	if (calibration_pose)
		delay = 0;
	else if (is_lying(current) and is_lying(detected))
	{
		auto score = [&](posture p) { return side_score[int(p) - int(posture::lying_back)]; };
		delay = std::lerp(400.f, 60.f, smoothstep((score(detected) - score(current) - 0.45f) / 0.5f)) * ms;
		delay += 1100 * smoothstep((in.head.orientation.toRotationMatrix()(1, 1) - 0.68f) / 0.14f) * ms;
	}
	else if (forced != posture::automatic)
		delay = 0;
	else
	{
		const float height = in.head.position.y() / (user_height * eye_height);
		const bool seated = current == posture::chair or current == posture::floor;
		if ((seated and is_lying(detected) and reclined > 0.45) or (detected == posture::floor and height < 0.5))
		{
			change_posture(in, detected);
			return;
		}
		if (in.time - changed_at < 900 * ms and height > 0.24 and height < 0.88 and detected != posture::all_fours)
			return;
		const float back_and_forth = std::abs(velocity.dot(facing));
		if (detected == posture::standing)
			delay = current == posture::floor ? 200 * ms : 100 * ms;
		else if (detected == posture::all_fours or current == posture::all_fours)
			delay = 350 * ms;
		else if (vertical_speed < (detected == posture::chair and in.time - sat_at < 1500 * ms ? -0.4f : -0.3f) or (detected == posture::floor and current == posture::standing and vertical_speed > 0.15) or (detected == posture::chair and (std::abs(vertical_speed) > 0.25 or back_and_forth > 0.3)))
		{
			candidate_since = in.time;
			return;
		}
		else
			delay = detected == posture::chair ? (in.time - sat_at < 1500 * ms ? 60 : 150) * ms : (detected == posture::floor ? 300 * ms : height > 0.43 ? 900 * ms : 300 * ms);
	}
	if (in.time - candidate_since < delay)
		return;
	change_posture(in, detected);
}

void body_solver::change_posture(const input & in, posture detected)
{
	const bool was_lying = is_lying(current), will_lie = is_lying(detected);
	const vec3 neck = neck_position(in.head);
	const bool was_seated = current == posture::chair or current == posture::floor;
	const bool went_down = will_lie and was_seated and detected == lying_guess and reclined > 0.3;
	if (will_lie and not was_lying)
	{
		seat_kind = was_seated ? current : posture::floor;
		seat_feet = {steps[0].current, steps[1].current};
		seat_feet_known = went_down;
		const vec3 wanted = [&] {
			const auto previous = current;
			current = detected;
			const vec3 res = lying_direction(in.head.orientation);
			current = previous;
			return res;
		}();
		const vec3 from = fell_origin(neck) - horizontal(neck);
		const float crown = horizontal(in.head.orientation.toRotationMatrix().col(1)).norm();
		vec3 direction = wanted * std::max(0.3f, crown);
		if (from.norm() > 0.12f * user_height and from.norm() < 1.5f * user_height)
			direction += from.normalized() * 0.8;
		fell_forward = fell_from(neck);
		side_score[0] -= 0.75f * fell_forward;
		side_score[1] += 0.75f * fell_forward;
		fell_aside = fell_to_side(neck);
		side_score[1] -= 0.75f * std::abs(fell_aside);
		side_score[2] += 1.5f * std::abs(fell_aside);
		if (std::abs(fell_aside) > 0.3)
			lying_side_sign = fell_aside > 0 ? 1 : -1;
		feet_direction = safe_normalized(horizontal(direction), wanted);
		support = went_down ? std::max(seat_height, lying_height * user_height) : 100;
		lying_since = in.time;
	}
	else if (was_lying and not will_lie)
	{
		if (current == posture::lying_side)
			facing = heading(in.head.orientation, facing);
		else
			facing = heading(in.head.orientation, current == posture::lying_back ? feet_direction : vec3(-feet_direction));
		chest_facing = facing;
		rose_at = in.time;
		if (current != posture::lying_back)
			reclined = 0;
	}
	if (detected == posture::all_fours)
	{
		const vec3 ahead = horizontal(neck - stood_at);
		if (was_lying)
			facing = -feet_direction;
		else if (current == posture::standing and ahead.norm() > 0.15f * user_height)
			facing = ahead.normalized();
		chest_facing = facing;
	}
	idle_time = 0;
	const auto behind = [](posture p) { return p == posture::lying_front or p == posture::all_fours; };
	const auto in_front = [](posture p) { return p == posture::chair or p == posture::floor; };
	sweep_requested = (behind(current) and in_front(detected)) or (in_front(current) and behind(detected));
	keep_knees = current == posture::lying_front and detected == posture::all_fours;
	if (not(will_lie and was_lying))
	{
		anchor_pending = true;
		anchor_known = will_lie and (current == posture::chair or current == posture::floor);
		realigned = hip_bent = 0;
		turning_lying = false;
	}

	if (was_lying and detected == posture::lying_back)
		fell_forward = std::min(fell_forward, -0.6f);
	else if (was_lying and detected == posture::lying_front)
		fell_forward = std::max(fell_forward, 0.6f);
	if (not(will_lie and was_lying))
	{
		if (not went_down)
			rotation_time = std::max(rotation_time, will_lie ? 0.25f : 0.2f);
		roll = 0;
	}
	else
		roll = std::remainder(roll + lying_angle(current) - lying_angle(detected), 2 * std::numbers::pi_v<float>);
	changed_at = in.time;
	seated_since = in.time;
	feet_settled = false;
	hip_rested_since = 0;

	if (will_lie or detected == posture::all_fours)
		feet_blend_requested = not went_down;
	else if (current == posture::lying_back and detected == seat_kind and seat_feet_known)
	{
		for (int side = 0; side < 2; ++side)
			steps[side] = {.current = seat_feet[side]};
	}
	else
		step_now = true;
	hip_push = vec3::Zero();
	contacts.fill({.inside = true, .pushing = false});
	if (detected == posture::standing)
	{
		stood_at = neck;
		stood_time = stood_up = in.time;
	}
	current = detected;
	candidate = detected;
}

body_solver::vec3 body_solver::fell_origin(const vec3 & neck) const
{
	const vec3 from = horizontal(anchor - neck);
	if (current == posture::standing or (from.norm() < 0.2f * user_height and last_time - stood_time < 10000 * ms and horizontal(stood_at - neck).norm() < 0.8f * user_height))
		return horizontal(stood_at);
	return horizontal(anchor);
}

float body_solver::fell_from(const vec3 & neck) const
{
	const vec3 from = fell_origin(neck) - horizontal(neck);
	if (from.norm() > 0.12f * user_height)
		return std::clamp(-from.normalized().dot(facing) * 1.4f, -1.f, 1.f);
	return current == posture::standing ? 0.f : -0.6f;
}

float body_solver::fell_to_side(const vec3 & neck) const
{
	const vec3 from = horizontal(neck) - fell_origin(neck);
	if (from.norm() < 0.12f * user_height)
		return 0;
	const float aside = -from.normalized().dot(right_of(facing));
	return std::copysign(smoothstep((std::abs(aside) - 0.55f) / 0.3f), aside);
}

body_solver::vec3 body_solver::lying_direction(const quat & head) const
{
	const vec3 crown = horizontal(head.toRotationMatrix().col(1));
	if (crown.norm() > 0.4)
		return -crown.normalized();
	switch (current)
	{
		case posture::lying_back:
			return heading(head, feet_direction);
		case posture::lying_front:
			return -heading(head, -feet_direction);
		default:
			return feet_direction;
	}
}

void body_solver::update_facing(const input & in, float dt, bool first)
{
	const vec3 look = heading(in.head.orientation, facing);
	vec3 target = look;
	if (in.joints)
	{
		const vec3 right = horizontal(in.joints->upper_leg[1] - in.joints->upper_leg[0]);
		const vec3 front = up.cross(right);
		if (right.norm() > 0.02 and front.normalized().dot(look) > -0.35)
			target = front.normalized();
	}
	const bool planted = not first and (current == posture::chair or current == posture::floor or dance.armed);
	if (planted)
	{
		std::optional<vec3> shoulders;
		if (in.joints)
		{
			const vec3 right = horizontal(in.joints->shoulder[1] - in.joints->shoulder[0]);
			if (right.norm() > 0.08)
				shoulders = up.cross(right).normalized();
		}
		else if (in.hands[0] and in.hands[1])
		{
			const vec3 across = horizontal(in.hands[1]->position - in.hands[0]->position);
			if (across.norm() > 0.1f * user_height)
				shoulders = up.cross(across).normalized();
		}
		const float head = std::abs(yaw_between(facing, look));
		const float body = shoulders ? std::abs(yaw_between(facing, *shoulders)) : 0;
		const bool together = shoulders and std::abs(yaw_between(*shoulders, look)) < 20 * deg;
		if (std::min(head, body) > 100 * deg)
			turned_for += 2.5f * dt;
		else if (together and std::min(head, body) > 62 * deg)
			turned_for += dt;
		else
			turned_for = std::max(0.f, turned_for - dt);
		const bool just_sat = in.time - seated_since < 3000 * ms;
		const float left = just_sat ? 8 * deg : 25 * deg;
		float agreed = 0;
		if (shoulders and not dance.armed and not in.feet[0] and not in.feet[1])
		{
			const float a = yaw_between(facing, look), b = yaw_between(facing, *shoulders);
			vec3 to_hands = shoulders.value();
			if (in.hands[0] and in.hands[1])
				to_hands = horizontal((in.hands[0]->position + in.hands[1]->position) / 2 - neck_position(in.head));
			const float d = to_hands.norm() > 0.08f * user_height ? yaw_between(facing, to_hands) : b;
			if (a * b > 0 and b * d > 0)
				agreed = std::copysign(std::min({std::abs(a), std::abs(b), std::abs(d) + 10 * deg}), b);
		}
		if (std::abs(agreed) > left + 14 * deg and std::abs(agreed) < 100 * deg)
			settled_turn += dt;
		else
			settled_turn = std::max(0.f, settled_turn - 2 * dt);
		if (settled_turn > (just_sat ? 0.7f : current == posture::chair ? 1e9f : 4.5f))
			settling_turn = true;
		if (std::abs(agreed) < left)
			settling_turn = false;
		if (settling_turn and not turning)
			target = Eigen::AngleAxisf(agreed - std::copysign(left * 0.9f, agreed), up) * facing;
		if (turned_for > (current == posture::chair ? 5.f : 3.f))
			turning = true;
		else if (settling_turn)
			;
		else if (not turning)
			target = facing;
		if (turning)
		{
			target = shoulders ? turn(look, *shoulders, 0.5) : look;
			if (std::abs(yaw_between(facing, target)) < 9 * deg)
			{
				turning = false;
				turned_for = 0;
			}
		}
	}
	const float look_yaw = yaw_between(facing, look);
	std::optional<float> body_yaw;
	if (not planted)
	{
		auto add = [&](const vec3 & across, float shortest) {
			if (across.norm() < shortest)
				return;
			const vec3 front = up.cross(across).normalized();
			if (front.dot(look) < -0.4)
				return;
			const float yaw = yaw_between(facing, front);
			if (not body_yaw)
				body_yaw = yaw;
			else if (*body_yaw * yaw < 0)
				body_yaw = 0;
			else if (std::abs(yaw) < std::abs(*body_yaw))
				body_yaw = yaw;
		};
		if (in.joints)
			add(horizontal(in.joints->shoulder[1] - in.joints->shoulder[0]), 0.08);
		if (in.hands[0] and in.hands[1] and not in.feet[0] and not in.feet[1])
			add(horizontal(in.hands[1]->position - in.hands[0]->position), 0.1f * user_height);
	}

	if (planted)
	{
		facing = turn(facing, target, smoothing(dt, turning or in.time - seated_since < 3000 * ms ? 0.4 : 0.9));
		turn_speed = 0;
	}
	else if (first)
		facing = target;
	else
	{
		const float walking = std::clamp((velocity.norm() - 0.5f) / 0.5f, 0.f, 1.f);
		const float needed = body_yaw ? std::min(std::abs(*body_yaw), std::abs(look_yaw) + 30 * deg) : std::abs(look_yaw) - 18 * deg;
		float wanted = body_yaw.value_or(look_yaw);
		if (std::abs(look_yaw) > 108 * deg)
		{
			looking_back += dt;
			if (looking_back > 0.35 and std::abs(wanted) < std::abs(look_yaw) - 45 * deg)
				wanted = look_yaw - std::copysign(45 * deg, look_yaw);
		}
		else
			looking_back = 0;
		if (needed > (42 - 16 * walking) * deg or looking_back > 0.35)
			turning = true;
		else if (turning and std::abs(wanted) < 5 * deg)
			turning = false;

		const float agreed = body_yaw and *body_yaw * look_yaw > 0 ? std::min(std::abs(*body_yaw), std::abs(look_yaw)) : 0;
		turned_for = agreed > 14 * deg ? turned_for + dt : 0;

		if (dt > 0)
		{
			const float strength = turning ? 10 : turned_for > 1.2 ? 3 : 0;
			if (strength > 0)
				turn_speed += (strength * strength * wanted - 2 * strength * turn_speed) * std::min(dt, 0.03f);
			else
				turn_speed *= 1 - smoothing(dt, 0.08);
			turn_speed = std::clamp(turn_speed, -9.f, 9.f);
			facing = (Eigen::AngleAxisf(turn_speed * dt, up) * facing).normalized();
		}
	}

	const float back = 1 - smoothstep((std::abs(yaw_between(facing, look)) / deg - 145) / 35);
	vec3 shoulders = turn(facing, look, 0.32f * back);
	if (body_yaw)
		shoulders = Eigen::AngleAxisf(std::clamp(0.75f * *body_yaw + 0.22f * back * yaw_between(facing, look), -65 * deg, 65 * deg), up) * facing;
	if (in.joints)
	{
		const vec3 right = horizontal(in.joints->shoulder[1] - in.joints->shoulder[0]);
		if (right.norm() > 0.08 and up.cross(right).normalized().dot(facing) > 0)
			shoulders = up.cross(right).normalized();
	}
	chest_facing = turn(chest_facing, shoulders, first ? 1 : smoothing(dt, 0.08));
}

body_solver::quat body_solver::chest_from_hands(const input & in, const vec3 & neck, float dt)
{
	quat target = quat::Identity();
	if (in.hands[0] and in.hands[1] and not in.feet[0] and not in.feet[1] and not is_lying(current) and current != posture::all_fours)
	{
		const vec3 right = right_of(facing);
		const float arm = (upper_arm_length + forearm_length) * user_height;
		std::array<float, 2> forward{}, raised{};
		float across = 0;
		for (int side = 0; side < 2; ++side)
		{
			const vec3 hand = in.hands[side]->position - neck;
			const float ahead = hand.dot(facing) / arm;
			forward[side] = std::clamp((ahead - 0.4f) / 0.6f, 0.f, 1.f) - std::clamp((-ahead - 0.15f) / 0.6f, 0.f, 1.f);
			raised[side] = smoothstep((hand.y() / user_height + 0.09f) / 0.32f);
			across += 0.5f * hand.dot(right) / arm;
		}
		const bool seen = in.joints.has_value();
		const float yaw = seen ? 0 : 24 * (forward[1] - forward[0]) - 16 * std::clamp(across * 1.3f, -1.f, 1.f);
		const float roll = 7 * (raised[1] - raised[0]);
		const float pitch = -7 * std::max(0.f, std::min(forward[0], forward[1])) + 5 * std::min(raised[0], raised[1]);
		target = Eigen::AngleAxisf(yaw * deg, vec3::UnitY()) * Eigen::AngleAxisf(roll * deg, vec3::UnitZ()) * Eigen::AngleAxisf(pitch * deg, vec3::UnitX());
	}
	chest_turn = chest_turn.slerp(dt > 0 ? smoothing(dt, 0.13) : 1, target).normalized();
	return chest_turn;
}

void body_solver::upright_torso(const input & in, const vec3 & neck, float dt, bool first)
{
	const float length = torso_length * user_height;
	const float lowest = lying_height * user_height;
	const vec3 right = right_of(facing);
	const vec3 flat = horizontal(neck);

	if (teleported)
	{
		slow_neck = flat;
		drift = vec3::Zero();
	}
	const vec3 fast = flat - slow_neck;
	slow_neck += fast * smoothing(dt, 0.55);
	drift += (fast / 0.55f - drift) * smoothing(dt, 0.45);

	{
		const bool more_aside = std::abs(fast.dot(right)) > std::abs(fast.dot(facing));
		const float value = more_aside ? fast.dot(right) : fast.dot(facing);
		swing.since += dt;
		if (value * swing.sign > 0)
			swing.peak = std::max(swing.peak, std::abs(value));
		else if (std::abs(value) > std::max(0.006f, 0.35f * swing.peak))
		{
			swing.half_cycles = swing.since > 0.12f and swing.since < 1.3f ? swing.half_cycles + 1 : 0;
			swing.sign = -swing.sign;
			swing.peak = std::abs(value);
			swing.since = 0;
		}
		if (swing.since > 1.3f or teleported)
			swing.half_cycles = 0;
		swinging += ((swing.half_cycles >= 2 ? 1 : 0) - swinging) * smoothing(dt, swing.half_cycles >= 2 ? 0.12 : 0.3);
	}
	const float drop = std::max(0.f, (eye_height - neck_below_eyes) - neck.y() / user_height);
	const float low = smoothstep((drop - 0.02f) / 0.09f);
	const float walking = std::max(smoothstep((drift.norm() - 0.18f) / 0.35f), smoothstep((fast.norm() - 0.08f) / 0.1f) * (1 - swinging) * (1 - low));

	const float settled = teleported ? 0 : smoothstep((in.time - stood_up) * 1e-9f / 1.2f - 0.4f);
	const vec3 center = flat + (stance_center(in.time) - flat) * settled;
	const vec3 away = flat - center;
	const float ahead = away.dot(facing), aside = away.dot(right);
	const float k_ahead = std::lerp(0.39f, 1.35f * smoothstep(ahead / (0.09f * user_height) + 0.5f), low);
	const float k_aside = std::lerp(0.39f, 0.95f, low);
	const float squat = 0.16f * user_height * smoothstep(drop / 0.38f) * (1 - smoothstep(ahead / (0.16f * user_height))) * (1 - smoothstep(-ahead / (0.07f * user_height)));
	const float downwards = std::max(0.f, -vertical_speed) / (pace.norm() + 0.03f);
	strides = dance.armed or dance.stance > 0 ? 0 : (1 - swinging) * (1 - low) * settled * (1 - smoothstep((downwards - 0.35f) / 0.35f)) * smoothstep((pace.norm() - 0.15f) / 0.2f);
	if (strides < 0.03f)
		strides = 0;
	const float whole = std::max(walking, strides);
	vec3 target_lean = -(facing * ahead * k_ahead + right * aside * k_aside) * (1 - 0.8f * whole) - facing * squat;

	hip_stays_ahead = k_ahead * (1 - 0.8f * whole);
	hip_stays_aside = k_aside * (1 - 0.8f * whole);

	const vec3 bent = facing * ahead * (1 - 0.7f * k_ahead) + right * aside * (1 - 0.7f * k_aside);
	balance = center + away + (bent - away) * low;

	gait += (strides * std::min(1.f, pace.norm() / 0.6f) - gait) * smoothing(dt, 0.15);
	if (gait < 0.003f)
		gait = 0;
	{
		const vec3 change = (pace - slow_pace) * (0.09f * strides);
		target_lean -= limit(change, 0.028f * user_height) + facing * (0.03f * strides * std::clamp(pace.dot(facing), 0.f, 1.2f));
	}

	float stiffness = std::lerp(9.f, 20.f, settled);
	if (in.joints and in.joints->reliable)
	{
		const vec3 hips = horizontal(in.joints->hips - in.joints->neck);
		const float sure = smoothstep((hips.norm() - 0.03f) / 0.09f);
		target_lean += (limit(hips, 0.9f * length) - target_lean) * 0.6f * sure;
	}
	target_lean = limit(target_lean, 0.93f * length);

	const float available = std::max(0.f, neck.y() - lowest);
	if (available < length)
	{
		const float needed = std::sqrt(length * length - available * available);
		const vec3 to_feet = horizontal(stood_at - neck);
		const vec3 side = to_feet.norm() > 0.05f * user_height ? vec3(to_feet.normalized()) : lean.value.norm() > 0.04 ? vec3(lean.value.normalized()) : vec3(-facing);
		if (target_lean.norm() < needed)
			target_lean = side * needed;
		stiffness = 10;
	}

	if (first)
		lean = {target_lean, vec3::Zero()};
	else
		lean.update(target_lean, dt, stiffness);
	lean.value = limit(horizontal(lean.value), length);

	const float size = 0.048f * user_height * std::sqrt(std::max(0.f, in.hip_motion));
	const float rhythm = std::max(swinging, 0.4f * (1 - smoothstep((fast.norm() - 0.02f) / 0.03f)));
	const float free = (1 - walking) * std::max(1 - low, dance.stance) * rhythm;
	const float undo = in.hip_motion > 0 ? swinging * (1 - walking) : 0;
	const vec3 wanted{
	        -soft_limit(2.3f * in.hip_motion * fast.dot(right), 0.012, size) * free - (1 - std::min(k_aside, 1.f)) * undo * std::clamp(fast.dot(right), -size, size),
	        0,
	        (soft_limit(1.3f * in.hip_motion * fast.dot(facing), 0.012, 0.7f * size) * free + (1 - std::min(k_ahead, 1.f)) * undo * std::clamp(fast.dot(facing), -size, size)) * (1 - dance.stance),
	};
	const vec3 before = sway;
	sway += (wanted - sway) * (first ? 1 : smoothing(dt, 0.07));
	if (dt > 0 and size > 0)
		sway_speed += (std::clamp((sway.x() - before.x()) / dt / (6 * size), -1.f, 1.f) - sway_speed) * smoothing(dt, 0.08);

	const vec3 total = limit(lean.value + right * sway.x() - facing * sway.z(), length);
	float target_height = std::max(lowest, neck.y() - std::sqrt(std::max(0.f, length * length - total.squaredNorm())));

	const float highest = (eye_height - neck_below_eyes - torso_length + 0.012f) * user_height;
	const float normal = (eye_height - neck_below_eyes) * user_height;
	jump = std::max(0.f, neck.y() - normal - 0.1f);
	if (leap.level == 0 or teleported)
	{
		leap.level = normal;
		leap.in_air = false;
	}
	const float rising = quick_velocity.y();
	if (not leap.in_air)
	{
		if (std::abs(rising) < 0.12f and std::abs(neck.y() - normal) < 0.06f * user_height)
			leap.level += (neck.y() - leap.level) * smoothing(dt, 0.8);
		if (neck.y() > leap.level + 0.015f and rising > 0.9f and not calibration_pose and not dance.armed)
		{
			leap.in_air = true;
			leap.since = in.time;
		}
	}
	else if ((neck.y() < leap.level + 0.01f and rising < 0) or in.time - leap.since > 1300 * ms)
		leap.in_air = false;
	if (leap.in_air)
		jump = std::max(jump, neck.y() - leap.level);
	{
		const float high = leap.in_air ? jump : 0;
		const float tuck = smoothstep((high - 0.05f) / 0.2f);
		leap.tuck += (tuck - leap.tuck) * smoothing(dt, 0.05);
		const float on_toes = std::asin(std::min(high / (0.11f * user_height), 0.62f));
		leap.toes += (on_toes * (1 - 0.35f * leap.tuck) - leap.toes) * smoothing(dt, leap.in_air ? 0.025 : 0.05);
	}
	target_height = std::min(target_height, highest + jump);
	if (first)
		hip_height = {std::max(lowest, neck.y() - length), 0};
	else
		hip_height.update(target_height, dt, 45);
	last_upright_hip = horizontal(neck + lean.value);
}

void body_solver::watch_dance(const input & in, const vec3 & neck, float dt)
{
	const float drop = (eye_height - neck_below_eyes) - neck.y() / user_height;
	const bool possible = in.dance and current == posture::standing and not calibration_pose and not in.feet[0] and not in.feet[1] and drift.norm() < 0.45;
	const std::array<float, 2> raw{neck.y(), horizontal(neck).dot(facing)};
	if (teleported or not possible)
	{
		dance.slow = raw;
		dance.fast = {};
		dance.power = {};
		dance.half_cycles = 0;
	}
	if (not possible)
	{
		dance.armed = false;
		dance.hands = 0;
	}

	int near = 0;
	for (int side = 0; possible and side < 2; ++side)
	{
		if (not in.hands[side])
			continue;
		float distance = 1;
		for (int leg = 0; leg < 2; ++leg)
		{
			const vec3 root = leg_root(last_result[hip], leg), knee = last_result[left_knee + leg].position;
			const vec3 hand = in.hands[side]->position, axis = knee - root;
			const float along = std::clamp((hand - root).dot(axis) / std::max(axis.squaredNorm(), 1e-4f), 0.3f, 1.1f);
			distance = std::min(distance, (hand - root - along * axis).norm());
		}
		near += distance < (dance.armed ? 0.18f : 0.145f) * user_height;
	}
	const float ahead = horizontal(neck - balance).dot(facing) / user_height;
	const bool bent = drop > (dance.armed ? 0.025f : 0.045f) or (ahead > 0.09f and drop > 0.02f);
	const bool hands_on = bent and (near == 2 or (near == 1 and drop > 0.1f));
	dance.hands = hands_on ? dance.hands + dt : 0;

	for (int i = 0; i < 2; ++i)
	{
		dance.slow[i] += (raw[i] - dance.slow[i]) * smoothing(dt, 0.22);
		const float before = dance.fast[i];
		dance.fast[i] += (raw[i] - dance.slow[i] - dance.fast[i]) * smoothing(dt, 0.02);
		if (dt > 0)
			dance.speed[i] += ((dance.fast[i] - before) / dt - dance.speed[i]) * smoothing(dt, 0.02);
		dance.power[i] += (dance.fast[i] * dance.fast[i] - dance.power[i]) * smoothing(dt, 0.3);
	}
	if (dance.power[1 - dance.axis] > 2 * dance.power[dance.axis])
		dance.axis = 1 - dance.axis;
	const float value = dance.fast[dance.axis], strength = std::sqrt(dance.power[dance.axis]);
	dance.since += dt;
	if (strength > 0.0035f and value * dance.sign < -0.4f * strength)
	{
		dance.sign = -dance.sign;
		const bool similar = dance.period == 0 or (dance.since > 0.5f * dance.period and dance.since < 2 * dance.period);
		dance.half_cycles = dance.since > 0.08f and dance.since < 0.6f and similar ? dance.half_cycles + 1 : 0;
		dance.period = dance.since < 0.6f ? dance.since : 0;
		dance.since = 0;
	}
	if (dance.since > 0.6f)
		dance.half_cycles = 0;
	const bool rhythm = dance.half_cycles >= 2;
	const bool still_standing = in.time - stood_up > 800 * ms and not sitting_down(in) and std::abs(vertical_speed) < 0.45f;

	const bool sure = near == 2 or (dance.last and in.time - dance.last < 6000 * ms);
	if (not dance.armed and dance.hands > (sure ? 0.15f : 0.35f) and dance.half_cycles >= (sure ? 2 : 4) and strength > (sure ? 0.0055f : 0.0045f) and still_standing and drift.norm() < 0.3)
	{
		dance.armed = step_now = true;
		dance.quiet = 0;
		dance.deep = drop > 0.27f;
	}
	if (dance.armed)
	{
		dance.quiet = bent and rhythm ? 0 : dance.quiet + (not bent ? 4 * dt : hands_on ? 0.7f * dt : dt);
		if (dance.quiet > 1.6f or (dance.quiet > 0.3f and sitting_down(in)))
		{
			dance.armed = false;
			dance.last = in.time;
			step_now = true;
		}
		else if (dance.deep ? drop < 0.21f : drop > 0.27f)
		{
			dance.deep = not dance.deep;
			step_now = true;
		}
	}
	dance.stance += ((dance.armed ? 1 : 0) - dance.stance) * smoothing(dt, 0.22);
	dance.amount += ((dance.armed and rhythm ? 1 : 0) - dance.amount) * smoothing(dt, dance.armed and rhythm ? 0.14 : 0.2);
	const float ahead_of_time = 0.09f;
	const float wanted = std::clamp((value + dance.speed[dance.axis] * ahead_of_time) / std::max(1.9f * strength, 0.003f), -1.f, 1.f);
	dance.thrust += (wanted * dance.amount - dance.thrust) * smoothing(dt, 0.02);
}

void body_solver::seated_torso(const input & in, const vec3 & neck, float dt, bool first)
{
	const float length = torso_length * user_height;
	const bool on_floor = current == posture::floor;
	const float lowest = (on_floor ? floor_height : 0.15f) * user_height;
	const float highest = (on_floor ? 0.22f : 0.38f) * user_height;
	sway *= 1 - smoothing(dt, 0.15);
	sway_speed = 0;
	drift = vec3::Zero();
	slow_neck = horizontal(neck);

	if (anchor_pending)
	{
		anchor_pending = false;
		anchor = horizontal(neck) + limit(horizontal(lean.value), 0.25f * length);
		seat_height = std::clamp(neck.y() - length, lowest, highest);
		if (not on_floor and known_seat > 0 and std::abs(known_seat - seat_height) < 0.09f * user_height)
			seat_height = known_seat;
		upright_seat = seat_height;
		if (first)
			lean = {vec3::Zero(), vec3::Zero()};
	}
	if (forced == current and (neck.y() - length > highest + 0.03f * user_height or (vertical_speed < -0.1f and in.time - seated_since < 100 * ms)))
	{
		seated_since = in.time;
		anchor_pending = true;
	}
	const float reach = (on_floor ? 0.85f : 0.95f) * length;
	vec3 offset = horizontal(anchor - neck);
	if (offset.norm() > reach)
	{
		const vec3 pulled = limit(offset, reach);
		anchor += pulled - offset;
		offset = pulled;
	}

	const float in_front = offset.dot(facing);
	if (in.time - seated_since < 900 * ms)
		reclining = false;
	else if (moved_back(neck, 600 * ms) > 0.05f * user_height)
		reclining = true;
	else if (in_front < -0.05f * user_height and in.time - steady_since > 1500 * ms)
		reclining = false;

	const bool arriving = in.time - seated_since < (on_floor ? 5000 : 3000) * ms;
	const float ahead = offset.dot(facing), aside = offset.dot(right_of(facing));
	const float upright = std::min(1.f, (neck.y() - upright_seat) / length), leaning = length * std::sqrt(1 - upright * upright);
	const float most_back = on_floor ? 0.045f * user_height : std::clamp(leaning + 0.02f * user_height, 0.06f * user_height, arriving ? 0.1f * user_height : 0.3f * user_height);
	const float most_ahead = (on_floor ? (not reclining and (arriving or in.time - steady_since > 2000 * ms) ? 0.075f : 0.3f) : arriving and not reclining ? 0.075f : 0.2f) * user_height;
	const float most_aside = (on_floor or arriving ? 0.06f : 0.14f) * user_height;
	const float in_line = 1 - smoothstep((std::abs(yaw_between(facing, heading(in.head.orientation, facing))) / deg - 35) / 40);
	const vec3 wanted = facing * std::clamp(ahead, -most_back, most_ahead) + right_of(facing) * std::clamp(aside, -most_aside, most_aside);
	const float error = (wanted - offset).norm() / user_height;
	away_from_seat = error > 0.03f ? away_from_seat + dt : error < 0.004f ? 0 : away_from_seat;
	if (arriving ? in.time - steady_since > 700 * ms : away_from_seat > (on_floor ? 4.5f : 7.f) and in.time - steady_since > 400 * ms)
	{
		const vec3 slide = (wanted - offset) * smoothing(dt, arriving ? 0.35 : on_floor ? 0.8 : 1.2) * in_line;
		anchor += slide;
		offset += slide;
	}

	const float on_heels = on_floor ? std::clamp(neck.y() - 0.88f * length, 0.85f * floor_seat() * user_height, floor_seat() * user_height) : 0.f, seat = std::max(seat_height, on_heels);
	const float tall = neck.y() - seat, shortest = (on_heels > floor_height * user_height ? 0.79f : on_floor ? 0.77f : 0.66f) * length;
	if (const float needed = std::sqrt(std::max(0.f, shortest * shortest - tall * tall)); offset.norm() < needed and not (reclining and in_front < 0))
	{
		const vec3 back = reclining ? facing : vec3(-facing);
		const vec3 direction = safe_normalized(offset.norm() > 0.03f * user_height ? vec3(offset.normalized() + 0.5f * back) : back, back);
		const vec3 slide = direction * (std::min(needed, 0.6f * length) - offset.norm()) * smoothing(dt, 0.35) * in_line;
		anchor += slide;
		offset += slide;
	}

	float leaned = offset.norm();
	if (on_floor and tall < length)
	{
		if (const float most = std::sqrt(length * length - std::max(0.f, tall) * std::max(0.f, tall)); leaned > most)
		{
			const vec3 slide = offset * ((most / leaned - 1) * smoothing(dt, 0.12));
			anchor += slide;
			offset += slide;
			leaned = most;
		}
	}

	const float ideal = neck.y() - std::sqrt(std::max(0.f, length * length - leaned * leaned));
	const bool settling = in.time - seated_since < 2500 * ms;
	const float slack = (settling ? 0.035f : 0.1f) * user_height;
	if (ideal > seat_height)
		seat_height += (ideal - seat_height) * smoothing(dt, settling ? 0.6 : 1.2);
	else if (ideal < seat_height - slack)
		seat_height += (ideal + slack - seat_height) * smoothing(dt, settling ? 0.5 : 4) * (1 - smoothstep((offset.norm() / length - 0.35f) / 0.3f));
	seat_height = std::clamp(seat_height, lowest, highest);
	if (not on_floor and not settling and ideal < seat_height + 0.03f * user_height)
		known_seat = seat_height;
	if (offset.norm() < 0.07f * user_height)
		upright_seat = seat_height;
	anchor.y() = std::max(seat, ideal);

	if (first)
	{
		lean.value = offset;
		hip_height = {anchor.y(), 0};
	}
	lean.update(offset, dt, 16);
	hip_height.update(anchor.y(), dt, anchor.y() > seat + 0.02f * user_height ? 45 : 20);
	last_upright_hip = horizontal(anchor);
}

void body_solver::lying_torso(const input & in, const vec3 & neck, float dt, bool first)
{
	const auto head = in.head.orientation.toRotationMatrix();
	const float length = torso_length * user_height;
	const float lowest = lying_height * user_height;
	sway = drift = vec3::Zero();
	sway_speed = 0;
	slow_neck = horizontal(neck);

	float raised = 0.04;
	if (current == posture::lying_back)
		raised = std::lerp(0.03f, 0.19f, smoothstep((head(1, 1) - 0.35f) / 0.6f));
	else if (current == posture::lying_front)
		raised = std::lerp(0.03f, 0.16f, smoothstep((-head(1, 2) + 0.75f) / 0.5f));
	else if (current == posture::lying_side)
		raised = std::lerp(0.04f, 0.2f, smoothstep((head(1, 1) - 0.35f) / 0.45f));
	const float surface = std::max(lowest, neck.y() - raised * user_height);
	if (surface < support)
		support = surface;
	else if (not anchor_known or in.time - lying_since > 1500 * ms)
		support += (surface - support) * smoothing(dt, 6);

	const float height = neck.y() - support;
	const float reach = std::sqrt(std::max(0.25f * length * length, length * length - height * height));

	if (anchor_pending)
	{
		anchor_pending = false;
		misaligned = 0;
		const vec3 towards = horizontal(anchor - neck);
		if (anchor_known and towards.norm() > 0.3f * length and towards.normalized().dot(feet_direction) > 0.3)
			feet_direction = towards.normalized();
		else
			anchor = horizontal(neck) + feet_direction * 0.97f * reach;
	}
	else if (const vec3 towards = horizontal(anchor - neck); towards.norm() > 0.3f * length)
		feet_direction = towards.normalized();

	const vec3 crown = horizontal(head.col(1));
	const vec3 wanted = Eigen::AngleAxisf(realigned, up) * lying_direction(in.head.orientation);
	const float error = yaw_between(feet_direction, wanted);
	if (std::abs(error) > 42 * deg and crown.norm() > 0.4)
		misaligned += dt * (in.time - lying_since > 2500 * ms or std::abs(error) < 60 * deg ? 0.1f : std::abs(error) < 80 * deg ? 0.3f : 1.f);
	else if (not turning_lying)
		misaligned = 0;
	if (misaligned > 0.5)
		turning_lying = true;
	if (std::abs(error) < 12 * deg or crown.norm() < 0.3)
	{
		turning_lying = false;
		misaligned = 0;
	}
	if (turning_lying)
	{
		const float most = 160 * deg * dt;
		feet_direction = safe_normalized(horizontal(Eigen::AngleAxisf(std::clamp(error * smoothing(dt, 0.27), -most, most), up) * feet_direction), feet_direction);
	}

	float distance = std::min(horizontal(anchor - neck).norm(), reach);
	if (const float shortest = 0.92f * reach; distance < shortest)
		distance += (shortest - distance) * smoothing(dt, 0.4);
	if (const float straight = 0.975f * reach; distance < straight)
		distance += (straight - distance) * smoothing(dt, 2.5);
	anchor = horizontal(neck) + feet_direction * distance;
	anchor.y() = support;

	if (first)
	{
		lean = {feet_direction * distance, vec3::Zero()};
		hip_height = {support, 0};
	}
	const float arrived = anchor_known ? 1 : smoothstep((in.time - lying_since) * 1e-9f / 1.2f);
	lean.update(feet_direction * distance, dt, std::lerp(7.f, 16.f, arrived));
	hip_height.update(support, dt, std::lerp(7.f, 14.f, arrived));

	float wanted_roll = 0;
	if (const auto turned = head_turn(in.head.orientation); turned and std::abs(*turned) < 130 * deg)
	{
		const float angle = std::abs(*turned);
		const float neck_only = std::min(0.4f * std::max(0.f, angle - 25 * deg), 20 * deg), whole = std::min(1.15f * std::max(0.f, angle - 14 * deg), 84 * deg);
		wanted_roll = std::copysign(std::lerp(neck_only, whole, rolling), *turned);
	}
	roll += (wanted_roll - roll) * (first ? 1 : smoothing(dt, 0.05));
}

void body_solver::crawling_torso(const input & in, const vec3 & neck, float dt, bool first)
{
	const float length = torso_length * user_height, unit = leg_length * user_height, knee_height = 0.034f * user_height;
	sway = drift = vec3::Zero();
	sway_speed = 0;
	slow_neck = horizontal(neck);

	const auto & p = poses.get(current);
	auto knee = [&](int side) -> vec3 { return p.feet[side].knee.value_or(vec3(side == 0 ? -0.1f : 0.1f, -0.48f, 0)) * unit; };
	const float rest = (knee(0).z() + knee(1).z()) / 2, rest_height = p.hip_height * user_height;
	const float radius = std::hypot(rest, rest_height - knee_height);
	const float drop = std::clamp(neck.y() - rest_height, -0.97f * length, 0.97f * length);
	const float distance = std::sqrt(length * length - drop * drop);
	auto place = [&](int side, const vec3 & towards) {
		return vec3(horizontal(neck) - towards * (distance + rest) + right_of(towards) * knee(side).x() + towards * (rest - knee(side).z()));
	};

	if (anchor_pending)
	{
		anchor_pending = crawling = false;
		knees_since = in.time;
		rocking = {.origin = horizontal(neck)};
		for (int side = 0; side < 2; ++side)
		{
			knees[side] = {.current = place(side, facing), .facing = facing};
			if (keep_knees and not first)
			{
				knees[side].current = horizontal(last_result[left_knee + side].position);
				crawling = true;
			}
		}
		keep_knees = false;
	}
	auto center = [&] { return vec3((knees[0].current + knees[1].current) / 2); };
	auto drag = [&](const vec3 & movement) {
		for (auto & i: knees)
		{
			i.current += movement;
			i.from += movement;
		}
	};
	const vec3 knees_facing = safe_normalized(knees[0].facing + knees[1].facing, facing);
	const vec3 towards = safe_normalized(horizontal(neck - center()) - knees_facing * (rest - 0.12f * user_height), knees_facing);

	const float up_to_neck = neck.y() - knee_height, longest = 0.995f * (radius + length);
	const float farthest = std::sqrt(std::max(0.f, longest * longest - up_to_neck * up_to_neck));
	const float at_rest = distance + rest;
	const float room = 0.95f * radius + rest;
	float ahead = (neck - center()).dot(towards);
	if (const float allowed = std::clamp(ahead, std::min(at_rest - room, farthest), farthest); allowed != ahead)
	{
		drag(towards * (ahead - allowed));
		ahead = allowed;
	}
	float middle = 0;
	bool is_rocking = false;
	{
		const float s = (neck - rocking.origin).dot(towards), turn = 0.028f * user_height, room = 0.07f * user_height;
		if (rocking.direction == 0)
			rocking.direction = s >= 0 ? 1 : -1;
		if ((s - rocking.extreme) * rocking.direction > 0)
			rocking.extreme = s;
		else if ((rocking.extreme - s) * rocking.direction > turn)
		{
			rocking.turned_at = {rocking.extreme, rocking.turned_at[0]};
			rocking.turned = {in.time, rocking.turned[0]};
			rocking.direction *= -1;
			rocking.extreme = s;
		}
		const auto [lowest, highest] = std::minmax(rocking.turned_at[0], rocking.turned_at[1]);
		is_rocking = rocking.turned[1] and in.time - rocking.turned[1] < 3000 * ms and s > lowest - room and s < highest + room;
		rocking.active = is_rocking;
		if (is_rocking)
		{
			middle = (lowest + highest) / 2 - s;
			crawling = crawling and (knees[0].start or knees[1].start);
		}
	}
	if (not crawling and dt > 0)
	{
		if (forced == current and (neck.y() > 0.6f * user_height or (vertical_speed < -0.1f and in.time - knees_since < 100 * ms)))
			knees_since = in.time;
		const float arrived = smoothstep((in.time - knees_since) * 1e-9f / 1.6f - 0.25f);
		const float moved = ahead - at_rest + middle, margin = (is_rocking ? 0.015f : 0.055f) * user_height * arrived;
		const float excess = moved - std::clamp(moved, -std::min(margin, room), margin);
		const float fastest = std::lerp(0.8f, 0.22f, arrived) * dt;
		float follow = std::clamp(excess * smoothing(dt, std::lerp(0.25f, 0.9f, arrived)), -fastest, fastest);
		if (follow > 0 and forced != current and (vertical_speed < -0.1f or neck.y() < 0.3f * user_height))
			follow = 0;
		drag(towards * follow);
		ahead -= follow;
	}

	if (neck.y() > 0.26f * user_height)
		chest_low_since = in.time;

	const float to_neck = std::max(std::hypot(ahead, up_to_neck), 1e-3f);
	const float along = std::clamp((radius * radius - length * length + to_neck * to_neck) / (2 * to_neck), -radius, radius);
	const float away = std::sqrt(std::max(0.f, radius * radius - along * along));
	const float hip_ahead = (ahead * along - up_to_neck * away) / to_neck;
	const float height = std::max(knee_height + (up_to_neck * along + ahead * away) / to_neck, 0.12f * user_height);

	const bool low = neck.y() < 0.26f * user_height or (forced != current and vertical_speed < -0.1f);
	const float yaw = std::abs(yaw_between(knees_facing, towards));
	const float from_heels = std::max(0.f, -rest - 0.07f * user_height);
	if (yaw > 35 * deg or (not is_rocking and (ahead - at_rest > (low ? 0.24f : 0.13f) * user_height + from_heels or ahead - at_rest < -0.2f * user_height)))
		crawling = true;
	const float moved = ahead - at_rest, speed = horizontal(velocity).dot(towards);
	const float enough = 0.115f * user_height + (moved > 0 ? from_heels : 0.f);
	if (not low and not is_rocking and std::abs(moved) > enough and moved * speed > 0 and std::abs(speed) > 0.2f and std::abs(speed) < 0.75f)
		crawling = true;
	const vec3 lead = limit(horizontal(velocity) * 0.25f, 0.15f * user_height);
	if (crawling and knees[0].start == 0 and knees[1].start == 0)
	{
		std::array<float, 2> far;
		for (int side = 0; side < 2; ++side)
			far[side] = (place(side, towards) + lead - knees[side].current).norm() + 0.2f * user_height * std::abs(yaw_between(knees[side].facing, towards));
		const int side = far[0] > far[1] ? 0 : 1;
		if (far[side] < 0.035f * user_height)
			crawling = false;
		else
		{
			knees[side].start = in.time;
			knees[side].from = knees[side].current;
			knees[side].from_facing = knees[side].facing;
			knees[side].duration = std::lerp(0.36f, 0.2f, smoothstep((far[side] / user_height - 0.12f) / 0.12f));
		}
	}
	for (int side = 0; side < 2; ++side)
	{
		auto & i = knees[side];
		if (i.start == 0)
			continue;
		const float t = std::min(1.f, (in.time - i.start) * 1e-9f / i.duration), s = smoothstep(t);
		i.current = i.from + (place(side, towards) + lead - i.from) * s;
		i.current.y() = 0.02f * user_height * std::sin(std::numbers::pi_v<float> * t);
		i.facing = safe_normalized(i.from_facing + (towards - i.from_facing) * s, towards);
		if (t >= 1)
		{
			i.current.y() = 0;
			i.start = 0;
		}
	}

	facing = first ? towards : safe_normalized(facing + (towards - facing) * smoothing(dt, 0.12), towards);
	chest_facing = facing;
	anchor = horizontal(neck) + towards * (hip_ahead - ahead);
	anchor.y() = height;

	const vec3 offset = horizontal(anchor - neck);
	if (first)
	{
		lean = {offset, vec3::Zero()};
		hip_height = {height, 0};
	}
	const float arrived = smoothstep((in.time - changed_at) * 1e-9f / 1.f);
	lean.update(offset, dt, std::lerp(6.f, 18.f, arrived));
	hip_height.update(height, dt, std::lerp(6.f, 16.f, arrived));

	const float thigh = 0.99f * thigh_length * user_height, down = hip_height.value - 0.012f * user_height - knee_height;
	const float reach = std::sqrt(std::max(0.0001f, thigh * thigh - down * down));
	for (int side = 0; side < 2; ++side)
	{
		const vec3 root = horizontal(neck + lean.value) + right_of(facing) * ((side == 0 ? -1.f : 1.f) * hip_half_width * user_height);
		const vec3 out_of = horizontal(knees[side].current - root);
		if (out_of.norm() > reach)
		{
			const vec3 slide = out_of * (reach / out_of.norm() - 1);
			knees[side].current += slide;
			knees[side].from += slide * 0.5f;
		}
	}
}

void body_solver::calm_down(const input & in, const vec3 & neck, float dt, bool first, vec3 & hip_position)
{
	const float wanted = dance.armed ? 0.f : std::clamp(in.body_smoothing, 0.f, 1.f);
	body_smoothing += (wanted - body_smoothing) * (first ? 1 : smoothing(dt, 0.15));
	if (std::abs(wanted - body_smoothing) < 1e-3f)
		body_smoothing = wanted;
	const vec3 target = hip_position;
	if (first or teleported or dt <= 0 or body_smoothing <= 0)
		calm_hip = {target, target};
	else
	{
		if (current == posture::standing)
		{
			for (auto & i: calm_hip)
				i += horizontal(target - last_hip_target);
		}
		const float amount = smoothing(dt, 0.13f * body_smoothing);
		calm_hip[0] += (target - calm_hip[0]) * amount;
		calm_hip[1] += (calm_hip[0] - calm_hip[1]) * amount;
		const float length = torso_length * user_height, straight = (target - neck).norm();
		const vec3 back = calm_hip[1] - neck;
		hip_position = neck + safe_normalized(back, -up) * std::clamp(back.norm(), std::min(straight, 0.8f * length), std::max(straight, length));
		hip_position.y() = std::max(hip_position.y(), std::min(target.y(), calm_hip[1].y()));
	}
	last_hip_target = target;
}

void body_solver::update_torso(const input & in, float dt, std::array<pose, joint_count> & out)
{
	const float length = torso_length * user_height;
	const vec3 neck = neck_position(in.head);
	const bool lying = is_lying(current), standing = current == posture::standing, crawling = current == posture::all_fours;
	const bool first = not has_torso;

	vec3 moved = horizontal(neck - last_neck);
	last_neck = neck;
	teleported = first or moved.norm() > 0.5;
	jump = 0;
	if (not standing)
	{
		leap.in_air = false;
		leap.tuck = leap.toes = 0;
	}
	if (teleported)
	{
		if (not first)
			anchor += moved;
		moved = vec3::Zero();
	}
	if (first)
	{
		lean = {vec3::Zero(), vec3::Zero()};
		velocity = vec3::Zero();
	}
	if (dt > 0)
		velocity += (moved / dt - velocity) * smoothing(dt, 0.12);
	if (first or not standing)
	{
		pace = slow_pace = vec3::Zero();
		strides = gait = 0;
	}
	else if (dt > 0)
	{
		pace += (moved / dt - pace) * smoothing(dt, 0.05);
		slow_pace += (pace - slow_pace) * smoothing(dt, 0.25);
	}

	if (not lying and not crawling)
		update_facing(in, dt, first);

	if (standing)
	{
		const vec3 right = right_of(facing);
		const float left_seat = stood_up ? smoothstep((in.time - stood_up) * 1e-9f / 0.35f) : 1.f;
		moved = facing * moved.dot(facing) * std::lerp(1.f, hip_stays_ahead, left_seat) + right * moved.dot(right) * std::lerp(1.f, hip_stays_aside, left_seat);
	}
	lean.value = limit(lean.value - moved, length);
	if (lying)
		lying_torso(in, neck, dt, first);
	else if (standing)
	{
		watch_dance(in, neck, dt);
		upright_torso(in, neck, dt, first);
	}
	else if (crawling)
		crawling_torso(in, neck, dt, first);
	else
		seated_torso(in, neck, dt, first);
	lean.value = limit(horizontal(lean.value), length);

	const vec3 swayed = right_of(facing) * sway.x() - facing * sway.z();
	vec3 hip_position = horizontal(neck + lean.value + swayed);
	hip_position.y() = hip_height.value;
	const float thrust = standing ? dance.thrust * std::clamp(std::sqrt(in.hip_motion / 1.5f), 0.6f, 1.4f) : 0;
	hip_position += (-facing * 0.034f + up * 0.012f) * user_height * thrust;
	float hip_turn = 0;
	if (standing and gait > 0)
	{
		float weight = 0;
		for (int side = 0; side < 2; ++side)
		{
			if (const auto & foot = steps[side]; foot.duration)
			{
				const float t = std::sin(std::numbers::pi_v<float> * std::clamp(float(in.time - foot.start) / foot.duration, 0.f, 1.f));
				weight += (side == 0 ? 1 : -1) * t * t;
			}
		}
		hip_position += right_of(facing) * (0.009f * user_height * weight * gait);
		const float ahead = (steps[1].current.position - steps[0].current.position).dot(facing);
		hip_turn = 9 * deg * gait * std::clamp(ahead / (0.2f * user_height), -1.f, 1.f);
	}
	calm_down(in, neck, dt, first, hip_position);
	const vec3 spine = safe_normalized(neck - hip_position, up);
	const quat from_hands = chest_from_hands(in, neck, dt);

	const float back_length = (neck - hip_position).norm();
	float rounded = 0;
	if (current == posture::chair or current == posture::floor)
	{
		const float missing = std::clamp((1 - back_length / length - 0.015f) / 0.24f, 0.f, 1.f);
		rounded = 48 * deg * missing * (2 - missing) * (1 - reclined);
	}
	round_back = first or standing ? rounded : round_back + (rounded - round_back) * smoothing(dt, 0.1);

	quat hip_target, chest_target;
	float time_constant = standing ? 0.04 : 0.08;
	if (lying)
	{
		vec3 front = up;
		if (current == posture::lying_front)
			front = -up;
		else if (current == posture::lying_side)
			front = (-feet_direction).cross(lying_side_sign > 0 ? up : vec3(-up));
		hip_target = basis(spine, Eigen::AngleAxisf(std::lerp(0.4f, 1.f, rolling) * roll, -feet_direction) * front);
		chest_target = basis(spine, Eigen::AngleAxisf(roll, -feet_direction) * front);
		time_constant = 0.08;
	}
	else if (crawling)
	{
		const quat tilt = quat::FromTwoVectors(up, spine);
		hip_target = chest_target = basis(spine, tilt * facing);
	}
	else
	{
		const bool back = not standing and lean.value.dot(facing) > 0;
		const float leaning = std::max(smoothstep(lean.value.norm() / (back ? 0.65f * length : length)), standing ? 0.f : reclined);
		const vec3 hip_axis = safe_normalized(up + (spine - up) * std::max(0.5f, leaning), up);
		const vec3 hip_facing = standing ? turn(facing, chest_facing, 0.35) : facing;
		hip_target = basis(hip_axis, quat::FromTwoVectors(up, hip_axis) * hip_facing);
		chest_target = basis(spine, quat::FromTwoVectors(up, spine) * chest_facing) * from_hands;
		if (round_back > 0)
		{
			hip_target = hip_target * quat(Eigen::AngleAxisf(0.75f * round_back, vec3::UnitX()));
			chest_target = chest_target * quat(Eigen::AngleAxisf(-0.15f * round_back, vec3::UnitX()));
		}
		if (hip_turn != 0)
		{
			hip_target = hip_target * quat(Eigen::AngleAxisf(hip_turn, vec3::UnitY()));
			chest_target = chest_target * quat(Eigen::AngleAxisf(-0.5f * hip_turn, vec3::UnitY()));
		}
		const float size = 0.048f * user_height;
		const float roll = 10 * deg * std::clamp(sway.x() / size, -1.4f, 1.4f), yaw = 7 * deg * sway_speed;
		hip_target = hip_target * quat(Eigen::AngleAxisf(yaw, vec3::UnitY())) * quat(Eigen::AngleAxisf(roll, vec3::UnitZ()));
		if (standing)
			hip_target = hip_target * quat(Eigen::AngleAxisf(-(26 * thrust + 9 * dance.stance) * deg, vec3::UnitX()));
	}
	if (not standing)
	{
		const float sitting = poses.get(lying ? seat_kind : current).hip_pitch, down = poses.get(lying ? current : lying_guess).hip_pitch;
		hip_target = hip_target * quat(Eigen::AngleAxisf(std::lerp(sitting, down, reclined), vec3::UnitX()));
	}

	time_constant += 0.16f * body_smoothing;
	rotation_time = time_constant > rotation_time ? time_constant : rotation_time + (time_constant - rotation_time) * smoothing(dt, 0.4);
	const float amount = first ? 1 : smoothing(dt, rotation_time);
	hip_orientation = hip_orientation.slerp(amount, hip_target).normalized();
	chest_orientation = chest_orientation.slerp(amount, chest_target).normalized();

	out[hip] = {hip_position, hip_orientation};
	out[chest] = {hip_position + (neck - hip_position) * chest_fraction, chest_orientation};
	if (round_back > 0)
		out[chest].position -= safe_normalized(facing - spine * spine.dot(facing), facing) * 0.5f * back_length * std::tan(round_back / 2);
	has_torso = true;

	if (teleported)
	{
		for (auto & i: steps)
			i.duration = 0;
		step_now = false;
		const auto targets = feet_targets(out[hip], horizontal(neck));
		for (int side = 0; side < 2; ++side)
			steps[side].current = targets[side];
	}
}

void body_solver::calibration_torso(const input & in, float dt, std::array<pose, joint_count> & out)
{
	const vec3 neck = neck_position({in.head.position, basis(up, heading(in.head.orientation, facing))});
	facing = chest_facing = turn(facing, heading(in.head.orientation, facing), smoothing(dt, 0.05));
	lean = {vec3::Zero(), vec3::Zero()};
	velocity = drift = sway = pace = slow_pace = vec3::Zero();
	strides = gait = 0;
	sway_speed = 0;
	last_neck = neck_position(in.head);
	slow_neck = horizontal(last_neck);
	chest_turn = quat::Identity();

	out[hip].position = neck - up * torso_length * user_height;
	out[hip].orientation = hip_orientation = basis(up, facing);
	out[chest].position = out[hip].position + (neck - out[hip].position) * chest_fraction;
	out[chest].orientation = chest_orientation = out[hip].orientation;
	hip_height = {out[hip].position.y(), 0};
	last_upright_hip = horizontal(out[hip].position);

	const float sunk = in.head.position.y() - user_height * eye_height;
	const float floor = sunk < -0.12 ? sunk : 0;
	const quat frame = basis(up, facing);
	for (int side = 0; side < 2; ++side)
	{
		auto & foot = steps[side];
		foot = {};
		foot.current.position = horizontal(out[hip].position) + frame * vec3((side == 0 ? -1 : 1) * hip_half_width * user_height, floor + ankle_height * user_height, 0);
		foot.current.orientation = frame;
		out[left_foot + side] = foot.current;
		knee_hint[side] = facing;
	}
}

std::array<body_solver::pose, 2> body_solver::feet_targets(const pose & hip, const vec3 & balance) const
{
	std::array<pose, 2> res;
	const float unit = leg_length * user_height;
	if (current == posture::standing or current == posture::automatic)
	{
		const quat frame = basis(up, facing);
		for (int side = 0; side < 2; ++side)
		{
			const float sign = side == 0 ? -1 : 1;
			const float width = not dance.armed ? 1.15f : dance.deep ? 2.9f : 2.1f, turned = not dance.armed ? 6 : dance.deep ? 38 : 20;
			res[side].position = horizontal(balance) + frame * vec3(sign * width * hip_half_width * user_height, ankle_height * user_height, 0);
			res[side].orientation = frame * quat(Eigen::AngleAxisf(-sign * turned * deg, up));
			if (dance.armed and dance.deep)
			{
				res[side].position.y() += 0.026f * user_height;
				res[side].orientation = res[side].orientation * quat(Eigen::AngleAxisf(-20 * deg, vec3::UnitX()));
			}
		}
		return res;
	}

	const auto & p = poses.get(current);
	const quat frame = pose_frame();
	for (int side = 0; side < 2; ++side)
	{
		const auto foot = posed_foot(side);
		res[side].position = hip.position + frame * (foot.position * unit);
		res[side].orientation = (frame * foot.orientation).normalized();
	}
	if (current == posture::all_fours)
	{
		for (int side = 0; side < 2; ++side)
		{
			const auto foot = posed_foot(side);
			const quat leg = basis(up, knees[side].facing);
			res[side].position = knees[side].current + leg * ((foot.position - foot.knee.value_or(vec3(foot.position + vec3(0, 0, -0.47)))) * unit);
			res[side].position.y() = knees[side].current.y() + 0.034f * user_height;
			res[side].orientation = (leg * foot.orientation).normalized();
		}
		return res;
	}
	if (not is_lying(current))
	{
		auto reach = [&](int side) {
			const vec3 root = leg_root(hip, side), leg = res[side].position - root, flat = horizontal(leg);
			const float longest = (current == posture::floor ? 0.993f : 0.985f) * (thigh_length + shin_length) * user_height;
			if (leg.norm() > longest and std::abs(leg.y()) < 0.95f * longest)
				res[side].position = root + safe_normalized(flat, facing) * std::sqrt(longest * longest - leg.y() * leg.y()) + vec3(0, leg.y(), 0);
		};
		std::array<float, 2> ground;
		for (int side = 0; side < 2; ++side)
			ground[side] = (current == posture::floor ? resting_ankle(res[side].orientation) : ankle_height) * user_height;
		if (const float higher = std::min(res[0].position.y() - ground[0], res[1].position.y() - ground[1]); higher > 0 and (current == posture::chair ? std::min(p.feet[0].position.y(), p.feet[1].position.y()) < -0.3f : p.has_knees()))
		{
			for (auto & foot: res)
				foot.position.y() -= higher;
		}
		for (int side = 0; side < 2; ++side)
			res[side].position.y() = std::max(res[side].position.y(), ground[side]);
		reach(0);
		reach(1);
		stretch_legs(hip, res);
		if (std::max(res[0].position.y(), res[1].position.y()) < (ankle_height + 0.02f) * user_height)
		{
			if (p.feet[0].position.x() <= p.feet[1].position.x())
				separate(res[0], res[1], 0, false);
			else
			{
				const int front = (res[0].position - res[1].position).dot(facing) > 0 ? 0 : 1;
				auto together = [&] {
					return foot_distance(res[0], res[1]) < 1.04f * foot_gap * user_height or std::abs((res[0].position - res[1].position).dot(facing)) < 0.112f * user_height;
				};
				for (int i = 0; i < 20 and together(); ++i)
				{
					res[front].position += facing * 0.006f * user_height;
					res[1 - front].position -= facing * 0.004f * user_height;
				}
			}
		}
		return res;
	}

	for (auto & foot: res)
		foot.position.y() = std::max(foot.position.y(), hip.position.y() - 0.02f * user_height);
	return res;
}

body_solver::quat body_solver::pose_frame() const
{
	if (not is_lying(current))
		return basis(up, facing);
	const vec3 legs = Eigen::AngleAxisf(hip_bent, up) * feet_direction;
	vec3 front = up;
	if (current == posture::lying_front)
		front = -up;
	else if (current == posture::lying_side)
		front = (-legs).cross(lying_side_sign > 0 ? up : vec3(-up));
	return basis(front, legs);
}

float body_solver::floor_seat() const
{
	return std::max(floor_height, poses.get(posture::floor).hip_height);
}

body_pose::foot body_solver::posed_foot(int side) const
{
	const auto & p = poses.get(current);
	const bool mirror = current == posture::lying_side and lying_side_sign > 0;
	auto foot = p.feet[mirror ? 1 - side : side];
	if (mirror)
	{
		foot.position.x() *= -1;
		foot.orientation.y() *= -1;
		foot.orientation.z() *= -1;
		if (foot.knee)
			foot.knee->x() *= -1;
	}
	if (current == posture::floor)
	{
		constexpr float unit = leg_length;
		const float raised = std::clamp(hip_height.value / user_height - (p.hip_height > 0 ? p.hip_height : lowest_floor_seat), -0.06f, 0.17f) / unit;
		if (foot.knee)
		{
			const vec3 root((side == 0 ? -1 : 1) * hip_half_width / unit, 0, 0), thigh = *foot.knee - root, shin = foot.position - *foot.knee;
			auto tilt = [](const vec3 & bone, float height) {
				const float length = bone.norm(), y = std::clamp(height, -0.98f * length, 0.98f * length);
				return vec3(safe_normalized(horizontal(bone), vec3(0, 0, -1)) * std::sqrt(length * length - y * y) + vec3(0, y, 0));
			};
			const float height = foot.position.y() - raised;
			const float straight = smoothstep((safe_normalized(horizontal(thigh), up).dot(safe_normalized(horizontal(shin), up)) - 0.6f) / 0.3f);
			const float line = height * thigh.norm() / (thigh.norm() + shin.norm()) + 0.01f;
			foot.knee = root + tilt(thigh, std::max(thigh.y() - raised, std::lerp(-1.f, line, straight)));
			foot.position = *foot.knee + tilt(shin, height - foot.knee->y());
		}
		else
			foot.position.y() -= raised;
	}
	if (p.idle != body_pose::motion::none and foot.knee)
	{
		const float t = idle_time, start = smoothstep((t - 0.8f) / 2.f), turns = 2 * std::numbers::pi_v<float> * t;
		const float strength = start * (0.7f + 0.3f * std::sin(0.071f * turns));
		float angle;
		if (p.idle == body_pose::motion::swing)
			angle = 11 * std::sin(0.3f * turns) + (side == 0 ? 2.f : -2.f) * std::sin(0.19f * turns);
		else
			angle = 17 * std::sin(0.34f * turns + (side == 0 ? 0 : std::numbers::pi_v<float>)) + 4 * std::sin(0.13f * turns);
		const quat rotation(Eigen::AngleAxisf(strength * angle * deg, vec3::UnitX()));
		foot.position = *foot.knee + rotation * (foot.position - *foot.knee);
		foot.orientation = (rotation * foot.orientation).normalized();
	}
	return foot;
}

std::optional<body_solver::vec3> body_solver::posed_knee(int side) const
{
	if (current == posture::standing or calibration_pose)
		return std::nullopt;
	const auto foot = posed_foot(side);
	if (not foot.knee)
		return std::nullopt;
	const vec3 root((side == 0 ? -1 : 1) * hip_half_width / leg_length, 0, 0), leg = foot.position - root, axis = safe_normalized(leg, vec3::UnitY()), thigh = *foot.knee - root;
	const vec3 bend = thigh - axis * axis.dot(thigh);
	return pose_frame() * vec3(safe_normalized(bend, vec3::UnitY()) + std::max(0.f, 0.06f - bend.norm()) * 12 * vec3::UnitY());
}

body_solver::vec3 body_solver::seated_knee(int side) const
{
	const auto & p = poses.get(current);
	const float open = current == posture::chair and p.feet[0].position.x() > p.feet[1].position.x() ? 0.3f : 0.12f;
	return 0.4 * facing + 0.5 * up + (side == 0 ? -open : open) * right_of(facing);
}

body_solver::vec3 body_solver::bend_from_foot(const pose & foot, const vec3 & axis, const vec3 & direction, float weight) const
{
	vec3 bend = direction - axis * axis.dot(direction);
	const vec3 shin_up = foot.orientation * vec3(0, 0.8, -0.3);
	bend += (shin_up - axis * axis.dot(shin_up)) * std::max(weight, 1 - smoothstep(bend.norm() / 0.3f));
	return safe_normalized(bend, axis.unitOrthogonal());
}

void body_solver::take_knee(const input & in, const pose & hip, int side, pose & foot, vec3 & knee_direction, float stretch, const vec3 & movement, const quat & turned)
{
	const float thigh = thigh_length * user_height, shin = shin_length * user_height;
	const vec3 root = leg_root(hip, side), leg = foot.position - root, axis = safe_normalized(leg, -up);
	const float longest = (thigh + shin) * 0.995f, distance = std::clamp(leg.norm(), std::abs(thigh - shin) + 0.05f, longest * stretch), length = std::min(distance, longest);
	const float weight = exact_knee[side] or current == posture::standing ? 0.f : (is_lying(current) ? 0.35f : 0.9f);
	const vec3 bend = bend_from_foot(foot, axis, safe_normalized(knee_direction, facing), weight);
	const float along = (thigh * thigh - shin * shin + length * length) / (2 * length);
	const vec3 rest = axis * along * (distance / length) + bend * std::sqrt(std::max(0.f, thigh * thigh - along * along)), rest_shin = axis * distance - rest;
	const float radius = rest.norm();

	float with_knee = 1, with_foot = 0;
	if (const float d = movement.norm(), first = 0.4f * thigh, then = 0.35f * thigh; in.legs != leg_control::knee and d > first)
	{
		with_knee = (first + then * (1 - std::exp(-(d - first) / then))) / d;
		with_foot = smoothstep((d - first) / (2 * then));
	}

	vec3 knee = rest + movement * with_knee;
	const bool raised_already = horizontal(rest).norm() > 0.3f * thigh, slides = current == posture::lying_back or current == posture::floor;
	const vec3 outwards = raised_already ? vec3(horizontal(rest).normalized()) : facing;
	knee += outwards * std::max(0.f, std::min((raised_already ? 0.3f : -0.35f) * radius, rest.dot(outwards)) - knee.dot(outwards));
	const float surface = is_lying(current) ? support - lying_height * user_height : 0.f;
	const float room = slides or is_lying(current) or current == posture::all_fours ? root.y() + rest.y() - surface - 0.035f * user_height : foot.position.y() - 0.03f * user_height;
	knee.y() = std::max(knee.y(), rest.y() - std::max(0.f, room));
	if (const float missing = radius * radius - knee.squaredNorm(); missing > 0)
	{
		const float ahead = knee.dot(outwards), root = std::sqrt(ahead * ahead + missing), slow = 0.35f * radius;
		auto gently = [&](float x) { return std::copysign(std::sqrt(x * x + slow * slow) - slow, x); };
		knee += outwards * std::lerp(gently(-ahead - root), gently(-ahead + root), smoothstep((ahead / radius + 0.25f) / 0.2f));
	}
	knee = safe_normalized(knee, rest / radius) * radius;

	vec3 hanging = rest_shin;
	const float raised = knee.y() - rest.y(), shin_now = rest_shin.norm();
	if (slides)
	{
		const float down = std::clamp((raised - rest_shin.y()) / shin_now, -1.f, 1.f);
		hanging = (safe_normalized(horizontal(rest_shin), -outwards) * std::sqrt(1 - down * down) - up * down) * shin_now;
	}
	else if (current == posture::standing or current == posture::chair)
		hanging = safe_normalized(rest_shin / shin_now - up * 1.5f * smoothstep(raised / (0.6f * shin)), -up) * shin_now;

	foot.position = root + knee + hanging + movement * (1 - with_knee);
	taken_knee[side] = knee;
	const vec3 to_foot = foot.position - root, straight = safe_normalized(to_foot, axis);
	const vec3 side_of_leg = knee - straight * straight.dot(knee);
	knee_direction = side_of_leg / thigh + 0.05f * bend;
	const vec3 front = natural_bend(hip.orientation, straight);
	const float forwards = knee_direction.dot(front), over_head = smoothstep(((hip.orientation.conjugate() * straight).y() - 0.5f) / 0.4f);
	knee_direction += front * (1 - over_head) * (0.5f * (forwards + std::sqrt(forwards * forwards + 0.09f)) - forwards);
	const vec3 toes(0, 0.3, -1);
	knee_direction = safe_normalized(knee_direction, bend) + 0.8f * with_foot * (turned * foot.orientation * toes - foot.orientation * toes);
	knee_direction = safe_normalized(knee_direction, bend);
	exact_knee[side] = true;
}

body_solver::vec3 body_solver::knee_front(const quat & pelvis, const vec3 & thigh, int side) const
{
	const auto & twist = leg_limits[side].twist;
	return Eigen::AngleAxisf((side == 0 ? -1 : 1) * twist.middle(), thigh) * natural_bend(pelvis, thigh);
}

body_solver::vec3 body_solver::human_shin(const quat & pelvis, const vec3 & thigh, const vec3 & wanted, int side, float slack) const
{
	const auto & most = leg_limits[side];
	const float inwards = std::min(most.twist.lowest, std::max(most.twist.lowest - slack, -110 * deg)), outwards = std::max(most.twist.highest, std::min(most.twist.highest + slack, 110 * deg));
	const float half = std::min((outwards - inwards) / 2, 110 * deg);
	const vec3 back = Eigen::AngleAxisf((side == 0 ? -1 : 1) * (inwards + outwards) / 2, thigh) * -natural_bend(pelvis, thigh), aside = thigh.cross(back);
	const float x = wanted.dot(back), y = wanted.dot(aside), angle = std::atan2(y, x), over = std::abs(angle) - half;
	float folded = std::hypot(x, y), towards = angle;
	if (over > 0)
	{
		folded *= std::max(0.f, std::cos(std::min(over, 90 * deg)));
		towards = std::copysign(half, angle) * (1 - smoothstep(over / (90 * deg)));
	}
	const float knee_angle = std::min(std::atan2(folded, wanted.dot(thigh)), most.folded);
	return thigh * std::cos(knee_angle) + (back * std::cos(towards) + aside * std::sin(towards)) * std::sin(knee_angle);
}

void body_solver::human_leg(const pose & hip, int side, pose & foot, vec3 & knee_direction, float stretch, bool aim, bool begins, float dt)
{
	const float thigh = thigh_length * user_height, shin = shin_length * user_height;
	const vec3 root = leg_root(hip, side), leg = foot.position - root, axis = safe_normalized(leg, -up);
	const float longest = (thigh + shin) * 0.995f, distance = std::clamp(leg.norm(), std::abs(thigh - shin) + 0.05f, longest * stretch), length = std::min(distance, longest);
	const float weight = exact_knee[side] or current == posture::standing ? 0.f : (is_lying(current) ? 0.35f : 0.9f);
	const vec3 bend = bend_from_foot(foot, axis, safe_normalized(knee_direction, facing), weight);
	const float along = (thigh * thigh - shin * shin + length * length) / (2 * length);
	vec3 knee = axis * along * (distance / length) + bend * std::sqrt(std::max(0.f, thigh * thigh - along * along)), lower = axis * distance - knee;
	if (const float folded = aim ? 0.f : 1 - smoothstep((leg.norm() / (thigh + shin) - 0.15f) / 0.2f); folded > 0)
	{
		knee += (taken_knee[side] - knee) * folded;
		lower += (leg - taken_knee[side] - lower) * folded;
	}

	auto [bent, open] = thigh_angles(hip.orientation, knee, side);
	auto & most = leg_limits[side];
	if (begins)
	{
		most = {};
		most.bent.include(bent);
		most.open.include(open);
		most.twist.include(start_twist[side]);
		most.twist.include(thigh_twist(hip.orientation, knee, lower, side));
		most.folded = std::max(most.folded, std::acos(std::clamp(knee.normalized().dot(lower.normalized()), -1.f, 1.f)));
	}
	if (not begins)
		bent = turn_next_to(bent, asked_bent[side]);
	if (const float same = turn_next_to(bent, 0); most.bent.clamp(same) == same)
		bent = same;
	asked_bent[side] = bent;
	bent = most.bent.clamp(bent);
	open = most.open.clamp(open);
	vec3 t = thigh_direction(hip.orientation, bent, open, side);

	const vec3 front = knee_front(hip.orientation, t, side);
	vec3 s = human_shin(hip.orientation, t, safe_normalized(aim ? vec3(axis * distance - t * knee.norm()) : lower, t), side, 0);

	const quat frame = body_frame();
	if (dt > 0 and not teleported)
	{
		t = move_thigh(hip.orientation, frame * shown_thigh[side], bent, open, most.bent.middle(), 14 * dt, side);
		s = turn_towards(frame * shown_shin[side], s, 14 * dt);
	}
	shown_thigh[side] = frame.conjugate() * t;
	shown_shin[side] = frame.conjugate() * s;

	const vec3 whole = t * thigh + s * shin;
	const float longer = std::lerp(1.f, distance / length, smoothstep((whole.norm() / (thigh + shin) - 0.96f) / 0.03f));
	shown_stretch[side] = dt > 0 and not teleported ? shown_stretch[side] + std::clamp(longer - shown_stretch[side], -3 * dt, 3 * dt) : longer;
	foot.position = root + whole * shown_stretch[side];
	foot.position.y() = std::max(foot.position.y(), 0.02f * user_height);
	const vec3 straight = safe_normalized(foot.position - root, axis);
	const vec3 side_of_leg = t - straight * straight.dot(t);
	knee_direction = safe_normalized(side_of_leg + front * 0.1f * (1 - smoothstep(side_of_leg.norm() / 0.3f)), bend);
	exact_knee[side] = true;
}

void body_solver::stretch_legs(const pose & hip, std::array<pose, 2> & feet) const
{
	if (leg_stretch <= 0 or (current != posture::chair and current != posture::floor))
		return;
	const float thigh = thigh_length * user_height, shin = shin_length * user_height, longest = 0.97f * (thigh + shin), ground = ankle_height * user_height;
	const auto knee_of = [&](int side) {
		const vec3 root = leg_root(hip, side), leg = feet[side].position - root;
		const float length = std::clamp(leg.norm(), 0.1f * thigh, 0.995f * (thigh + shin));
		const vec3 axis = safe_normalized(leg, -up);
		const auto known = posed_knee(side);
		const vec3 bend = bend_from_foot(feet[side], axis, known.value_or(seated_knee(side)), known ? 0.f : 0.9f);
		const float along = (thigh * thigh - shin * shin + length * length) / (2 * length);
		return vec3(root + axis * along + bend * std::sqrt(std::max(0.f, thigh * thigh - along * along)));
	};
	const auto before_feet = feet;
	std::array<vec3, 2> moved{vec3::Zero(), vec3::Zero()};
	std::array<bool, 2> on_floor;
	for (int side = 0; side < 2; ++side)
	{
		auto & foot = feet[side].position;
		const vec3 root = leg_root(hip, side), leg = foot - root, flat = horizontal(leg), before = knee_of(side);
		on_floor[side] = foot.y() < ground + 0.03f * user_height;
		const float distance = leg.norm();
		const float weight = current == posture::floor ? smoothstep(((before.y() - hip.position.y()) / user_height - 0.025f) / 0.05f) : smoothstep(flat.dot(facing) / (0.12f * user_height));
		if (not on_floor[side] or distance >= longest or weight <= 0)
			continue;
		const auto open = [&](float amount) {
			const float wanted = std::lerp(distance, longest, amount);
			const vec3 aside = current == posture::chair ? vec3(flat - facing * flat.dot(facing)) : vec3(vec3::Zero()), along = flat - aside;
			foot = root + aside + safe_normalized(along, facing) * std::sqrt(std::max(along.squaredNorm(), wanted * wanted - leg.y() * leg.y() - aside.squaredNorm())) + vec3(0, leg.y(), 0);
			moved[side] = knee_of(side) - before;
		};
		open(leg_stretch * weight);
		if (moved[side].y() > 0)
			open(leg_stretch * weight * (1 - smoothstep(moved[side].y() / (0.02f * user_height))));
	}
	const auto & p = poses.get(current);
	if (current == posture::chair and on_floor[0] and on_floor[1] and p.feet[0].position.x() > p.feet[1].position.x())
	{
		const float shift = std::min({(feet[0].position - before_feet[0].position).dot(facing), (feet[1].position - before_feet[1].position).dot(facing), 0.08f * user_height});
		for (int side = 0; side < 2; ++side)
			feet[side].position = before_feet[side].position + facing * shift;
	}
	for (int side = 0; side < 2; ++side)
	{
		if (not on_floor[side] and on_floor[1 - side])
			feet[side].position += moved[1 - side];
	}
}

std::array<body_solver::pose, 2> body_solver::feet_as(posture p, const vec3 & towards_feet, const pose & hip, const vec3 & balance)
{
	const auto before = std::tuple{current, feet_direction, facing};
	current = p;
	if (is_lying(p))
		feet_direction = towards_feet;
	else
		facing = towards_feet;
	const auto res = feet_targets(hip, balance);
	std::tie(current, feet_direction, facing) = before;
	return res;
}

body_solver::vec3 body_solver::stance_center(int64_t now) const
{
	vec3 res = vec3::Zero();
	for (const auto & foot: steps)
	{
		if (foot.duration)
			res += 0.5 * (foot.from.position + (foot.to.position - foot.from.position) * smoothstep(float(now - foot.start) / foot.duration));
		else
			res += 0.5 * foot.current.position;
	}
	return horizontal(res);
}

void body_solver::separate(pose & foot, const pose & other, int side, bool ordered) const
{
	if (std::abs(foot.position.y() - other.position.y()) > 0.055f * user_height)
		return;
	const float gap = foot_gap * user_height;
	const bool seated = current == posture::chair or current == posture::floor;
	const auto & p = poses.get(seated ? current : posture::chair);
	const bool crossed = seated and p.feet[0].position.x() > p.feet[1].position.x();
	const vec3 outwards = right_of(facing) * ((side == 0) == crossed ? 1 : -1);
	auto toes = [](const pose & p) {
		const vec3 d = horizontal(p.orientation * vec3(0, 0, -1));
		return d.norm() > 0.2 ? vec3(d.normalized()) : vec3(vec3::Zero());
	};
	const vec3 a = toes(foot), b = toes(other);
	if (ordered)
	{
		const float apart = (foot.position - other.position).dot(outwards);
		if (apart < gap)
			foot.position += outwards * (gap - apart);
	}
	for (int i = 0; i < 8; ++i)
	{
		const float distance = segment_distance(foot.position - a * foot_back * user_height, foot.position + a * foot_front * user_height, other.position - b * foot_back * user_height, other.position + b * foot_front * user_height);
		if (distance >= gap - 1e-3)
			return;
		foot.position += outwards * (gap - distance + 0.002f);
	}
}

float body_solver::foot_distance(const pose & a, const pose & b) const
{
	const vec3 u = horizontal(a.orientation * vec3(0, 0, -1)), v = horizontal(b.orientation * vec3(0, 0, -1));
	return segment_distance(a.position - u * foot_back * user_height, a.position + u * foot_front * user_height, b.position - v * foot_back * user_height, b.position + v * foot_front * user_height);
}

void body_solver::step_over(std::array<pose, joint_count> & out, float dt, int over)
{
	const auto &left = out[left_foot], &right = out[right_foot];
	const float gap = foot_gap * user_height;
	const float d = foot_distance(left, right) / gap;
	int & going_over = foot_over[dt > 0];
	const bool gently = current != posture::standing and dt > 0 and not teleported;
	auto come_down = [&](int side) {
		auto & y = out[left_foot + side].position.y();
		const float lowest = last_result[left_foot + side].position.y() - 2.5f * dt;
		if (coming_down[side] and gently)
			y = std::max(y, lowest);
		else
			coming_down[side] = false;
		return y <= lowest;
	};
	if (d >= 1)
	{
		going_over = -1;
		if (dt > 0)
		{
			for (int side = 0; side < 2; ++side)
				coming_down[side] = come_down(side) and coming_down[side];
		}
		return;
	}
	const float needed = 0.072f * user_height * std::sqrt(1 - d * d);
	const float difference = left.position.y() - right.position.y();
	int side = difference > 0 ? 0 : 1;
	if (std::abs(difference) < 0.015f * user_height)
		side = over >= 0 ? over : (left.position - last_result[left_foot].position).norm() > (right.position - last_result[right_foot].position).norm() ? 0 : 1;
	if (going_over >= 0 and had_offset[0] == had_offset[1])
		side = going_over;
	going_over = side;
	auto & foot = out[left_foot + side].position;
	const float wanted = std::max(foot.y(), out[left_foot + 1 - side].position.y() + needed);
	foot.y() = dt > 0 and not teleported ? std::clamp(wanted, foot.y(), std::max(foot.y(), last_result[left_foot + side].position.y() + (gently ? 3 : 6) * dt)) : wanted;
	if (dt > 0)
	{
		coming_down[side] = true;
		come_down(side);
		coming_down[1 - side] = come_down(1 - side) and coming_down[1 - side];
	}
}

void body_solver::walk(const std::array<pose, 2> & targets, int64_t now, float dt, std::array<pose, joint_count> & out)
{
	const bool standing = current == posture::standing;
	const float speed = velocity.norm();
	const float travel = standing ? drift.norm() : speed;
	if (travel > 0.06)
		still_since = now;
	const bool still = now - still_since > (standing ? 700 : 1200) * ms;
	const bool going_down = standing and vertical_speed < -0.15 and now - stood_time < 2500 * ms;
	const bool about_to_sit = standing and now - stood_time < 1500 * ms and (stood_at - last_neck).dot(facing) > 0.04f * user_height and last_head_height < 0.88f * eye_height * user_height;

	const int64_t step_time = (standing ? std::clamp(0.42f - 0.14f * speed, 0.24f, 0.42f) : 0.5f) * 1e9f;
	auto progress = [&](const foot_state & foot) { return foot.duration ? float(now - foot.start) / foot.duration : 1.f; };
	auto begin = [&](int side, int64_t duration, float lift) {
		auto & foot = steps[side];
		foot.from = last_result[left_foot + side];
		foot.to = targets[side];
		foot.start = now;
		foot.duration = duration * (standing ? 1 : 1 + 0.8f * body_smoothing);
		foot.lift = lift;
		stepped_at = now;
		const auto & other = steps[1 - side];
		const vec3 other_from = other.duration ? other.from.position : other.current.position, other_to = other.duration ? other.to.position : other.current.position;
		if (segment_distance(foot.from.position, foot.to.position, other_from, other_to) < foot_gap * user_height * 0.95f and other.lift < 0.05f * user_height)
			foot.lift = 0.09f * user_height;
	};

	if (step_now)
	{
		step_now = false;
		const float higher = last_result[left_foot].position.y() - last_result[right_foot].position.y();
		for (int side = 0; side < 2; ++side)
		{
			const float distance = (targets[side].position - last_result[left_foot + side].position).norm();
			const bool above = std::abs(higher) > 0.02f * user_height and (higher > 0) == (side == 0);
			begin(side, int64_t(std::clamp(distance / 1.6f, 0.6f, 1.f) * 1000 + 100 * side) * ms, (above ? 0.07f : 0.02f) * user_height);
		}
	}

	if (standing)
		feet_settled = true;
	else
	{
		const vec3 & hip_now = out[hip].position;
		const float enough = now - seated_since < 3000 * ms ? 0.05f : 0.12f;
		if (hip_rested_since == 0 or (hip_now - hip_rested).norm() > (feet_settled ? enough : 0.02f))
		{
			feet_settled = false;
			hip_rested = hip_now;
			hip_rested_since = now;
		}
		if (not feet_settled and now - hip_rested_since > 450 * ms and steps[0].duration == 0 and steps[1].duration == 0)
		{
			feet_settled = true;
			const vec3 difference = (targets[0].position - steps[0].current.position) - (targets[1].position - steps[1].current.position);
			const int wait = difference.norm() < 0.06f ? 0 : 90;
			for (int side = 0; side < 2; ++side)
			{
				if (const float distance = (targets[side].position - steps[side].current.position).norm(); distance > 0.015f and not had_offset[side])
					begin(side, int64_t(std::clamp(distance / 0.8f, 0.4f, 0.8f) * 1000 + wait * side) * ms, 0.012f * user_height);
			}
		}
	}

	std::array<float, 2> urgency{};
	const vec3 going = standing ? vec3(pace * strides) : vec3(vec3::Zero());
	const float soon = now - stepped_at > 500 * ms ? 0.3f : 0.12f;
	const vec3 apart = steps[1].current.position - steps[0].current.position;
	const float wide = standing ? std::clamp(std::abs(apart.dot(right_of(facing))) - 0.115f * user_height, 0.f, 0.2f) : 0.f;
	for (int side = 0; side < 2; ++side)
	{
		const auto & foot = steps[side];
		if (foot.duration or had_offset[side] or going_down or about_to_sit)
			continue;
		const vec3 away = horizontal(targets[side].position - foot.current.position);
		const float distance = std::max(away.norm(), standing ? (away + drift * 0.12f).norm() - 0.02f : 0.f);
		const vec3 toes = horizontal(foot.current.orientation * vec3(0, 0, -1)), wanted = horizontal(targets[side].orientation * vec3(0, 0, -1));
		const float yaw = std::min(toes.norm(), wanted.norm()) > 0.3 ? std::abs(yaw_between(toes, wanted)) : 0;
		const float ahead = (away + going * soon).norm();
		urgency[side] = std::max(std::max(distance, ahead) / (standing ? 0.18f + 0.7f * wide : 0.3f), yaw / ((standing ? 38 : 50) * deg));
		if (still)
			urgency[side] = std::max(urgency[side], std::max(distance / (standing ? 0.12f + 0.7f * wide : 0.2f), yaw / ((standing ? 16 : 28) * deg)));
	}
	int side = urgency[0] >= urgency[1] ? 0 : 1;
	if (const float aside = going.dot(right_of(facing)); std::abs(aside) > 0.12f and apart.dot(right_of(facing)) < 0.2f * user_height and urgency[side] > 1)
	{
		if (const int leading = aside > 0 ? 1 : 0; urgency[leading] > 0.6f)
		{
			side = leading;
			urgency[side] = std::max(urgency[side], 1.01f);
		}
	}
	const auto & other = steps[1 - side];
	if (urgency[side] > 1 and not leap.in_air and (other.duration == 0 or (speed > 1.2 and progress(other) > 0.7)))
		begin(side, step_time, standing ? (0.03f + 0.02f * std::min(speed, 1.5f)) * user_height : 0.02f * user_height);

	for (int side = 0; side < 2; ++side)
	{
		auto & foot = steps[side];
		if (foot.duration)
		{
			const float t = progress(foot);
			if (t < 0.85 or (follow_pose > 0 and not standing))
			{
				const float remaining = (1 - t) * foot.duration * 1e-9f + 0.55f * step_time * 1e-9f;
				foot.to = targets[side];
				if (standing)
				{
					const vec3 & speed = going.norm() > 0.15f ? pace : drift.norm() > 0.25 ? velocity : drift;
					foot.to.position += limit(speed * remaining, 0.38);
					const auto & other = steps[1 - side];
					separate(foot.to, other.duration ? other.to : other.current, side, true);
				}
			}
			if (t >= 1)
			{
				foot.current = foot.to;
				foot.duration = 0;
				foot.lift = 0;
			}
			else
			{
				const float s = smoothstep(t);
				foot.current.position = foot.from.position + (foot.to.position - foot.from.position) * s;
				foot.current.position.y() += foot.lift * std::sin(std::numbers::pi_v<float> * t);
				const float heel = standing ? 28 * deg * std::min(speed, 1.f) * std::sin(std::numbers::pi_v<float> * t) * (1 - t) : 0;
				foot.current.orientation = (foot.from.orientation.slerp(s, foot.to.orientation) * quat(Eigen::AngleAxisf(-heel, vec3::UnitX()))).normalized();
				if (standing)
					separate(foot.current, steps[1 - side].current, side, false);
			}
		}
		else if (follow_pose > 0 and not standing)
		{
			auto & middle = following[side];
			if (not middle)
				middle = foot.current;
			for (auto [value, to]: {std::pair{&*middle, &targets[side]}, std::pair<pose *, const pose *>{&foot.current, &*middle}})
			{
				value->position += (to->position - value->position) * follow_pose;
				value->orientation = value->orientation.slerp(follow_pose, to->orientation).normalized();
			}
		}
		else if (current == posture::floor and not had_offset[side])
		{
			const float loose = turning or looking_back > 0 ? 0.05f : 0.006f;
			if (const float distance = (targets[side].position - foot.current.position).norm(); distance > loose)
			{
				const float amount = (1 - loose / distance) * smoothing(dt, 0.15);
				foot.current.position += (targets[side].position - foot.current.position) * amount;
				foot.current.orientation = foot.current.orientation.slerp(amount, targets[side].orientation).normalized();
			}
		}
		if (foot.duration or follow_pose <= 0)
			following[side].reset();
		out[left_foot + side] = foot.current;
	}
}

body_solver::vec3 body_solver::leg_root(const pose & hip, int side) const
{
	const float x = (side == 0 ? -1 : 1) * hip_half_width * user_height;
	return hip.position + hip.orientation * vec3(x, 0, 0);
}

void body_solver::limit_speed(pose & value, int joint, const vec3 & movement, float speed, float dt) const
{
	if (teleported or dt <= 0)
		return;
	const pose & last = last_result[joint];
	const vec3 with_body = last.position + limit(movement, 0.1);
	value.position = with_body + limit(value.position - with_body, speed * dt);
	const float angle = last.orientation.angularDistance(value.orientation);
	const float max_angle = 12 * dt;
	if (angle > max_angle)
		value.orientation = last.orientation.slerp(max_angle / angle, value.orientation).normalized();
}

void body_solver::place_legs(std::array<pose, joint_count> & out, const std::array<vec3, 2> & knee_directions, float surface, const std::array<float, 2> & stretch, float dt)
{
	const float thigh = thigh_length * user_height;
	const float shin = shin_length * user_height;
	const float default_weight = calibration_pose or current == posture::standing ? 0.f : (is_lying(current) ? 0.35f : 0.9f);

	for (int side = 0; side < 2; ++side)
	{
		auto & foot = out[left_foot + side];
		auto & knee = out[left_knee + side];
		const vec3 root = leg_root(out[hip], side);

		vec3 leg = foot.position - root;
		const float max_length = (thigh + shin) * 0.995;
		const float min_length = std::abs(thigh - shin) + 0.05;
		const vec3 axis = safe_normalized(leg, -up);
		const float foot_distance = std::clamp(leg.norm(), min_length, max_length * stretch[side]);
		const float length = std::min(foot_distance, max_length);
		foot.position = root + axis * foot_distance;

		vec3 bend = bend_from_foot(foot, axis, knee_directions[side], exact_knee[side] ? 0.f : default_weight);
		if (current == posture::floor and leg_stretch > 0 and not had_offset[side] and bend.y() > 0)
		{
			vec3 relaxed = bend;
			relaxed.y() *= 1 - leg_stretch * smoothstep((std::abs(bend.dot(right_of(facing))) - 0.15f) / 0.3f);
			bend = safe_normalized(relaxed - axis * axis.dot(relaxed), bend);
		}
		const float along = (thigh * thigh - shin * shin + length * length) / (2 * length) * (foot_distance / length);
		const float away = std::sqrt(std::max(0.f, thigh * thigh - along * along));

		if (had_offset[side])
			bend = human_knee(bend, out[hip].orientation, axis, along, away, foot_distance, side, start_twist[side]);
		const float center = (root + axis * along).y(), lowest = surface + 0.03f * user_height;
		bend = raise_knee(bend, axis, center, away, lowest, last_bend[side]);

		if (const vec3 previous = last_bend[side] - axis * axis.dot(last_bend[side]); dt > 0 and previous.norm() > 0.05)
		{
			const vec3 from = previous.normalized();
			const float angle = knee_turn(from, bend, axis, center, away, lowest);
			const float limit = 9 * dt;
			bend = Eigen::AngleAxisf(std::clamp(angle * smoothing(dt, 0.04), -limit, limit), axis) * from;
		}
		last_bend[side] = bend;
		knee.position = root + axis * along + bend * away;
		knee.orientation = basis(root - knee.position, bend);
		limit_speed(knee, left_knee + side, root - last_root[side], 3.5, dt);
		last_root[side] = root;

		free_ankle[side] = foot.orientation;
		if (had_offset[side])
		{
			human_ankle(foot, knee, side);
		}
		else
			limit_ankle(foot, knee.position);
	}
}

body_solver::quat body_solver::shin_frame(const pose & foot, const pose & knee) const
{
	const vec3 shin = safe_normalized(knee.position - foot.position, up);
	auto flat = [&](const vec3 & v) { return vec3(v - shin * shin.dot(v)); };
	const vec3 thigh = flat(knee.orientation * vec3(0, -1, 0));
	return basis(shin, thigh + std::max(0.f, 0.2f - thigh.norm()) * flat(knee.orientation * vec3(0, 0, -1)));
}

body_solver::vec3 body_solver::ankle_rotation(const pose & foot, const pose & knee) const
{
	return rotation_vector(shin_frame(foot, knee).conjugate() * foot.orientation);
}

void body_solver::human_ankle(pose & foot, const pose & knee, int side) const
{
	const quat leg = shin_frame(foot, knee);
	const vec3 before = body_frame() * start_shin[side], shin = safe_normalized(foot.position - knee.position, before);
	const float raised = std::acos(std::clamp(shin.dot(before), -1.f, 1.f)), behind = -shin.dot(body_frame() * vec3(0, 0, -1));
	const float follow = smoothstep((raised / deg - 15) / 50) * (1 - smoothstep((behind - 0.1f) / 0.4f));
	if (follow > 0 and raised < 175 * deg)
		foot.orientation = (quat::Identity().slerp(follow, quat::FromTwoVectors(before, shin)) * foot.orientation).normalized();
	const vec3 wanted = rotation_vector(leg.conjugate() * foot.orientation), & start = start_ankle[side];
	constexpr std::array lowest{-55 * deg, -32 * deg, -28 * deg}, highest{38 * deg, 32 * deg, 28 * deg};
	vec3 allowed;
	for (int i = 0; i < 3; ++i)
		allowed[i] = std::clamp(wanted[i], std::min(lowest[i], start[i]), std::max(highest[i], start[i]));
	if (const float angle = allowed.norm(); angle > 1e-4)
		foot.orientation = (leg * quat(Eigen::AngleAxisf(angle, allowed / angle))).normalized();
	else
		foot.orientation = leg;
}

void body_solver::limit_ankle(pose & foot, const vec3 & knee) const
{
	const vec3 toes = foot.orientation * vec3(0, 0, -1), towards = safe_normalized(knee - foot.position, up);
	const float angle = std::acos(std::clamp(toes.dot(towards), -1.f, 1.f));
	const float allowed = std::clamp(angle, 55 * deg, 160 * deg);
	if (const vec3 side_axis = towards.cross(toes); allowed != angle and side_axis.norm() > 1e-3)
		foot.orientation = (quat(Eigen::AngleAxisf(allowed - angle, side_axis.normalized())) * foot.orientation).normalized();
}

int body_solver::over_side() const
{
	const auto & p = poses.get(current);
	auto score = [&](int side) { return p.feet[side].position.y() + 0.3f * p.feet[side].position.z(); };
	return score(1) >= score(0) ? 1 : 0;
}

void body_solver::remember_sides(const std::array<pose, joint_count> & out)
{
	const quat to_body = basis(up, facing).conjugate();
	std::array<leg_shape, 2> legs;
	for (int side = 0; side < 2; ++side)
	{
		const auto & foot = out[left_foot + side];
		legs[side] = {{leg_root(out[hip], side), out[left_knee + side].position, foot.position, foot.position + foot.orientation * vec3(0, 0, -foot_front * user_height)}, user_height};
	}
	for (int i = 0; i < 3; ++i)
	{
		for (int j = 0; j < 3; ++j)
		{
			auto & side = sides[i][j];
			const auto [a, b] = legs[0].closest(i, legs[1], j);
			const vec3 between = to_body * (b.position - a.position);
			const float distance = between.norm();
			if (distance > 1e-3f and (side.distance > 0.1f * user_height or teleported or not(had_offset[0] or had_offset[1]) or between.dot(side.normal) > 0))
				side = {between / distance, distance};
		}
	}
}

void body_solver::keep_apart(const quat & pelvis, const std::array<vec3, 2> & root, std::array<vec3, 2> & knee, std::array<vec3, 2> & ankle, const std::array<float, 2> & thigh, const std::array<float, 2> & shin, const std::array<vec3, 2> & toes) const
{
	const quat frame = basis(up, facing);
	std::array<leg_shape, 2> legs;
	const std::array<vec3, 2> start{(ankle[0] - knee[0]).normalized(), (ankle[1] - knee[1]).normalized()};
	auto update = [&](int side) {
		const vec3 now = safe_normalized(ankle[side] - knee[side], start[side]);
		const vec3 front = now.dot(start[side]) > -0.9f ? vec3(quat::FromTwoVectors(start[side], now) * toes[side]) : toes[side];
		legs[side] = {{root[side], knee[side], ankle[side], ankle[side] + front * foot_front * user_height}, user_height};
	};
	update(0);
	update(1);
	const float left_share = had_offset[0] == had_offset[1] ? 0.5f : had_offset[0] ? 1.f : 0.f;
	for (int iteration = 0; iteration < 40; ++iteration)
	{
		bool touching = false;
		for (int i = 0; i < 3; ++i)
		{
			for (int j = 0; j < 3; ++j)
			{
				const auto & side = sides[i][j];
				const auto [a, b] = legs[0].closest(i, legs[1], j);
				const vec3 between = b.position - a.position, before = frame * side.normal;
				const float needed = std::min(a.radius + b.radius, std::max(side.distance + 0.004f * user_height, 0.9f * (a.radius + b.radius)));
				float distance = between.norm();
				vec3 normal = safe_normalized(between, before);
				if (side.distance < 0.1f * user_height and between.dot(before) < 0)
				{
					distance = between.dot(before);
					normal = before;
				}
				if (distance >= needed - 1e-4f)
					continue;
				touching = true;
				const vec3 movement = normal * limit(vec3(needed - distance, 0, 0), 0.05f * user_height).x();
				auto move = [&](int leg, const leg_shape::point & p, const vec3 & m) {
					const float k = p.knee * p.knee + p.ankle * p.ankle;
					knee[leg] += m * (p.knee / k);
					ankle[leg] += m * (p.ankle / k);
				};
				move(0, a, -movement * left_share);
				move(1, b, movement * (1 - left_share));
				update(0);
				update(1);
			}
		}
		if (not touching)
			break;
		for (int side = 0; side < 2; ++side)
		{
			if (not had_offset[side])
				continue;
			knee[side].y() = std::max(knee[side].y(), 0.03f * user_height);
			auto [bent, open] = thigh_angles(pelvis, knee[side] - root[side], side);
			const auto & most = leg_limits[side];
			bent = std::clamp(bent, most.bent.lowest - 10 * deg, most.bent.highest + 10 * deg);
			open = std::clamp(open, most.open.lowest - 10 * deg, most.open.highest + 10 * deg);
			knee[side] = root[side] + thigh_direction(pelvis, bent, open, side) * thigh[side];
			ankle[side].y() = std::max(ankle[side].y(), 0.02f * user_height);
			ankle[side] = knee[side] + safe_normalized(ankle[side] - knee[side], -up) * shin[side];
			update(side);
		}
	}
}

void body_solver::untangle_legs(std::array<pose, joint_count> & out, float dt)
{
	const quat frame = basis(up, facing);
	const float h = user_height;
	std::array<vec3, 2> root, knee, ankle, new_knee, new_ankle;
	std::array<float, 2> thigh, shin;
	for (int side = 0; side < 2; ++side)
	{
		root[side] = leg_root(out[hip], side);
		knee[side] = new_knee[side] = out[left_knee + side].position;
		ankle[side] = new_ankle[side] = out[left_foot + side].position;
		thigh[side] = (knee[side] - root[side]).norm();
		shin[side] = (ankle[side] - knee[side]).norm();
	}

	const bool lying = is_lying(current);
	const bool held = (had_offset[0] or had_offset[1]) and not calibration_pose;
	const bool resting = current != posture::standing and not calibration_pose and not had_offset[0] and not had_offset[1];
	const bool sitting = resting and not lying and current != posture::all_fours;
	const bool exact = resting and poses.get(current).has_knees();
	const float ground = lying ? support - lying_height * h : current == posture::floor ? 0.f
	                                                                                    : std::max(0.f, root[0].y() - 0.09f * h);
	if (held)
	{
		for (int side = 0; side < 2; ++side)
		{
			new_knee[side] += frame * knee_fix[side];
			new_ankle[side] += frame * foot_fix[side];
		}
	}
	const std::array<vec3, 2> held_from_knee = new_knee, held_from_ankle = new_ankle;
	if (held)
	{
		const std::array<vec3, 2> toes{out[left_foot].orientation * vec3(0, 0, -1), out[right_foot].orientation * vec3(0, 0, -1)};
		keep_apart(out[hip].orientation, root, new_knee, new_ankle, thigh, shin, toes);

		auto change = [&](const std::array<vec3, 2> & k, const std::array<vec3, 2> & a) {
			float res = 0;
			for (int side = 0; side < 2; ++side)
				res = std::max({res, (k[side] - held_from_knee[side] - frame * held_knee[side]).norm(), (a[side] - held_from_ankle[side] - frame * held_foot[side]).norm()});
			return res;
		};
		if (const float changed = change(new_knee, new_ankle); changed > 0.03f * h and dt > 0 and not teleported)
		{
			std::array<vec3, 2> next_knee, next_ankle;
			for (int side = 0; side < 2; ++side)
			{
				next_knee[side] = held_from_knee[side] + 0.97f * (frame * held_knee[side]);
				next_ankle[side] = held_from_ankle[side] + 0.97f * (frame * held_foot[side]);
			}
			keep_apart(out[hip].orientation, root, next_knee, next_ankle, thigh, shin, toes);
			if (change(next_knee, next_ankle) < changed)
			{
				new_knee = next_knee;
				new_ankle = next_ankle;
			}
		}
	}
	if (resting)
	{
		const vec3 right = right_of(facing);
		std::array<vec3, 2> toes;
		for (int side = 0; side < 2; ++side)
		{
			toes[side] = free_ankle[side] * vec3(0, 0, -1);
			const float on_knees = lying or exact ? 0 : smoothstep((-toes[side].dot(facing) - 0.1f) / 0.3f) * (1 - smoothstep(((knee[side] - root[side]).dot(facing) / thigh[side] - 0.12f) / 0.2f));
			if (on_knees > 0)
			{
				const float outwards = (side == 0 ? -1 : 1) * 10 * deg;
				const float down = std::clamp(root[side].y() - ground - 0.032f * h, -0.3f * thigh[side], 0.9f * thigh[side]);
				const vec3 k = root[side] + (facing * std::cos(outwards) + right * std::sin(outwards)) * std::sqrt(thigh[side] * thigh[side] - down * down) - up * down;
				vec3 f = root[side] - facing * 0.03f * h + right * (side == 0 ? -0.012f : 0.012f) * h;
				f.y() = ground + ankle_height * h;
				f = k + safe_normalized(f - k, -facing) * shin[side];
				new_knee[side] = root[side] + safe_normalized(knee[side] + (k - knee[side]) * on_knees - root[side], facing) * thigh[side];
				new_ankle[side] = ankle[side] + (f - ankle[side]) * on_knees;
			}
		}
		const std::array<vec3, 2> start = new_knee;

		const float higher = ankle[1].y() + knee[1].y() - ankle[0].y() - knee[0].y();
		const int over = not lying ? over_side() : current == posture::lying_side ? (lying_side_sign > 0 ? 1 : 0)
		                                                                          : (higher > -0.02f ? 1 : 0);
		const int under = 1 - over;
		const vec3 reference = lying ? up : vec3((up + 0.45f * facing).normalized());
		struct point
		{
			vec3 position;
			float knee, ankle;
			float radius;
		};
		auto at = [&](int side, int part, float t) -> point {
			switch (part)
			{
				case 0:
					t = 0.35f + 0.65f * t;
					return {root[side] + (new_knee[side] - root[side]) * t, t, 0, std::lerp(0.044f, 0.031f, t) * h};
				case 1:
					return {new_knee[side] + (new_ankle[side] - new_knee[side]) * t, 1 - t, t, std::lerp(0.031f, 0.021f, t) * h};
				default:
					return {new_ankle[side] + (toes[side] * (foot_front * t - 0.01f) - up * 0.02f) * h, 0, 1, 0.02f * h};
			}
		};
		auto move = [&](int side, const point & p, const vec3 & movement) {
			const float k = p.knee * p.knee + p.ankle * p.ankle;
			new_knee[side] += movement * (p.knee / k);
			new_ankle[side] += movement * (p.ankle / k);
		};
		for (int iteration = 0; iteration < 24; ++iteration)
		{
			for (int i = 0; i < 3; ++i)
			{
				for (int j = 0; j < 3; ++j)
				{
					const vec3 a = at(under, i, 0).position, u = at(under, i, 1).position - a;
					const vec3 b = at(over, j, 0).position, v = at(over, j, 1).position - b, w = a - b;
					const float uu = u.squaredNorm(), uv = u.dot(v), vv = v.squaredNorm(), uw = u.dot(w), vw = v.dot(w), det = uu * vv - uv * uv;
					float s = det > 1e-7f ? std::clamp((uv * vw - vv * uw) / det, 0.f, 1.f) : 0.5f;
					const float t = std::clamp((uv * s + vw) / vv, 0.f, 1.f);
					s = std::clamp((uv * t - uw) / uu, 0.f, 1.f);
					const point low = at(under, i, s), high = at(over, j, t);
					const float needed = low.radius + high.radius;
					const vec3 between = high.position - low.position;
					vec3 normal = safe_normalized(between, reference);
					float distance = between.norm();
					const vec3 across = u.cross(v);
					const bool crossed = not exact and s > 0.01f and s < 0.99f and t > 0.01f and t < 0.99f and across.norm() > 0.25f * std::sqrt(uu * vv);
					if (crossed)
					{
						const vec3 n = across.normalized() * (across.dot(reference) < 0 ? -1 : 1);
						if (const float d = between.dot(n); d > -0.09f * h)
						{
							normal = n;
							distance = d;
						}
					}
					if (distance >= needed)
						continue;
					const float share = crossed ? 0.12f : 0.5f;
					const vec3 movement = normal * (needed - distance);
					move(under, low, -movement * share);
					move(over, high, movement * (1 - share));
				}
			}
			for (int side = 0; side < 2; ++side)
			{
				new_knee[side].y() = std::max(new_knee[side].y(), std::min(start[side].y(), ground + 0.05f * h) - 0.005f);
				new_knee[side] = root[side] + safe_normalized(new_knee[side] - root[side], facing) * thigh[side];
				new_ankle[side].y() = std::max(new_ankle[side].y(), std::min(ankle[side].y(), ankle_height * h));
				new_ankle[side] = new_knee[side] + safe_normalized(new_ankle[side] - new_knee[side], -up) * shin[side];
			}
		}
	}

	if (lying != fix_lying)
	{
		fix_lying = lying;
		for (int side = 0; side < 2; ++side)
		{
			knee_fix[side] = frame.conjugate() * fix_frame * knee_fix[side];
			foot_fix[side] = frame.conjugate() * fix_frame * foot_fix[side];
		}
	}
	fix_frame = frame;

	for (int side = 0; side < 2; ++side)
	{
		if (held)
		{
			const vec3 for_knee = frame.conjugate() * (new_knee[side] - held_from_knee[side]), for_foot = frame.conjugate() * (new_ankle[side] - held_from_ankle[side]);
			const float amount = dt > 0 ? smoothing(dt, 0.015) : 1, longest = dt > 0 and not teleported ? 5.f * dt : 1;
			held_knee[side] += limit((for_knee - held_knee[side]) * amount, longest);
			held_foot[side] += limit((for_foot - held_foot[side]) * amount, longest);
		}
		else
		{
			knee_fix[side] += held_knee[side];
			foot_fix[side] += held_foot[side];
			held_knee[side] = held_foot[side] = vec3::Zero();
		}
		if (not held)
		{
			const vec3 for_knee = frame.conjugate() * (new_knee[side] - knee[side]), for_foot = frame.conjugate() * (new_ankle[side] - ankle[side]);
			const float amount = dt > 0 ? smoothing(dt, 0.12) : 1, longest = dt > 0 and not teleported ? 1.8f * dt : 1;
			knee_fix[side] += limit((for_knee - knee_fix[side]) * amount, longest);
			foot_fix[side] += limit((for_foot - foot_fix[side]) * amount, longest);
		}
		fixed[side] = std::max((knee_fix[side] + held_knee[side]).norm(), (foot_fix[side] + held_foot[side]).norm()) > 1e-3 or (fixed[side] and fixed_bend[side].dot(last_bend[side]) < 0.9995f) or (held and had_offset[side]);
		if (fixed[side])
			out[left_foot + side].position += frame * (foot_fix[side] + held_foot[side]);
	}
	if (sitting and dt > 0 and not teleported)
	{
		for (int side = 0; side < 2; ++side)
			out[left_foot + side].position.y() = std::max(out[left_foot + side].position.y(), shown_foot[side].y() - 2 * dt);
	}
	const auto remember = [&] {
		for (int side = 0; side < 2; ++side)
		{
			asked_knee[side] = knee[side] - root[side];
			asked_foot[side] = ankle[side] - root[side];
		}
	};
	if (not fixed[0] and not fixed[1])
	{
		remember();
		fixed_bend = last_bend;
		shown_root = root;
		shown_knee = knee;
		shown_foot = ankle;
		shown_ankle = {out[left_foot].orientation, out[right_foot].orientation};
		return;
	}
	if (sitting)
		step_over(out, 0, over_side());
	for (int side = 0; side < 2; ++side)
	{
		auto &k = out[left_knee + side], &f = out[left_foot + side];
		const float t = thigh[side], c = shin[side];
		const vec3 leg = f.position - root[side], axis = safe_normalized(leg, -up);
		const float length = std::clamp(leg.norm(), std::abs(t - c) + 0.03f, t + c);
		f.position = root[side] + axis * length;
		const vec3 wanted = knee[side] + frame * (knee_fix[side] + held_knee[side]) - root[side];
		vec3 bend = safe_normalized(wanted - axis * axis.dot(wanted), last_bend[side]);
		if (const vec3 previous = fixed_bend[side] - axis * axis.dot(fixed_bend[side]); dt > 0 and not teleported and previous.norm() > 0.05)
		{
			const vec3 from = previous.normalized();
			const float limit = 9 * dt;
			bend = Eigen::AngleAxisf(std::clamp(std::atan2(axis.dot(from.cross(bend)), from.dot(bend)), -limit, limit), axis) * from;
		}
		const float along = (t * t - c * c + length * length) / (2 * length), high = std::sqrt(std::max(0.f, t * t - along * along));
		bend = raise_knee(bend, axis, (root[side] + axis * along).y(), high, (lying ? ground : 0.f) + 0.02f * h, fixed_bend[side]);
		fixed_bend[side] = bend;
		k.position = root[side] + axis * along + bend * high;
		if (had_offset[side] and not calibration_pose)
		{
			const auto & most = leg_limits[side];
			auto [bent, open] = thigh_angles(out[hip].orientation, wanted, side);
			bent = std::clamp(turn_next_to(bent, most.bent.middle()), most.bent.lowest - 10 * deg, most.bent.highest + 10 * deg);
			open = std::clamp(open, most.open.lowest - 10 * deg, most.open.highest + 10 * deg);
			vec3 towards = thigh_direction(out[hip].orientation, bent, open, side);
			const bool slowly = dt > 0 and not teleported;
			const float moved_knee = (knee[side] - root[side] - asked_knee[side]).norm(), moved_foot = (ankle[side] - root[side] - asked_foot[side]).norm();
			if (slowly)
				towards = move_thigh(out[hip].orientation, shown_knee[side] - shown_root[side], bent, open, most.bent.middle(), 5 * dt + 1.3f * moved_knee / t, side);
			k.position = root[side] + towards * t;
			towards = human_shin(out[hip].orientation, towards, safe_normalized(f.position - k.position, -up), side, 60 * deg);
			if (slowly)
				towards = turn_towards(safe_normalized(shown_foot[side] - shown_knee[side], towards), towards, 6 * dt + 1.3f * (moved_knee + moved_foot) / c);
			f.position = k.position + towards * c;
			const vec3 straight = safe_normalized(f.position - root[side], axis), out_of_line = k.position - root[side] - straight * straight.dot(k.position - root[side]);
			fixed_bend[side] = safe_normalized(out_of_line + bend * 0.02f * h, bend);
		}
		else if (dt > 0 and not teleported)
		{
			const vec3 body = limit(root[side] - shown_root[side], 0.1);
			k.position = shown_knee[side] + body + limit(k.position - shown_knee[side] - body, 4 * dt);
			if (not had_offset[side])
			{
				f.position = shown_foot[side] + body + limit(f.position - shown_foot[side] - body, 4.5f * dt);
				if (current != posture::standing)
					f.position.y() = std::max(f.position.y(), shown_foot[side].y() - 2 * dt);
			}
		}
		shown_root[side] = root[side];
		shown_knee[side] = k.position;
		shown_foot[side] = f.position;
		k.orientation = basis(root[side] - k.position, fixed_bend[side]);
		if (had_offset[side])
		{
			const vec3 before = safe_normalized(ankle[side] - knee[side], -up), after = safe_normalized(f.position - k.position, before);
			if (before.dot(after) > -0.9f)
				f.orientation = (quat::FromTwoVectors(before, after) * f.orientation).normalized();
			const quat & last = shown_ankle[side];
			if (const float angle = last.angularDistance(f.orientation); dt > 0 and not teleported and angle > 12 * dt)
				f.orientation = last.slerp(12 * dt / angle, f.orientation).normalized();
			shown_ankle[side] = f.orientation;
			continue;
		}
		f.orientation = free_ankle[side];
		limit_ankle(f, k.position);
		shown_ankle[side] = f.orientation;
	}
	remember();
}

void body_solver::ease_legs(std::array<pose, joint_count> & out, float dt)
{
	const quat & pelvis = out[hip].orientation;
	const bool lying = is_lying(current);
	for (int side = 0; side < 2; ++side)
	{
		auto & e = eased[side];
		auto &knee = out[left_knee + side], &foot = out[left_foot + side];
		const vec3 root = leg_root(out[hip], side);
		const float outwards = side == 0 ? -1 : 1, surface = support - lying_height * user_height + 0.022f * user_height;
		auto resting = [&](const vec3 & from, const vec3 & to) {
			const vec3 bone = to - from;
			const float length = bone.norm(), height = std::min(surface - from.y(), 0.9f * length);
			if (not lying or bone.y() >= height or horizontal(bone).norm() < 1e-3f)
				return to;
			return vec3(from + horizontal(bone).normalized() * std::sqrt(length * length - height * height) + up * height);
		};
		const vec3 upper = resting(root, knee.position) - root, lower = resting(root + upper, root + upper + foot.position - knee.position) - root - upper;

		Eigen::Array4f wanted;
		const auto [bent, open] = thigh_angles(pelvis, upper, side);
		const float folded = std::acos(std::clamp(upper.normalized().dot(lower.normalized()), -1.f, 1.f));
		const float known = smoothstep((folded / deg - 4) / 14);
		wanted << bent, open, std::lerp(e.angles[2], thigh_twist(pelvis, upper, lower, side), known), folded;
		const vec3 ankle = ankle_rotation(foot, knee);

		if (had_offset[side] and (lying or leg_smoothing > 0))
		{
			e.active = true;
			e.released = 0;
		}
		else if (e.active)
			e.released += dt;
		const float going_back = lying ? 1.6 : 0.8;
		if (not e.active or e.released > going_back or calibration_pose or dt <= 0)
		{
			e = {.released = 0, .angles = wanted, .ankle = ankle, .thigh = upper.norm(), .shin = lower.norm()};
			continue;
		}

		const float faster = smoothstep((e.released / going_back - 0.3f) / 0.7f);
		const float less = 1 - 2 * leg_smoothing;
		const float held = lying ? 12 * std::pow(2.5f, less) : 50 * std::pow(3.f, less), limit = lying ? std::pow(2.f, less) : 7 * std::pow(3.5f, less);
		const float stiffness = std::lerp(held, std::max(held, 70.f), faster), fastest = std::lerp(limit, std::max(limit, 8.f), faster);
		auto follow = [&](auto & value, auto & speed, const auto & to, float most) {
			const auto difference = (to - value).eval();
			const float distance = difference.matrix().norm(), longest = 2 * most * fastest / stiffness;
			const auto target = (value + difference * (distance > longest ? longest / distance : 1.f)).eval();
			const float decay = std::exp(-stiffness * dt);
			const auto error = (value - target).eval(), step = ((speed + error * stiffness) * dt).eval();
			value = target + (error + step) * decay;
			speed = (speed - step * stiffness) * decay;
		};
		follow(e.angles, e.speed, wanted, 4.f);
		follow(e.ankle, e.ankle_speed, ankle, 4.f);
		const float amount = smoothing(dt, 0.08);
		e.thigh += (upper.norm() - e.thigh) * amount;
		e.shin += (lower.norm() - e.shin) * amount;

		const vec3 thigh = thigh_direction(pelvis, e.angles[0], e.angles[1], side);
		const vec3 front = Eigen::AngleAxisf(outwards * e.angles[2], thigh) * natural_bend(pelvis, thigh);
		knee.position = resting(root, root + thigh * e.thigh);
		foot.position = resting(knee.position, knee.position + (thigh * std::cos(e.angles[3]) - front * std::sin(e.angles[3])) * e.shin);
		knee.orientation = basis(root - knee.position, front);
		const float angle = e.ankle.norm();
		foot.orientation = (shin_frame(foot, knee) * (angle > 1e-4f ? quat(Eigen::AngleAxisf(angle, e.ankle / angle)) : quat::Identity())).normalized();
	}

	const bool held = (had_offset[0] or had_offset[1]) and (eased[0].active or eased[1].active) and dt > 0 and not teleported and not calibration_pose;
	if (not held and std::max({eased_apart[0].norm(), eased_apart[1].norm(), eased_apart[2].norm(), eased_apart[3].norm()}) < 1e-3f)
	{
		eased_apart.fill(vec3::Zero());
		return;
	}
	std::array<vec3, 2> root, knee, ankle, toes;
	std::array<float, 2> thigh, shin;
	for (int side = 0; side < 2; ++side)
	{
		root[side] = leg_root(out[hip], side);
		knee[side] = out[left_knee + side].position;
		ankle[side] = out[left_foot + side].position;
		toes[side] = out[left_foot + side].orientation * vec3(0, 0, -1);
		thigh[side] = (knee[side] - root[side]).norm();
		shin[side] = (ankle[side] - knee[side]).norm();
	}
	auto apart_knee = knee, apart_ankle = ankle;
	if (held)
		keep_apart(pelvis, root, apart_knee, apart_ankle, thigh, shin, toes);
	for (int side = 0; side < 2; ++side)
	{
		auto & knee_push = eased_apart[side];
		auto & ankle_push = eased_apart[2 + side];
		const float amount = dt > 0 ? smoothing(dt, held ? 0.03f : 0.2f) : 1;
		knee_push += (apart_knee[side] - knee[side] - knee_push) * amount;
		ankle_push += (apart_ankle[side] - ankle[side] - ankle_push) * amount;
		if (std::max(knee_push.norm(), ankle_push.norm()) < 1e-4f)
			continue;
		auto &k = out[left_knee + side], &f = out[left_foot + side];
		const vec3 old_shin = ankle[side] - knee[side];
		const vec3 front = k.orientation * vec3(0, 0, -1), before = (root[side] - knee[side]).normalized();
		k.position = root[side] + safe_normalized(knee[side] + knee_push - root[side], -before) * thigh[side];
		f.position = k.position + safe_normalized(ankle[side] + ankle_push - k.position, -up) * shin[side];
		const vec3 after = (root[side] - k.position).normalized();
		k.orientation = basis(after, quat::FromTwoVectors(before, after) * front);
		f.orientation = (quat::FromTwoVectors(old_shin, f.position - k.position) * f.orientation).normalized();
	}
}

body_solver::vec3 body_solver::shoulder_position(const vec3 & neck, const quat & chest, int side) const
{
	const float sign = side == 0 ? -1 : 1;
	return neck + chest * vec3(sign * shoulder_half_width, -shoulder_below_neck + 0.022f * shoulder_lift[side], -0.012f * shoulder_lift[side]) * user_height;
}

void body_solver::place_arms(const input & in, float dt, std::array<pose, joint_count> & out)
{
	const float upper = upper_arm_length * user_height;
	const float fore = forearm_length * user_height;
	const quat & frame = out[chest].orientation;
	const vec3 neck = out[hip].position + (out[chest].position - frame * vec3::Zero() - out[hip].position) / chest_fraction;

	for (int side = 0; side < 2; ++side)
	{
		const float sign = side == 0 ? -1 : 1;
		vec3 shoulder = shoulder_position(neck, frame, side);
		const bool seen = in.hands[side] and not calibration_pose;
		vec3 hand = seen ? in.hands[side]->position : vec3(shoulder + frame * vec3(sign * 0.05, -0.3, -0.08) * user_height);

		const float lifted = calibration_pose ? 0 : smoothstep((hand - shoulder).dot(frame * up) / (0.28f * user_height));
		shoulder_lift[side] += (lifted - shoulder_lift[side]) * (teleported ? 1 : smoothing(dt, 0.1));
		shoulder = shoulder_position(neck, frame, side);
		if (calibration_pose)
			hand = shoulder + frame * vec3(sign * 0.995f * (upper + fore), 0, 0);

		const vec3 arm = hand - shoulder;
		const vec3 axis = safe_normalized(arm, frame * vec3(0, -1, 0));
		const float length = std::clamp(arm.norm(), std::abs(fore - upper) + 0.05f, (upper + fore) * 0.995f);

		const float high = shoulder_lift[side];
		const float inwards = smoothstep((shoulder_half_width - sign * (frame.conjugate() * (hand - neck)).x() / user_height) / 0.12f) * (1 - high);
		const float open = smoothstep((sign * axis.dot(frame * vec3::UnitX()) - 0.45f) / 0.45f);
		vec3 hint = frame * vec3(sign * (0.32f + 0.5f * high + 0.9f * inwards), -1 + 0.92f * open, 0.4f - 0.2f * high - 0.3f * inwards + 1.0f * open);
		const bool crawling = current == posture::all_fours;
		const vec3 from_head = frame.conjugate() * (hand - (in.head.position + in.head.orientation * vec3(0, 0, 0.045) * user_height)) / user_height;
		const float near_head = seen and not crawling ? smoothstep((0.19f - from_head.norm()) / 0.06f) : 0;
		if (near_head > 0)
		{
			const float over = std::max(smoothstep((from_head.y() - 0.01f) / 0.06f), smoothstep((from_head.z() - 0.01f) / 0.07f));
			vec3 beside = frame * vec3(sign * std::lerp(0.6f, 1.f, over), std::lerp(-0.8f, 0.1f, over), std::lerp(-0.3f, -0.8f, over)).normalized();
			const vec3 forearm = in.hands[side]->orientation * vec3(0, 0.87, 0.5);
			beside += 0.6f * (forearm - axis * axis.dot(forearm));
			hint = hint.normalized() * (1 - near_head) + beside.normalized() * near_head;
		}
		if (crawling)
		{
			const float low = smoothstep((0.4f - neck.y() / user_height) / 0.24f);
			hint = right_of(facing) * sign * std::lerp(0.3f, 1.f, low) - facing * std::lerp(0.75f, 0.12f, low) + up * std::lerp(-0.35f, 0.3f, low);
		}
		if (in.joints and not calibration_pose and not crawling and not in.feet[side])
		{
			const vec3 seen = in.joints->elbow[side] - in.joints->shoulder[side];
			const vec3 away = seen - axis * axis.dot(seen);
			if (away.norm() > 0.03)
				hint = hint.normalized() * std::lerp(0.3f * hint.norm(), 1.f, near_head) + away.normalized() * (1 - 0.8f * near_head);
		}
		elbow_hint[side] = safe_normalized(elbow_hint[side] + (hint.normalized() - elbow_hint[side]) * (teleported ? 1 : smoothing(dt, 0.08)), hint);
		vec3 bend = safe_normalized(elbow_hint[side] - axis * axis.dot(elbow_hint[side]), axis.unitOrthogonal());

		const float along = (upper * upper - fore * fore + length * length) / (2 * length);
		const float away = std::sqrt(std::max(0.f, upper * upper - along * along));
		if (crawling)
			bend = raise_knee(bend, axis, (shoulder + axis * along).y(), away, 0.025f * user_height, elbow_hint[side]);
		auto & elbow = out[left_elbow + side];
		elbow.position = shoulder + axis * along + bend * away;
		const vec3 to_shoulder = shoulder - elbow.position;
		elbow.orientation = basis(to_shoulder, axis.cross(bend).cross(to_shoulder));
		const vec3 moved = hand - last_palm[side];
		const bool appeared = calibration_pose or moved.norm() > 0.1;
		limit_speed(elbow, left_elbow + side, appeared ? vec3(vec3::Zero()) : moved, appeared ? 8 : 3, dt);
		last_palm[side] = hand;
	}
}

void body_solver::push(const input & in, float dt, std::array<pose, joint_count> & out, result & res)
{
	for (int side = 0; side < 2; ++side)
	{
		if (not in.push or not is_lying(current) or not in.hands[side] or in.feet[side] or calibration_pose)
		{
			contacts[side] = {.inside = true, .pushing = false};
			if (in.hands[side])
				last_hand[side] = in.hands[side]->position;
			hand_speed[side] = vec3::Zero();
			continue;
		}
		const vec3 hand = in.hands[side]->position, hand_step = hand - last_hand[side] - velocity * dt;
		if (dt > 0)
			hand_speed[side] += ((hand - last_hand[side]) / dt - velocity - hand_speed[side]) * smoothing(dt, 0.05);
		last_hand[side] = hand;

		constexpr float radius = 0.175;
		auto & state = contacts[side];
		const vec3 away = out[hip].position - hand;
		const float distance = away.norm();
		if (distance > radius + 0.02)
		{
			state = {};
			continue;
		}
		if (not state.inside)
		{
			const bool rests = -away.y() > 0.7f * distance or -away.dot(out[hip].orientation * up) > 0.6f * distance;
			state = {.inside = true, .pushing = hand_speed[side].dot(away) > 0.1f * distance and not rests};
		}
		const float depth = radius - distance;
		if (not state.pushing or depth <= 0 or distance < 0.01)
			continue;

		res.touch[side] = std::max(res.touch[side], std::clamp(0.25f + depth / 0.02f, 0.f, 1.f));
		const vec3 slide = horizontal(away * (0.5f * std::clamp(hand_step.dot(away) / distance, 0.f, depth) / distance));
		anchor += slide;
		hip_push += slide;
		const vec3 towards = safe_normalized(horizontal(anchor - neck_position(in.head)), feet_direction);
		const float turned = yaw_between(feet_direction, towards);
		realigned = std::remainder(realigned + turned, 2 * std::numbers::pi_v<float>);
		feet_direction = towards;
		hip_bent = std::clamp(hip_bent - 0.8f * turned, -25 * deg, 25 * deg);
	}
}

body_solver::result body_solver::update(const input & in)
{
	const float head_height = in.head.position.y();
	const bool first = last_time == 0;
	const float dt = first ? 0 : std::clamp((in.time - last_time) * 1e-9f, 0.f, 0.1f);

	if (first)
		last_head_height = slow_head_height = head_height;
	if (dt > 0)
		vertical_speed += ((head_height - last_head_height) / dt - vertical_speed) * smoothing(dt, 0.1);
	if (dt > 0 or first)
	{
		last_time = in.time;
		last_head_height = head_height;
	}

	leg_stretch = std::clamp(in.leg_stretch, 0.f, 1.f);
	leg_smoothing = std::clamp(in.leg_smoothing, 0.f, 1.f);
	learn_height(head_height, dt);
	watch_movement(in, dt);
	watch_back(in, dt);
	update_posture(in);
	const bool lying = is_lying(current);

	result res;
	auto & out = res.joints;

	std::array<pose, 2> targets;
	if (calibration_pose)
	{
		calibration_torso(in, dt, out);
		targets = {out[left_foot], out[right_foot]};
	}
	else
	{
		update_torso(in, dt, out);
		idle_time += dt;
		targets = feet_targets(out[hip], balance);
		auto mix = [](const pose & a, const pose & b, float t) { return pose{a.position + (b.position - a.position) * t, a.orientation.slerp(t, b.orientation).normalized()}; };
		if (lying)
		{
			if (reclined > 0.97)
			{
				seat_kind = support > 0.17f * user_height ? posture::chair : posture::floor;
				seat_feet_known = false;
			}
			else if (not seat_feet_known)
			{
				seat_feet = feet_as(seat_kind, feet_direction, out[hip], balance);
				seat_feet_known = true;
			}
			if (const float amount = rolling * smoothstep((std::abs(roll) - 18 * deg) / (52 * deg)); amount > 0.001f)
			{
				const float angle = std::abs(std::remainder(lying_angle(current) + roll, 2 * std::numbers::pi_v<float>));
				const auto next = current == posture::lying_side ? (angle < std::numbers::pi_v<float> / 2 ? posture::lying_back : posture::lying_front) : posture::lying_side;
				const float sign = lying_side_sign;
				if (next == posture::lying_side)
					lying_side_sign = std::sin(lying_angle(current) + roll) > 0 ? 1 : -1;
				const auto rolled = feet_as(next, feet_direction, out[hip], balance);
				lying_side_sign = sign;
				for (int side = 0; side < 2; ++side)
					targets[side] = mix(targets[side], rolled[side], amount);
			}
			for (int side = 0; side < 2; ++side)
			{
				if (seat_feet_known)
					targets[side] = mix(seat_feet[side], targets[side], reclined);
				out[left_foot + side] = targets[side];
				steps[side] = {.current = targets[side]};
			}
		}
		else if (current == posture::all_fours)
		{
			for (int side = 0; side < 2; ++side)
			{
				out[left_foot + side] = targets[side];
				steps[side] = {.current = targets[side]};
			}
		}
		else
		{
			if (leap.in_air)
			{
				for (int side = 0; side < 2; ++side)
				{
					auto & foot = steps[side];
					const vec3 movement = horizontal(targets[side].position - foot.current.position);
					foot.current.position = horizontal(foot.current.position + movement * smoothing(dt, 0.09)) + vec3(0, foot.current.position.y() + (targets[side].position.y() - foot.current.position.y()) * smoothing(dt, 0.06), 0);
					foot.current.orientation = foot.current.orientation.slerp(smoothing(dt, 0.12), targets[side].orientation).normalized();
					foot.duration = 0;
					foot.lift = 0;
				}
			}
			walk(targets, in.time, dt, out);
			for (int side = 0; side < 2; ++side)
			{
				auto & foot = out[left_foot + side];
				const float tuck = leap.tuck * (side == 0 ? 1.f : 0.8f);
				foot.position += vec3(0, jump + 0.055f * user_height * tuck, 0) - facing * 0.045f * user_height * tuck;
				if (leap.toes > 0.001f)
					foot.orientation = (foot.orientation * quat(Eigen::AngleAxisf(-leap.toes, vec3::UnitX()))).normalized();
			}
			if ((current == posture::chair or current == posture::floor) and reclined > 0.005)
			{
				const vec3 away = horizontal(anchor - neck_position(in.head));
				const auto down = feet_as(lying_guess, away.norm() > 0.1f * user_height ? vec3(away.normalized()) : facing, out[hip], balance);
				for (int side = 0; side < 2; ++side)
					targets[side] = out[left_foot + side] = mix(out[left_foot + side], down[side], reclined);
			}
		}
	}

	const quat frame = body_frame();
	std::array<bool, 2> changed{};
	std::array<float, 2> stretch{};
	std::array<vec3, 2> knee_directions;
	for (int side = 0; side < 2; ++side)
	{
		auto & foot = out[left_foot + side];
		stretch[side] = lying ? 1.f : 1.12f;
		if (calibration_pose)
			knee_directions[side] = facing;
		else if (lying)
		{
			const vec3 front = out[hip].orientation * vec3(0, 0, -1);
			knee_directions[side] = current == posture::lying_front ? vec3(-up - 0.3 * feet_direction) : vec3(front - 0.2 * feet_direction);
		}
		else if (current == posture::standing)
		{
			knee_directions[side] = facing + 0.6 * safe_normalized(horizontal(foot.orientation * vec3(0, 0, -1)), facing) + 0.2 * up;
			knee_directions[side] += right_of(facing) * (side == 0 ? -1.f : 1.f) * dance.stance * (dance.deep ? 1.1f : 0.45f);
		}
		else
			knee_directions[side] = seated_knee(side);

		const auto known = posed_knee(side);
		exact_knee[side] = known.has_value();
		if (known)
			knee_directions[side] = current != posture::all_fours ? *known : vec3(knees[side].current + 0.034f * user_height * up - (leg_root(out[hip], side) + targets[side].position) / 2);

		const auto & hand = in.feet[side];
		changed[side] = had_offset[side] != hand.has_value();
		had_offset[side] = hand.has_value();
		if (hand)
		{
			if (changed[side])
			{
				foot_turn[side] = quat::Identity();
				start_ankle[side] = first ? vec3(vec3::Zero()) : ankle_rotation(last_result[left_foot + side], last_result[left_knee + side]);
				start_twist[side] = first ? 0 : thigh_twist(last_result[hip].orientation, last_result[left_knee + side].position - leg_root(last_result[hip], side), last_result[left_foot + side].position - last_result[left_knee + side].position, side);
				start_shin[side] = first ? vec3(-up) : vec3(frame.conjugate() * safe_normalized(last_result[left_foot + side].position - last_result[left_knee + side].position, -up));
				shown_shin[side] = start_shin[side];
				shown_stretch[side] = 1;
				shown_thigh[side] = first ? vec3(-up) : vec3(frame.conjugate() * safe_normalized(last_result[left_knee + side].position - leg_root(last_result[hip], side), -up));
			}
			if (start_position[side] != hand->start.position)
			{
				start_frame[side] = frame;
				start_position[side] = hand->start.position;
			}
			const quat to_start = start_frame[side].conjugate(), to_current = frame.conjugate();
			const vec3 movement = to_current * hand->current.position - to_start * hand->start.position;
			quat rotation = (to_current * hand->current.orientation) * (to_start * hand->start.orientation).conjugate();
			if (changed[side] ? rotation.w() < 0 : rotation.dot(hand_turn[side]) < 0)
				rotation.coeffs() = -rotation.coeffs();
			hand_turn[side] = rotation;
			foot_turn[side] = foot_turn[side].slerp(smoothing(dt, 0.06), lying ? quat::Identity().slerp(0.4f, soften(rotation)) : soften(rotation)).normalized();

			foot = targets[side];
			const quat turned = (frame * foot_turn[side] * to_current).normalized();
			if (in.legs == leg_control::foot)
				foot.position += frame * movement * in.feet_reach;
			else
				take_knee(in, out[hip], side, foot, knee_directions[side], stretch[side], frame * movement * in.feet_reach, turned);
			foot.position.y() = std::max(foot.position.y(), 0.02f * user_height);
			foot.orientation = (turned * foot.orientation).normalized();
			if (in.legs == leg_control::foot)
				knee_directions[side] += 0.8 * (foot.orientation * vec3(0, 0.3, -1));
			if (in.legs != leg_control::knee)
				stretch[side] = 1.35;
			steps[side] = {.current = foot};
		}
		else if (changed[side] and not lying and not calibration_pose)
		{
			auto & step = steps[side];
			step = {
			        .current = last_result[left_foot + side],
			        .from = last_result[left_foot + side],
			        .to = targets[side],
			        .start = in.time,
			        .duration = 300 * ms,
			};
			foot = step.current;
		}
	}

	if (not lying and not calibration_pose)
	{
		for (int side = 0; side < 2; ++side)
		{
			if (in.feet[side] ? in.legs != leg_control::foot : current != posture::standing)
				continue;
			const float sign = side == 0 ? -1 : 1;
			auto & direction = knee_directions[side];
			const float inwards = -sign * (out[left_foot + side].position - out[hip].position).dot(right_of(facing)) / user_height;
			direction = Eigen::AngleAxisf(sign * 30 * deg * smoothstep(inwards / 0.11f), up) * direction;
			if (in.feet[side])
			{
				if (const vec3 flat = horizontal(direction); flat.norm() > 0.2)
				{
					const float yaw = sign * yaw_between(facing, flat);
					const float allowed = std::clamp(yaw, -50 * deg, 35 * deg);
					direction = Eigen::AngleAxisf(sign * (allowed - yaw), up) * direction;
				}
			}
		}
	}

	for (int side = 0; side < 2; ++side)
	{
		if (not in.feet[side])
			continue;
		human_leg(out[hip], side, out[left_foot + side], knee_directions[side], stretch[side], in.legs == leg_control::foot, changed[side], dt);
		steps[side] = {.current = out[left_foot + side]};
	}

	if (blend_requested or feet_blend_requested)
	{
		for (int i: {hip, chest, left_foot, right_foot})
		{
			if (not first and (blend_requested or i == left_foot or i == right_foot))
				blends[i].begin(last_result[i], out[i], in.time, (blend_requested or (lying and lying_since < changed_at) ? 600 : 900) * ms);
		}
	}
	if (sweep_requested and not first and not in.feet[0] and not in.feet[1])
	{
		sweep.start = in.time;
		for (int side = 0; side < 2; ++side)
		{
			const float sign = side == 0 ? -1 : 1;
			const pose &foot = last_result[left_foot + side], &knee = last_result[left_knee + side];
			const vec3 from_hip = horizontal(foot.position - last_result[hip].position);
			sweep.angle[side] = std::atan2(sign * from_hip.dot(right_of(facing)), from_hip.dot(facing));
			sweep.distance[side] = from_hip.norm();
			sweep.height[side] = foot.position.y();
			sweep.ankle[side] = ankle_rotation(foot, knee);
			sweep.knee[side] = knee_hint[side];
			blends[left_foot + side].duration = 0;
		}
	}
	else if (sweep_requested or blend_requested or feet_blend_requested or in.feet[0] or in.feet[1])
		sweep.start = 0;
	sweep_requested = blend_requested = feet_blend_requested = false;
	for (int side = 0; side < 2; ++side)
	{
		if (changed[side] and not first and (in.feet[side] or lying))
			blends[left_foot + side].begin(last_result[left_foot + side], out[left_foot + side], in.time, 300 * ms);
	}
	for (int i: {hip, chest, left_foot, right_foot})
		out[i] = blends[i].apply(out[i], in.time);
	const float swept = sweep.start ? std::min(1.f, (in.time - sweep.start) * 1e-9f / (1 + 0.6f * body_smoothing)) : 1.f;
	if (swept >= 1)
		sweep.start = 0;
	for (int side = 0; swept < 1 and side < 2; ++side)
	{
		const float sign = side == 0 ? -1 : 1, t = smoothstep(swept);
		auto & foot = out[left_foot + side].position;
		const vec3 to = horizontal(foot - out[hip].position), outwards = sign * right_of(facing);
		auto side_angle = [](float a) { return a < -std::numbers::pi_v<float> / 2 ? a + 2 * std::numbers::pi_v<float> : a; };
		const float a = std::lerp(side_angle(sweep.angle[side]), side_angle(std::atan2(to.dot(outwards), to.dot(facing))), t);
		const float distance = std::min(std::lerp(sweep.distance[side], to.norm(), t), std::lerp(0.33f * user_height, 1.f, std::pow(std::abs(2 * t - 1), 2.f)));
		const float height = std::lerp(std::lerp(sweep.height[side], std::min(sweep.height[side], 0.05f * user_height), smoothstep(3 * t)), foot.y(), smoothstep(2.5f * t - 1.5f));
		foot = horizontal(out[hip].position) + (facing * std::cos(a) + outwards * std::sin(a)) * distance + vec3(0, height, 0);
		const vec3 middle = facing + 0.7f * outwards + 0.1f * up;
		knee_directions[side] = t < 0.5f ? vec3(sweep.knee[side] + (middle - sweep.knee[side]) * 2 * t) : vec3(middle + (safe_normalized(knee_directions[side], middle) - middle) * (2 * t - 1));
	}
	for (int side = 0; side < 2; ++side)
	{
		if (not in.feet[side])
			limit_speed(out[left_foot + side], left_foot + side, vec3::Zero(), 3.4 + 1.6 * velocity.norm(), dt);
	}
	if (not lying and rose_at and in.time - rose_at < 1200 * ms and not in.feet[0] and not in.feet[1] and current != posture::all_fours)
	{
		auto &left = out[left_foot].position, &right = out[right_foot].position;
		const vec3 aside = right_of(facing) * ((left - right).dot(right_of(facing)) > 0 ? 1 : -1);
		if (const float d = foot_distance(out[left_foot], out[right_foot]), gap = foot_gap * user_height; d < gap and std::abs(left.y() - right.y()) < 0.055f * user_height)
		{
			const vec3 movement = limit(aside * (gap - d) / 2, 2.f * dt);
			left += movement;
			right -= movement;
		}
	}
	if (not lying and not calibration_pose and current != posture::all_fours and not(in.feet[0] and in.feet[1]))
		step_over(out, dt, in.feet[0].has_value() != in.feet[1].has_value() ? (in.feet[0] ? 0 : 1) : current == posture::standing ? -1 : over_side());

	for (int side = 0; side < 2; ++side)
	{
		const vec3 target = safe_normalized(knee_directions[side], facing);
		knee_hint[side] = first ? target : safe_normalized(knee_hint[side] + (target - knee_hint[side]) * smoothing(dt, lying ? 0.2 : 0.1), target);
	}
	place_legs(out, knee_hint, lying ? support - lying_height * user_height : std::min(0.f, out[left_foot].position.y() - ankle_height * user_height), stretch, dt);
	for (int side = 0; swept < 1 and side < 2; ++side)
	{
		pose wanted = out[left_foot + side];
		wanted.orientation = targets[side].orientation;
		human_ankle(wanted, out[left_knee + side], side);
		const vec3 to = ankle_rotation(wanted, out[left_knee + side]), rotation = sweep.ankle[side] + (to - sweep.ankle[side]) * smoothstep((swept - 0.45f) / 0.55f);
		const float angle = rotation.norm();
		out[left_foot + side].orientation = (shin_frame(out[left_foot + side], out[left_knee + side]) * (angle > 1e-4f ? quat(Eigen::AngleAxisf(angle, rotation / angle)) : quat::Identity())).normalized();
		const quat & last = last_result[left_foot + side].orientation;
		if (const float turned = last.angularDistance(out[left_foot + side].orientation); dt > 0 and turned > 9 * dt)
			out[left_foot + side].orientation = last.slerp(9 * dt / turned, out[left_foot + side].orientation).normalized();
	}
	place_arms(in, dt, out);

	const auto simple = out;
	untangle_legs(out, dt);
	ease_legs(out, dt);
	for (int i: {left_knee, right_knee, left_foot, right_foot})
	{
		const float under = std::max(0.f, 0.008f * user_height - out[i].position.y());
		out[i].position.y() += under * (1 - smoothstep((under - 0.05f) / 0.12f));
	}
	remember_sides(out);

	push(in, dt, out, res);

	res.posture = current;
	res.dancing = dance.armed;
	last_result = simple;
	return res;
}

std::string body_solver::describe(const input & in) const
{
	const auto r = in.head.orientation.toRotationMatrix();
	const vec3 neck = neck_position(in.head);
	float hands = NAN;
	if (in.hands[0] and in.hands[1])
		hands = (in.hands[0]->position.y() + in.hands[1]->position.y()) / 2 - in.head.position.y();
	char text[320];
	snprintf(text, sizeof(text), "head %.2f m (%.0f %%), looks %.2f, tilt %.2f, crown %.2f, hands %.2f, back %.2f of %.2f m, sides %.2f %.2f %.2f, fell %.1f%s", in.head.position.y(), 100 * in.head.position.y() / (user_height * eye_height), -r(1, 2), r(1, 0), r(1, 1), hands, (stood_at - neck).dot(facing), moved_back(neck, 2000 * ms), side_score[0], side_score[1], side_score[2], fell_forward, in.joints ? (in.joints->reliable ? ", skeleton" : ", skeleton without floor") : "");
	return text;
}
}
