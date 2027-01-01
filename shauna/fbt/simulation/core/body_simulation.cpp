#include "shauna/fbt/simulation/core/body_simulation.h"

#include "shauna/fbt/simulation/core/log.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace
{
glm::vec3 to_glm(const Eigen::Vector3f & v)
{
	return {v.x(), v.y(), v.z()};
}

glm::quat to_glm(const Eigen::Quaternionf & q)
{
	return {q.w(), q.x(), q.y(), q.z()};
}

shauna::fbt::simulation::body_solver::pose to_eigen(const shauna::fbt::simulation::hand_to_foot::transform & t)
{
	const auto & [p, q] = t;
	return {
	        .position = {p.x, p.y, p.z},
	        .orientation = Eigen::Quaternionf(q.w, q.x, q.y, q.z).normalized(),
	};
}

bool is_valid(const std::optional<shauna::fbt::simulation::body_solver::pose> & p)
{
	return p and p->position.allFinite() and p->orientation.coeffs().allFinite() and p->orientation.norm() > 0.5f;
}
}

namespace shauna::fbt::simulation
{
body_simulation::body_simulation(std::filesystem::path recordings, const std::filesystem::path & saves) :
        recordings(std::move(recordings)), saves(saves)
{
	poses.load(saves, {});
	using enum body_posture;
	log_info("poses.count", poses.count(chair), poses.count(body_posture::floor), poses.count(lying_back), poses.count(lying_front), poses.count(lying_side), poses.count(all_fours));
	if (not saves.empty())
		log_info("poses.standable");
}

void body_simulation::apply(const settings & next)
{
	const settings previous = std::exchange(current, next);
	const bool first = not std::exchange(applied, true);
	if (first or previous.language != next.language)
		set_language(next.language);

	solver.set_posture(next.posture);
	solver.set_height(next.user_height);
	if (not first and previous.push_body and not next.push_body)
		solver.reset_pushes();

	if (first or next.poses != previous.poses)
		choose_poses(true);

	if (next.floor and (first or next.floor != previous.floor))
	{
		set_floor(*next.floor);
		finder.set_by_hand();
	}
	else if (not next.floor and previous.floor)
		finder.forget();
	move_floor();

	if (next.record != recorder.active())
		record(next.record);
}

void body_simulation::load_poses(const std::filesystem::path & directory)
{
	std::error_code ec;
	std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> files;
	for (auto it = std::filesystem::directory_iterator(directory, ec); not ec and it != std::filesystem::directory_iterator(); it.increment(ec))
	{
		const auto extension = it->path().extension();
		if (extension != ".json" and extension != ".txt")
			continue;
		std::error_code gone;
		const auto time = it->last_write_time(gone);
		if (not gone and it->file_size(gone) < 1024 * 1024 and not gone)
			files.emplace_back(it->path(), time);
	}
	std::ranges::sort(files);
	if (files == pose_files)
		return;
	pose_files = files;

	from_files.clear();
	for (const auto & [path, _]: files)
	{
		const auto name = platform::to_show(path.filename());
		try
		{
			std::ifstream file(path, std::ios::binary);
			for (auto & pose: custom_pose::read(std::string{std::istreambuf_iterator<char>(file), {}}))
			{
				log_info("poses.custom", pose.title, posture_name(pose.posture), pose.animated() ? format_text("poses.custom_animated", pose.frames.size(), pose.duration()) : std::string());
				from_files.push_back(std::move(pose));
			}
		}
		catch (const std::exception & e)
		{
			log_warning("poses.custom_wrong", name, std::string(e.what()));
		}
	}
	if (applied)
		choose_poses(false);
}

void body_simulation::choose_poses(bool warn)
{
	const auto posture_now = solver.current_posture();
	const auto before = poses.get(posture_now == body_posture::standing ? body_posture::chair : posture_now);
	const auto known_height = poses.user_height;
	poses.load(saves, {});
	poses.user_height = known_height;
	custom.clear();

	auto add = [&](custom_pose pose) {
		const auto titles = poses.titles(pose.posture);
		const auto title = pose.title;
		for (int i = 2; std::ranges::find(titles, pose.title) != titles.end(); ++i)
			pose.title = title + " (" + std::to_string(i) + ")";
		poses.add(pose.posture, pose.frames[0].pose);
		auto first = pose.frames[0].pose;
		first.title = pose.title;
		poses.replace(pose.posture, titles.size(), first);
		custom.push_back({std::move(pose), titles.size()});
		return titles.size();
	};
	for (const auto & pose: from_files)
		add(pose);

	for (const auto & [posture, title]: current.poses)
	{
		if (custom_pose::has_code(title))
		{
			try
			{
				auto pose = custom_pose::from_code(title);
				if (pose.posture == posture)
					poses.select(posture, add(std::move(pose)));
				else if (warn)
					log_warning("poses.other_posture", pose.title, posture_name(pose.posture), posture_name(posture));
			}
			catch (const std::exception & e)
			{
				if (warn)
					log_warning("poses.custom_wrong", "settings.json", std::string(e.what()));
			}
			continue;
		}
		const auto titles = poses.titles(posture);
		if (const auto it = std::ranges::find(titles, title); it != titles.end())
			poses.select(posture, it - titles.begin());
		else if (warn)
			log_warning("poses.unknown", title, posture_name(posture));
	}

	if (posture_now == body_posture::standing)
		return;
	const auto & after = poses.get(posture_now);
	if (before.title != after.title or before.feet[0].position != after.feet[0].position or before.feet[1].position != after.feet[1].position)
	{
		solver.pose_changed();
		animated_posture = body_posture::automatic;
	}
}

bool body_simulation::uses_custom_pose() const
{
	const auto posture = solver.current_posture();
	return posture != body_posture::standing and std::ranges::any_of(custom, [&](const auto & i) { return i.pose.posture == posture and i.index == poses.index(posture); });
}

void body_simulation::animate(int64_t now)
{
	const float dt = std::clamp((now - std::exchange(animated_at, now)) * 1e-9f, 0.f, 0.1f);
	const auto posture = solver.current_posture();
	if (posture != std::exchange(animated_posture, posture))
		animation_start = now;
	solver.follow_pose = 0;
	if (posture == body_posture::standing)
		return;
	for (const auto & [pose, index]: custom)
	{
		if (pose.posture != posture or index != poses.index(posture) or not pose.animated())
			continue;
		auto frame = pose.at((now - animation_start) * 1e-9f);
		frame.title = pose.title;
		poses.replace(posture, index, std::move(frame));
		solver.follow_pose = std::max(1 - std::exp(-dt / 0.035f), 1e-6f);
	}
}

void body_simulation::set_feet_active(uint8_t active)
{
	active &= 3;
	if (active == feet_mask)
		return;
	feet_mask = active;
	feet.set_active(active);
	log_info(std::array{"feet.none", "feet.left", "feet.right", "feet.both"}[active]);
}

float body_simulation::known_height() const
{
	return current.user_height > 0 ? current.user_height : poses.user_height.value_or(0);
}

void body_simulation::set_floor(float height)
{
	finder.set(std::clamp(height, -5.f, 5.f));
	move_floor();
}

void body_simulation::move_floor()
{
	const float height = finder.floor() + current.bed_raise();
	if (height == floor_)
		return;
	solver.move_floor(height - floor_);
	floor_ = height;
}

void body_simulation::calibrate(float eyes, int64_t now)
{
	++calibrations_;
	const float height = known_height();
	const float before = finder.floor();
	const auto outcome = finder.calibrate(eyes, height, now);
	const float after = finder.floor();
	solver.leave_seat();
	switch (outcome)
	{
		case floor_finder::outcome::kept:
			solver.reset_pushes();
			set_floor(after);
			log_info("floor.kept", after);
			break;
		case floor_finder::outcome::moved:
			set_floor(after);
			solver.calibrate(eyes - after);
			log_info("floor.calibrated", eyes, height, before, after);
			break;
		case floor_finder::outcome::unknown_height:
			solver.calibrate(eyes - before);
			log_warning("floor.unknown_height");
			break;
	}
}

void body_simulation::watch_tpose(const input & in)
{
	if (in.head and asked_calibration.exchange(false))
		calibrate(in.head->position.y(), in.time);

	std::optional<tpose_detector::phase> phase;
	tpose_detector::input seen;
	if (feet_mask or not current.tpose_calibration)
		phase = tpose.reset();
	else
	{
		if (in.head)
			seen.head = {to_glm(in.head->position), to_glm(in.head->orientation)};
		if (in.hands[0])
			seen.left = to_glm(in.hands[0]->position);
		if (in.hands[1])
			seen.right = to_glm(in.hands[1]->position);
		phase = tpose.update(seen, in.time);
	}
	if (not phase)
		return;
	calibration_pose = *phase != tpose_detector::phase::none;
	if (*phase == tpose_detector::phase::held)
		calibrate(in.head->position.y(), in.time);
}

void body_simulation::watch_feet(input & in)
{
	if (not feet_mask)
		return;
	std::vector<tracking_pose> devices;
	auto add = [&](device_id id, const std::optional<pose> & p) {
		if (not p)
			return;
		const auto & v = p->position;
		const auto & q = p->orientation;
		devices.push_back({
		        .pose = {.orientation = {q.x(), q.y(), q.z(), q.w()}, .position = {v.x(), v.y(), v.z()}},
		        .linear_velocity = {},
		        .angular_velocity = {},
		        .device = id,
		        .flags = pose_flags::orientation_valid | pose_flags::position_valid,
		});
	};
	add(device_id::HEAD, in.head);
	add(device_id::LEFT_GRIP, in.hands[0]);
	add(device_id::RIGHT_GRIP, in.hands[1]);
	if (feet.process(devices, hands_still))
		feet_time = in.time;
	for (const auto & i: devices)
	{
		const int side = i.device == device_id::RIGHT_GRIP;
		if (i.device != device_id::HEAD and hands_still >> side & 1)
			in.hands[side] = to_eigen(hand_to_foot::transform{hand_to_foot::to_vec(i.pose.position), hand_to_foot::to_quat(i.pose.orientation)});
	}
}

void body_simulation::watch_floor(int64_t now)
{
	const auto & q = head->orientation;
	const float forward = -2 * (q.y() * q.z() - q.w() * q.x());
	const float right = 2 * (q.x() * q.y() + q.w() * q.z());
	const float before = finder.floor();
	if (const auto found = finder.watch(head->position.y(), forward, right, known_height(), now))
	{
		set_floor(*found);
		log_info("floor.impossible", head->position.y() - before, before, *found);
	}
}

void body_simulation::record(bool enabled)
{
	if (not enabled)
	{
		log_info("recording.ended", recorder.seconds());
		recorder.end();
		return;
	}
	std::string text = "height " + std::to_string(solver.height()) + " hip_motion " + std::to_string(current.hip_motion) + " feet_reach " + std::to_string(current.feet_reach) + " legs " + std::to_string(int(current.legs)) + " twerk " + std::to_string(current.twerk) + " push " + std::to_string(current.push_body) + " all_fours " + std::to_string(current.detect_all_fours) + " lying_front " + std::to_string(current.detect_lying_front) + " leg_stretch " + std::to_string(current.leg_stretch) + " body_smoothing " + std::to_string(current.body_smoothing) + " leg_smoothing " + std::to_string(current.leg_smoothing);
	using enum body_posture;
	for (auto posture: {chair, body_posture::floor, lying_back, lying_front, lying_side, all_fours})
		text += " | " + poses.get(posture).title;
	const auto path = recorder.begin(recordings, text);
	if (path.empty())
		log_warning("recording.failed", platform::to_show(recordings));
	else
		log_info("recording.started", platform::to_show(path));
}

std::optional<body_simulation::output> body_simulation::update(const input & frame)
{
	if (not current.enabled)
		return std::nullopt;

	input in = frame;
	if (not is_valid(in.head))
		in.head.reset();
	for (auto & hand: in.hands)
	{
		if (not is_valid(hand))
			hand.reset();
	}

	watch_tpose(in);
	watch_feet(in);

	if (in.head)
		head = in.head;
	for (int side = 0; side < 2; ++side)
	{
		if (in.hands[side])
			hands[side] = {*in.hands[side], in.time};
	}
	if (not head)
		return std::nullopt;

	watch_floor(in.time);
	solver.set_calibration_pose(calibration_pose or application_calibrating);

	const Eigen::Vector3f up(0, floor_, 0);
	body_solver::input body{
	        .time = in.time,
	        .head = {
	                .position = {head->position.x(), head->position.y() - floor_, head->position.z()},
	                .orientation = head->orientation.normalized(),
	        },
	        .push = current.push_body,
	        .hip_motion = current.hip_motion,
	        .dance = current.twerk,
	        .detect_all_fours = current.detect_all_fours,
	        .detect_lying_front = current.detect_lying_front,
	        .leg_stretch = uses_custom_pose() ? 0 : current.leg_stretch,
	        .body_smoothing = current.body_smoothing,
	        .leg_smoothing = current.leg_smoothing,
	};
	for (int side = 0; side < 2; ++side)
	{
		const auto & [hand, time] = hands[side];
		if (time == 0 or std::abs(in.time - time) > 250 * ms)
			continue;
		body.hands[side] = pose{
		        .position = {hand.position.x(), hand.position.y() - floor_, hand.position.z()},
		        .orientation = hand.orientation.normalized(),
		};
	}
	if (feet_mask and in.time - feet_time < 500 * ms)
	{
		for (int side = 0; side < 2; ++side)
		{
			if (feet.is_active(side))
				body.feet[side] = body_solver::hand{to_eigen(feet.start(side)), to_eigen(feet.current(side))};
		}
		body.feet_reach = current.feet_reach;
		body.legs = current.legs;
	}

	animate(in.time);
	const auto result = solver.update(body);
	if (not recorder.add(body, result))
		log_info("recording.full");
	write_log(body, result);

	output out{.joints = {}, .posture = result.posture, .touch = result.touch, .dancing = result.dancing};
	for (int i = 0; i < body_solver::joint_count; ++i)
	{
		if (is_valid(result.joints[i]))
			last_joints[i] = {result.joints[i].position + up, result.joints[i].orientation};
		out.joints[i] = last_joints[i];
	}
	return out;
}

void body_simulation::write_log(const body_solver::input & in, const body_solver::result & result)
{
	if (result.posture != logged_posture or in.time > next_log)
	{
		log_info(result.posture == logged_posture ? "body.same" : "body.changed", posture_name(result.posture), solver.height(), floor_, solver.describe(in));
		logged_posture = result.posture;
		next_log = in.time + 10'000 * ms;
	}
	if (result.dancing != logged_dancing)
	{
		logged_dancing = result.dancing;
		log_info(result.dancing ? "twerk.starts" : "twerk.stops");
	}
}
}
