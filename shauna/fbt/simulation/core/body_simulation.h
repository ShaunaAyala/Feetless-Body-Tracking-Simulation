#pragma once

#include "shauna/fbt/simulation/core/body_poses.h"
#include "shauna/fbt/simulation/core/body_solver.h"
#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/floor_finder.h"
#include "shauna/fbt/simulation/core/hand_to_foot.h"
#include "shauna/fbt/simulation/core/movement_recorder.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/tpose.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace shauna::fbt::simulation
{
class body_simulation
{
public:
	using pose = body_solver::pose;

	struct input
	{
		int64_t time;
		std::optional<pose> head;
		std::array<std::optional<pose>, 2> hands;
	};

	struct output
	{
		std::array<pose, body_solver::joint_count> joints;
		body_posture posture = body_posture::standing;
		std::array<float, 2> touch{};
		bool dancing = false;
	};

	body_simulation(std::filesystem::path recordings, const std::filesystem::path & saves);
	body_simulation(const body_simulation &) = delete;

	void apply(const settings &);

	void load_poses(const std::filesystem::path & directory);

	void set_feet_active(uint8_t active);
	void set_hands_still(uint8_t still)
	{
		hands_still = still;
	}
	uint8_t feet_active() const
	{
		return feet_mask;
	}

	void set_application_calibrating(bool calibrating)
	{
		application_calibrating = calibrating;
	}

	void ask_calibration()
	{
		asked_calibration = true;
	}
	bool calibrating() const
	{
		return calibration_pose;
	}
	int calibrations() const
	{
		return calibrations_;
	}

	std::vector<std::string> pose_titles(body_posture posture) const
	{
		return poses.titles(posture);
	}
	const std::string & pose_title(body_posture posture) const
	{
		return poses.get(posture).title;
	}

	std::optional<output> update(const input &);

	float floor() const
	{
		return floor_;
	}
	float real_floor() const
	{
		return finder.floor();
	}
	float height() const
	{
		return solver.height();
	}

private:
	static constexpr int64_t ms = 1'000'000;

	body_poses poses;
	body_solver solver{poses};
	floor_finder finder;
	tpose_detector tpose;
	hand_to_foot feet;
	movement_recorder recorder;
	std::filesystem::path recordings;
	std::filesystem::path saves;

	struct loaded_pose
	{
		custom_pose pose;
		size_t index;
	};
	std::vector<custom_pose> from_files;
	std::vector<loaded_pose> custom;
	std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> pose_files;
	body_posture animated_posture = body_posture::automatic;
	int64_t animation_start = 0;
	int64_t animated_at = 0;

	settings current;
	bool applied = false;
	float floor_ = 0;
	uint8_t feet_mask = 0;
	uint8_t hands_still = 0;
	int64_t feet_time = 0;
	bool calibration_pose = false;
	std::atomic<bool> application_calibrating = false;
	std::atomic<bool> asked_calibration = false;
	int calibrations_ = 0;

	std::optional<pose> head;
	struct timed_pose
	{
		pose value;
		int64_t time = 0;
	};
	std::array<timed_pose, 2> hands;

	std::array<pose, body_solver::joint_count> last_joints;

	body_posture logged_posture = body_posture::automatic;
	bool logged_dancing = false;
	int64_t next_log = 0;

	float known_height() const;
	void set_floor(float);
	void move_floor();
	void calibrate(float eyes, int64_t now);
	void watch_tpose(const input &);
	void watch_feet(input &);
	void watch_floor(int64_t now);
	void record(bool);
	void choose_poses(bool warn);
	void animate(int64_t now);
	bool uses_custom_pose() const;
	void write_log(const body_solver::input &, const body_solver::result &);
};
}
