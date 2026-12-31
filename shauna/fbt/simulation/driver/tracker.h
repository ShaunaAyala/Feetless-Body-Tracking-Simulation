#pragma once

#include "shauna/fbt/simulation/core/body_solver.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <openvr_driver.h>
#include <string>

namespace shauna::fbt::simulation
{
enum class tracker_state
{
	disconnected,
	lost,
	tracked,
};

class tracker final : public vr::ITrackedDeviceServerDriver
{
public:
	struct description
	{
		body_solver::joint joint;
		const char * serial;
		const char * name;
		const char * role;
		const char * controller_type;
	};

	tracker(const description &, std::function<std::string(std::string_view)> debug);

	const description & info() const
	{
		return info_;
	}
	bool active() const
	{
		return id != vr::k_unTrackedDeviceIndexInvalid;
	}
	void update(tracker_state, const body_solver::pose &);

	vr::EVRInitError Activate(uint32_t id) override;
	void Deactivate() override;
	void EnterStandby() override {}
	void * GetComponent(const char *) override
	{
		return nullptr;
	}
	void DebugRequest(const char * request, char * response, uint32_t size) override;
	vr::DriverPose_t GetPose() override;

private:
	const description info_;
	const std::function<std::string(std::string_view)> debug;
	std::atomic<uint32_t> id = vr::k_unTrackedDeviceIndexInvalid;
	std::mutex mutex;
	vr::DriverPose_t pose;
};
}
