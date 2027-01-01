#include "check.h"
#include "fake_discord.h"
#include "http_client.h"
#include "udp_listener.h"
#include "shauna/fbt/simulation/driver/devices.h"
#include "shauna/fbt/simulation/core/body_simulation.h"
#include "shauna/fbt/simulation/core/device_names.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/report.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/core/vrchat_triggers.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <mutex>
#include <openvr_driver.h>
#include <optional>
#include <random>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using pose = body_solver::pose;

namespace
{
constexpr float user_height = 1.7;
constexpr float origin = 1.25;
constexpr uint64_t universe = 1234567890123;

struct property
{
	vr::PropertyTypeTag_t tag;
	std::string data;
};

struct device
{
	std::map<int, property> properties;
	std::optional<pose> current;
	std::optional<pose> shown;
	bool connected = true;

	void set(int id, const std::string & text)
	{
		properties[id] = {vr::k_unStringPropertyTag, std::string(text.c_str(), text.size() + 1)};
	}
	void set(int id, int32_t value)
	{
		properties[id] = {vr::k_unInt32PropertyTag, std::string(reinterpret_cast<char *>(&value), sizeof(value))};
	}
	void set(int id, uint64_t value)
	{
		properties[id] = {vr::k_unUint64PropertyTag, std::string(reinterpret_cast<char *>(&value), sizeof(value))};
	}
	std::string string(int id) const
	{
		const auto it = properties.find(id);
		return it == properties.end() or it->second.tag != vr::k_unStringPropertyTag ? "" : it->second.data.c_str();
	}
};

const Eigen::Isometry3d world_from_driver = Eigen::Translation3d(1.5, -0.4, 2) * Eigen::AngleAxisd(1.1, Eigen::Vector3d::UnitY());
const Eigen::Isometry3d driver_from_head = Eigen::Translation3d(0.02, -0.05, 0.1) * Eigen::AngleAxisd(0.4, Eigen::Vector3d::UnitX());

Eigen::Isometry3d to_isometry(const vr::HmdQuaternion_t & q, const double (&v)[3])
{
	return Eigen::Translation3d(v[0], v[1], v[2]) * Eigen::Quaterniond(q.w, q.x, q.y, q.z);
}

pose world_pose(const vr::DriverPose_t & p)
{
	const Eigen::Isometry3d all = to_isometry(p.qWorldFromDriverRotation, p.vecWorldFromDriverTranslation) * to_isometry(p.qRotation, p.vecPosition) * to_isometry(p.qDriverFromHeadRotation, p.vecDriverFromHeadTranslation);
	return {all.translation().cast<float>(), Eigen::Quaternionf(all.rotation().cast<float>())};
}

vr::DriverPose_t driver_pose(const pose & p)
{
	auto put = [](const Eigen::Isometry3d & from, vr::HmdQuaternion_t & q, double (&v)[3]) {
		const Eigen::Quaterniond rotation(from.rotation());
		q = {rotation.w(), rotation.x(), rotation.y(), rotation.z()};
		for (int i = 0; i < 3; ++i)
			v[i] = from.translation()[i];
	};
	vr::DriverPose_t res{};
	const Eigen::Isometry3d world = Eigen::Translation3d(p.position.cast<double>()) * p.orientation.cast<double>();
	put(world_from_driver, res.qWorldFromDriverRotation, res.vecWorldFromDriverTranslation);
	put(driver_from_head, res.qDriverFromHeadRotation, res.vecDriverFromHeadTranslation);
	put(world_from_driver.inverse() * world * driver_from_head.inverse(), res.qRotation, res.vecPosition);
	res.result = vr::TrackingResult_Running_OK;
	res.poseIsValid = res.deviceIsConnected = true;
	return res;
}

class steamvr : public vr::IVRDriverContext,
                public vr::IVRServerDriverHost,
                public vr::IVRProperties,
                public vr::IVRSettings,
                public vr::IVRDriverLog,
                public vr::IVRDriverManager,
                public vr::IVRResources
{
public:
	struct tracker
	{
		std::string serial;
		vr::ITrackedDeviceServerDriver * driver;
		uint32_t index;
		vr::DriverPose_t last{};
		int updates = 0;
	};

	std::recursive_mutex mutex;
	std::map<uint32_t, device> devices;
	std::map<std::string, tracker> trackers;
	std::map<std::string, std::string> settings;
	std::map<std::string, std::string> resources;
	std::string log;
	std::string rejected;
	int written_settings = 0;
	float prediction = -1;
	bool talking = false;
	int notices = 0;

	void * GetGenericInterface(const char * version, vr::EVRInitError * error) override
	{
		const std::string name = version;
		if (error)
			*error = vr::VRInitError_None;
		if (name == vr::IVRServerDriverHost_Version)
			return static_cast<vr::IVRServerDriverHost *>(this);
		if (name == vr::IVRProperties_Version)
			return static_cast<vr::IVRProperties *>(this);
		if (name == vr::IVRSettings_Version)
			return static_cast<vr::IVRSettings *>(this);
		if (name == vr::IVRDriverLog_Version)
			return static_cast<vr::IVRDriverLog *>(this);
		if (name == vr::IVRDriverManager_Version)
			return static_cast<vr::IVRDriverManager *>(this);
		if (name == vr::IVRResources_Version)
			return static_cast<vr::IVRResources *>(this);
		if (error)
			*error = vr::VRInitError_Init_InterfaceNotFound;
		return nullptr;
	}
	vr::DriverHandle_t GetDriverHandle() override
	{
		return 1;
	}

	bool TrackedDeviceAdded(const char * serial, vr::ETrackedDeviceClass type, vr::ITrackedDeviceServerDriver * driver) override
	{
		uint32_t index;
		{
			std::lock_guard lock(mutex);
			CHECK(type == vr::TrackedDeviceClass_GenericTracker);
			CHECK(not trackers.contains(serial));
			if (serial == rejected)
				return false;
			index = devices.rbegin()->first + 1;
			devices[index].set(vr::Prop_DeviceClass_Int32, int32_t(type));
			trackers[serial] = {serial, driver, index};
		}
		CHECK(driver->Activate(index) == vr::VRInitError_None);
		return true;
	}
	void TrackedDevicePoseUpdated(uint32_t index, const vr::DriverPose_t & p, uint32_t size) override
	{
		std::lock_guard lock(mutex);
		CHECK(size == sizeof(vr::DriverPose_t));
		for (auto & [_, tracker]: trackers)
		{
			if (tracker.index != index)
				continue;
			tracker.last = p;
			++tracker.updates;
			return;
		}
		CHECK(talking);
		devices[index].shown = world_pose(p);
		++notices;
	}
	void VsyncEvent(double) override {}
	void VendorSpecificEvent(uint32_t, vr::EVREventType, const vr::VREvent_Data_t &, double) override {}
	bool IsExiting() override
	{
		return false;
	}
	bool PollNextEvent(vr::VREvent_t *, uint32_t) override
	{
		return false;
	}
	void GetRawTrackedDevicePoses(float seconds, vr::TrackedDevicePose_t * poses, uint32_t count) override
	{
		std::lock_guard lock(mutex);
		if (seconds != 0)
			prediction = seconds;
		for (uint32_t i = 0; i < count; ++i)
		{
			poses[i] = {};
			const auto it = devices.find(i);
			if (it == devices.end())
				continue;
			poses[i].bDeviceIsConnected = it->second.connected;
			const auto & seen = it->second.shown ? it->second.shown : it->second.current;
			poses[i].bPoseIsValid = seen.has_value();
			poses[i].eTrackingResult = poses[i].bPoseIsValid ? vr::TrackingResult_Running_OK : vr::TrackingResult_Running_OutOfRange;
			if (not seen)
				continue;
			const auto rotation = seen->orientation.toRotationMatrix().eval();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 3; ++column)
					poses[i].mDeviceToAbsoluteTracking.m[row][column] = rotation(row, column);
				poses[i].mDeviceToAbsoluteTracking.m[row][3] = seen->position[row];
			}
		}
	}
	void RequestRestart(const char *, const char *, const char *, const char *) override {}
	uint32_t GetFrameTimings(vr::Compositor_FrameTiming *, uint32_t) override
	{
		return 0;
	}
	void SetDisplayEyeToHead(uint32_t, const vr::HmdMatrix34_t &, const vr::HmdMatrix34_t &) override {}
	void SetDisplayProjectionRaw(uint32_t, const vr::HmdRect2_t &, const vr::HmdRect2_t &) override {}
	void SetRecommendedRenderTargetSize(uint32_t, uint32_t, uint32_t) override {}

	vr::ETrackedPropertyError ReadPropertyBatch(vr::PropertyContainerHandle_t container, vr::PropertyRead_t * batch, uint32_t count) override
	{
		std::lock_guard lock(mutex);
		const auto it = devices.find(uint32_t(container) - 100);
		for (uint32_t i = 0; i < count; ++i)
		{
			auto & read = batch[i];
			read.unRequiredBufferSize = 0;
			if (it == devices.end())
			{
				read.eError = vr::TrackedProp_InvalidContainer;
				continue;
			}
			const auto found = it->second.properties.find(read.prop);
			if (found == it->second.properties.end())
			{
				read.eError = vr::TrackedProp_UnknownProperty;
				continue;
			}
			const auto & [tag, data] = found->second;
			read.unTag = tag;
			read.unRequiredBufferSize = data.size();
			read.eError = data.size() > read.unBufferSize ? vr::TrackedProp_BufferTooSmall : vr::TrackedProp_Success;
			if (read.eError == vr::TrackedProp_Success)
				std::memcpy(read.pvBuffer, data.data(), data.size());
		}
		return it == devices.end() ? vr::TrackedProp_InvalidContainer : vr::TrackedProp_Success;
	}
	vr::ETrackedPropertyError WritePropertyBatch(vr::PropertyContainerHandle_t container, vr::PropertyWrite_t * batch, uint32_t count) override
	{
		std::lock_guard lock(mutex);
		const auto it = devices.find(uint32_t(container) - 100);
		CHECK(it != devices.end());
		CHECK(it->second.properties[vr::Prop_DeviceClass_Int32].data[0] == char(vr::TrackedDeviceClass_GenericTracker));
		for (uint32_t i = 0; i < count; ++i)
		{
			it->second.properties[batch[i].prop] = {batch[i].unTag, std::string(static_cast<char *>(batch[i].pvBuffer), batch[i].unBufferSize)};
			batch[i].eError = vr::TrackedProp_Success;
		}
		return vr::TrackedProp_Success;
	}
	const char * GetPropErrorNameFromEnum(vr::ETrackedPropertyError) override
	{
		return "";
	}
	vr::PropertyContainerHandle_t TrackedDeviceToPropertyContainer(vr::TrackedDeviceIndex_t index) override
	{
		return index + 100;
	}

	const char * GetSettingsErrorNameFromEnum(vr::EVRSettingsError) override
	{
		return "";
	}
	void SetBool(const char *, const char *, bool, vr::EVRSettingsError *) override {}
	void SetInt32(const char *, const char *, int32_t, vr::EVRSettingsError *) override {}
	void SetFloat(const char *, const char *, float, vr::EVRSettingsError *) override {}
	void SetString(const char * section, const char * key, const char * value, vr::EVRSettingsError * error) override
	{
		std::lock_guard lock(mutex);
		++written_settings;
		settings[std::string(section) + "|" + key] = value;
		if (error)
			*error = vr::VRSettingsError_None;
	}
	bool GetBool(const char *, const char *, vr::EVRSettingsError *) override
	{
		return false;
	}
	int32_t GetInt32(const char *, const char *, vr::EVRSettingsError *) override
	{
		return 0;
	}
	float GetFloat(const char *, const char *, vr::EVRSettingsError *) override
	{
		return 0;
	}
	void GetString(const char * section, const char * key, char * value, uint32_t size, vr::EVRSettingsError * error) override
	{
		std::lock_guard lock(mutex);
		const auto it = settings.find(std::string(section) + "|" + key);
		std::snprintf(value, size, "%s", it == settings.end() ? "" : it->second.c_str());
		if (error)
			*error = it == settings.end() ? vr::VRSettingsError_UnsetSettingHasNoDefault : vr::VRSettingsError_None;
	}
	void RemoveSection(const char *, vr::EVRSettingsError *) override {}
	void RemoveKeyInSection(const char *, const char *, vr::EVRSettingsError *) override {}

	void Log(const char * text) override
	{
		std::lock_guard lock(mutex);
		log += text;
	}

	uint32_t GetDriverCount() const override
	{
		return 1;
	}
	uint32_t GetDriverName(vr::DriverId_t, char *, uint32_t) override
	{
		return 0;
	}
	vr::DriverHandle_t GetDriverHandle(const char *) override
	{
		return 1;
	}
	bool IsEnabled(vr::DriverId_t) const override
	{
		return true;
	}

	uint32_t LoadSharedResource(const char * name, char * buffer, uint32_t size) override
	{
		const auto it = resources.find(name);
		if (it == resources.end())
			return 0;
		if (buffer and size >= it->second.size())
			std::memcpy(buffer, it->second.data(), it->second.size());
		return it->second.size();
	}
	uint32_t GetResourceFullPath(const char *, const char *, char *, uint32_t) override
	{
		return 0;
	}
};

steamvr host;
vr::IServerTrackedDeviceProvider * provider;
fs::path directory;

void wait(std::chrono::milliseconds duration, const std::function<bool()> & until = {})
{
	const auto end = std::chrono::steady_clock::now() + duration;
	vr::IVRServerDriverHost * volatile server = &host;
	while (std::chrono::steady_clock::now() < end and not(until and until()))
	{
		provider->RunFrame();
		std::vector<std::pair<uint32_t, vr::DriverPose_t>> controllers;
		if (std::lock_guard lock(host.mutex); host.talking)
		{
			for (const auto & [index, i]: host.devices)
			{
				if (i.current and i.string(vr::Prop_ControllerType_String).size() and not i.string(vr::Prop_ControllerType_String).starts_with("vive_tracker"))
					controllers.emplace_back(index, driver_pose(*i.current));
			}
		}
		for (const auto & [index, p]: controllers)
			server->TrackedDevicePoseUpdated(index, p, sizeof(p));
		std::this_thread::sleep_for(5ms);
	}
}

steamvr::tracker tracker(const std::string & serial)
{
	std::lock_guard lock(host.mutex);
	const auto it = host.trackers.find(serial);
	return it == host.trackers.end() ? steamvr::tracker{} : it->second;
}

bool tracked(const std::string & serial)
{
	const auto p = tracker(serial).last;
	return p.poseIsValid and p.deviceIsConnected and p.result == vr::TrackingResult_Running_OK;
}

Eigen::Vector3f position(const std::string & serial)
{
	const auto p = tracker(serial).last;
	return {float(p.vecPosition[0]), float(p.vecPosition[1]), float(p.vecPosition[2])};
}

bool logged(std::string_view text)
{
	std::lock_guard lock(host.mutex);
	return host.log.find(text) != std::string::npos;
}

void write_settings(const std::string & more)
{
	std::ofstream(directory / "settings.json", std::ios::binary) << "{\"language\": \"es\", \"height_cm\": 170" << more << "}";
}

pose raw(pose p)
{
	p.position.y() -= origin;
	return p;
}

pose controller_for(const pose & grip, const grip_offset & offset)
{
	const auto t = to_grip({{0, 0, 0}, Eigen::Quaternionf::Identity()}, offset);
	const Eigen::Quaternionf orientation = grip.orientation * t.orientation.inverse();
	return raw({grip.position - orientation * t.position, orientation});
}

const std::vector<std::pair<const char *, body_solver::joint>> joints{
        {"shauna_fbt_simulation_waist", body_solver::hip},
        {"shauna_fbt_simulation_chest", body_solver::chest},
        {"shauna_fbt_simulation_left_knee", body_solver::left_knee},
        {"shauna_fbt_simulation_right_knee", body_solver::right_knee},
        {"shauna_fbt_simulation_left_foot", body_solver::left_foot},
        {"shauna_fbt_simulation_right_foot", body_solver::right_foot},
        {"shauna_fbt_simulation_left_elbow", body_solver::left_elbow},
        {"shauna_fbt_simulation_right_elbow", body_solver::right_elbow},
};
}

int test_space_drag()
{
	const auto results = directory / "space-drag-test.txt";
	auto content = [&] {
		std::stringstream text;
		text << std::ifstream(results).rdbuf();
		return text.str();
	};
	auto written = [&](std::string_view text) { return content().find(text) != std::string::npos; };

	wait(2s, [] { return tracked("shauna_fbt_simulation_waist"); });
	wait(1500ms);
	CHECK(not fs::exists(results));

	write_settings(R"(, "legs_by_hand": false, "space_drag": {"enabled": true})");
	wait(12s, [&] { return written("listo"); });
	CHECK(written("listo"));
	write_settings(R"(, "legs_by_hand": false)");
	wait(5s, [&] { return written("cerrado"); });
	CHECK(written("cerrado"));
	CHECK(not written("SteamVR se cierra"));
	CHECK(not logged("se ha cerrado solo"));

	write_settings(R"(, "legs_by_hand": false, "space_drag": {"enabled": true})");
	wait(6s, [&] { return logged("se ha cerrado solo"); });
	CHECK(logged("se ha cerrado solo"));
	CHECK(written("SteamVR se cierra"));
	CHECK(not written("FALLO"));
	if (failures)
		std::printf("%s%s", content().c_str(), host.log.c_str());

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

class fake_game
{
#ifdef _WIN32
	PROCESS_INFORMATION process{};
#else
	pid_t process = 0;
#endif

public:
	static inline fs::path own;
	static constexpr const char * argument = "--game";

	explicit fake_game(const char * name)
	{
		const auto path = directory / name;
		std::error_code ec;
		fs::copy_file(own, path, fs::copy_options::overwrite_existing, ec);
		CHECK(not ec);
#ifdef _WIN32
		STARTUPINFOW info{.cb = sizeof(info)};
		std::wstring line = L"\"" + path.wstring() + L"\" --game";
		CHECK(CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, false, 0, nullptr, nullptr, &info, &process));
#else
		process = fork();
		if (process == 0)
		{
			execl(path.c_str(), path.c_str(), argument, nullptr);
			_exit(1);
		}
#endif
	}
	fake_game(const fake_game &) = delete;
	~fake_game()
	{
#ifdef _WIN32
		TerminateProcess(process.hProcess, 0);
		WaitForSingleObject(process.hProcess, 5000);
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
#else
		kill(process, SIGKILL);
		waitpid(process, nullptr, 0);
#endif
	}
	uint32_t id() const
	{
#ifdef _WIN32
		return process.dwProcessId;
#else
		return uint32_t(process);
#endif
	}
};

int test_bed(const pose & standing)
{
	auto read = [](const char * name) {
		std::stringstream text;
		text << std::ifstream(directory / name).rdbuf();
		return text.str();
	};
	auto raised = [&] {
		std::vector<float> res;
		std::istringstream lines(read("room.txt"));
		for (std::string line; std::getline(lines, line) and not lines.eof();)
			res.push_back(std::stof(line));
		return res;
	};
	auto is_at = [&](float height) {
		const auto all = raised();
		return not all.empty() and std::abs(all.back() - height) < 1e-3f;
	};
	auto smooth = [&] {
		const auto all = raised();
		float before = 0, most = 0;
		for (float i: all)
			most = std::max(most, std::abs(i - std::exchange(before, i)));
		return most;
	};
	auto press = [](const char * left, const char * right = "") { CHECK(platform::replace_file(directory / "press.txt", std::string(left) + "\n" + right + "\n", false)); };
	auto place = [&](const pose & head) {
		std::lock_guard lock(host.mutex);
		const auto before = *host.devices[0].current;
		host.devices[0].current = raw(head);
		for (int i: {1, 3})
		{
			auto & hand = *host.devices[i].current;
			hand.position = raw(head).position + head.orientation * before.orientation.inverse() * (hand.position - before.position);
			hand.orientation = head.orientation * before.orientation.inverse() * hand.orientation;
		}
	};

	wait(12s, [&] { return read("log-space-drag.txt").find("listos") != std::string::npos and tracked("shauna_fbt_simulation_waist"); });
	wait(2500ms);
	const auto connection = nlohmann::json::parse(read("connection.json"));
	const std::string key = connection["key"], url = connection["url"];
	const int port = std::stoi(url.substr(url.rfind(':') + 1));
	auto now = [&] { return nlohmann::json::parse(ask(port, key, "GET", "/v1/state").body); };
	auto change = [&](const char * patch) { CHECK(ask(port, key, "PATCH", "/v1/settings", patch).status == 200); };
	const float hip = position("shauna_fbt_simulation_waist").y();
	const float floor = now()["floor_cm"];
	CHECK(raised().empty() and std::abs(floor + origin * 100) < 1);

	change(R"({"bed": {"height_cm": 50}})");
	const pose lying{{0.4, 0.65, -0.3}, standing.orientation * Eigen::Quaternionf(Eigen::AngleAxisf(1.4, Eigen::Vector3f::UnitX()))};
	place(lying);
	wait(4s);
	CHECK(raised().empty());

	change(R"({"bed": {"enabled": true}})");
	wait(5s, [&] { return is_at(0.5f); });
	CHECK(is_at(0.5f));
	std::printf("El suelo sube en %zu pasos, de %.1f cm como mucho\n", raised().size(), smooth() * 100);
	CHECK(raised().size() > 8 and smooth() < 0.15f);
	wait(3s);
	CHECK(now()["posture"] == "lying_back" and now()["floor_cm"] == floor);
	for (const char * part: {"waist", "chest", "left_foot", "right_foot"})
	{
		const float height = position(std::string("shauna_fbt_simulation_") + part).y() + origin - 0.5f;
		std::printf("%s: a %.0f cm de la cama\n", part, height * 100);
		CHECK(height > -0.02f and height < 0.3f);
	}
	const auto steps = raised().size();
	wait(2s);
	CHECK(is_at(0.5f) and raised().size() == steps);

	auto legs_follow = [&](const char * where) {
		for (const bool right: {false, true})
		{
			const std::string side = right ? "right" : "left";
			const auto foot = [&] { return position("shauna_fbt_simulation_" + side + "_foot"); };
			const auto knee = [&] { return position("shauna_fbt_simulation_" + side + "_knee"); };
			const auto foot_before = foot(), knee_before = knee();
			press(right ? "" : "TS", right ? "TS" : "");
			wait(3s, [&] { return now()["legs_by_hand"][side] == true; });
			CHECK(now()["legs_by_hand"][side] == true);
			press("");
			wait(300ms);
			for (int i = 0; i < 30; ++i)
			{
				{
					std::lock_guard lock(host.mutex);
					host.devices[right ? 3 : 1].current->position.y() += 0.01f;
				}
				wait(15ms);
			}
			wait(600ms);
			const float moved = (foot() - foot_before).norm(), up = knee().y() - knee_before.y();
			std::printf("%s, %s: el pie se mueve %.0f cm y la rodilla sube %.0f cm\n", where, side.c_str(), moved * 100, up * 100);
			CHECK(moved > 0.1f and up > 0.1f);
			{
				std::lock_guard lock(host.mutex);
				host.devices[right ? 3 : 1].current->position.y() -= 0.3f;
			}
			press(right ? "" : "TS", right ? "TS" : "");
			wait(3s, [&] { return now()["legs_by_hand"][side] == false; });
			CHECK(now()["legs_by_hand"][side] == false);
			press("");
			wait(1500ms);
		}
	};
	legs_follow("en la cama");

	press("M");
	wait(300ms);
	change(R"({"bed": {"height_cm": 80}})");
	wait(5s, [&] { return is_at(0.8f); });
	CHECK(is_at(0.8f));
	press("");

	change(R"({"bed": {"enabled": false}})");
	wait(5s, [&] { return is_at(0); });
	CHECK(is_at(0) and smooth() < 0.15f);
	place(standing);
	wait(4s);
	CHECK(std::abs(position("shauna_fbt_simulation_waist").y() - hip) < 0.05f);
	CHECK(now()["floor_cm"] == floor);
	legs_follow("de pie");
	const auto log = read("log-space-drag.txt");
	CHECK(log.find("el suelo del juego sube 50 cm") != std::string::npos and log.find("el suelo del juego sube 80 cm") != std::string::npos and log.find("Modo cama apagado") != std::string::npos);

	change(R"({"legs_by_hand": false, "bed": {"enabled": true, "height_cm": 80}, "space_drag": {"enabled": true, "vertical": true}})");
	auto arrives = [&](float height) {
		wait(5s, [&] { return is_at(height); });
		if (not is_at(height))
			std::printf("El suelo está a %.3f m, y no a %.3f m\n", raised().empty() ? 0 : raised().back(), height);
		return is_at(height);
	};
	CHECK(arrives(0.8f));
	press("", "S");
	wait(300ms);
	press("", "SU");
	CHECK(arrives(1.1f));
	press("");
	wait(500ms);
	CHECK(is_at(1.1f));
	change(R"({"bed": {"height_cm": 60}})");
	CHECK(arrives(0.9f));
	press("S");
	CHECK(arrives(0.6f));
	press("");
	wait(300ms);
	press("", "S");
	wait(300ms);
	press("", "SU");
	CHECK(arrives(0.9f));
	press("");
	wait(300ms);
	change(R"({"bed": {"enabled": false}})");
	CHECK(arrives(0.3f));
	change(R"({"bed": {"enabled": true}})");
	CHECK(arrives(0.9f));
	change(R"({"space_drag": {"enabled": false}})");
	CHECK(arrives(0.6f));
	change(R"({"enabled": false})");
	CHECK(arrives(0));

	provider->Cleanup();
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int test_simple_mode()
{
	std::atomic<bool> working = true;
	std::jthread between([&](std::stop_token stop) {
		for (std::streamoff done = 0; not stop.stop_requested(); std::this_thread::sleep_for(10ms))
		{
			std::ifstream file(directory / "requests.txt", std::ios::binary);
			file.seekg(done);
			for (std::string line; std::getline(file, line) and not file.eof(); done = file.tellg())
			{
				if (line.ends_with('\r'))
					line.pop_back();
				char answer[256];
				if (auto * driver = tracker("shauna_fbt_simulation_waist").driver; driver and working)
					driver->DebugRequest(line.c_str(), answer, sizeof(answer));
			}
		}
	});
	auto play = [](uint32_t id) { CHECK(platform::replace_file(directory / "game.txt", std::to_string(id) + "\n", false)); };
	auto press = [](const std::string & left) {
		CHECK(platform::replace_file(directory / "press.txt", left + "\n\n", false));
		wait(200ms);
	};
	auto read = [](const char * name) {
		std::stringstream text;
		text << std::ifstream(directory / name).rdbuf();
		return text.str();
	};
	auto connected = [] {
		int res = 0;
		for (const auto & [name, _]: joints)
			res += tracker(name).last.deviceIsConnected;
		return res;
	};
	auto there = [&] { return connected() == int(joints.size()); };
	auto gone = [&] { return connected() == 0; };
	auto stays = [](auto && what) {
		for (int i = 0; i < 100; ++i)
		{
			if (not what())
				return false;
			wait(10ms);
		}
		return true;
	};

	wait(12s, [&] { return read("log-space-drag.txt").find("listos") != std::string::npos and there(); });
	CHECK(there());
	const auto connection = nlohmann::json::parse(read("connection.json"));
	const std::string key = connection["key"];
	const std::string url = connection["url"];
	const int port = std::stoi(url.substr(url.rfind(':') + 1));
	auto now = [&] { return nlohmann::json::parse(ask(port, key, "GET", "/v1/state").body); };
	auto change = [&](const char * patch) { CHECK(ask(port, key, "PATCH", "/v1/settings", patch).status == 200); };

	std::optional<fake_game> vrchat(std::in_place, "VRChat.exe"), roblox(std::in_place, "RobloxPlayerBeta.exe"), minecraft(std::in_place, "javaw.exe");
	wait(300ms);

	play(roblox->id());
	wait(1500ms);
	CHECK(there() and now()["simple_mode"] == false and now()["buttons"]["game"] == "");

	change(R"({"simple_mode": {"enabled": true}})");
	wait(5s, gone);
	CHECK(gone() and stays(gone));
	CHECK(now()["simple_mode"] == true and now()["buttons"]["game"] == "RobloxPlayerBeta.exe");
	CHECK(logged("Modo simple en RobloxPlayerBeta.exe"));
	for (const auto & [name, _]: joints)
		CHECK(not tracker(name).last.poseIsValid);
	press("TS");
	CHECK(now()["buttons"]["left"]["pressed"] == "trigger + stick" and now()["buttons"]["left"]["leg"] == false and now()["legs_by_hand"]["left"] == false);
	press("");

	play(vrchat->id());
	wait(5s, there);
	CHECK(there() and stays(there) and now()["simple_mode"] == false);
	press("TS");
	press("");
	CHECK(now()["legs_by_hand"]["left"] == true);
	play(minecraft->id());
	wait(5s, gone);
	wait(300ms);
	CHECK(gone());
	CHECK(now()["legs_by_hand"]["left"] == false and now()["simple_mode"] == true);
	CHECK(now()["buttons"]["game"] == "javaw.exe");
	play(0);
	wait(5s, there);
	CHECK(there() and now()["buttons"]["game"] == "");
	CHECK(now()["legs_by_hand"]["left"] == false);

	change(R"({"simple_mode": {"games": "minecraft"}})");
	play(roblox->id());
	wait(2500ms);
	CHECK(there());
	play(minecraft->id());
	wait(5s, gone);
	CHECK(gone());
	change(R"({"simple_mode": {"games": "roblox"}})");
	wait(5s, there);
	CHECK(there());
	play(roblox->id());
	wait(5s, gone);
	CHECK(gone());

	change(R"({"simple_mode": {"enabled": false}})");
	wait(5s, there);
	CHECK(there() and stays(there));

	write_settings(R"(, "legs_by_hand": false, "simple_mode": {"enabled": true}, "advanced": {"local_connection": false})");
	wait(20s, gone);
	CHECK(gone() and stays(gone) and not fs::exists(directory / "connection.json"));
	working = false;
	wait(6s, there);
	CHECK(there());
	CHECK(read("space-drag-test.txt").find("FALLO") == std::string::npos);
	if (failures)
		std::printf("%s\n%s", read("log.txt").c_str(), read("log-space-drag.txt").c_str());

	between.request_stop();
	between.join();
	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	vrchat.reset();
	roblox.reset();
	minecraft.reset();
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int test_legs()
{
	std::atomic<bool> working = true;
	std::atomic<int> through_steamvr = 0;
	std::jthread between([&](std::stop_token stop) {
		for (std::streamoff done = 0; not stop.stop_requested(); std::this_thread::sleep_for(10ms))
		{
			std::ifstream file(directory / "requests.txt", std::ios::binary);
			file.seekg(done);
			for (std::string line; std::getline(file, line) and not file.eof(); done = file.tellg())
			{
				if (line.ends_with('\r'))
					line.pop_back();
				char answer[256];
				if (auto * driver = tracker("shauna_fbt_simulation_waist").driver; driver and working)
					{
					++through_steamvr;
					driver->DebugRequest(line.c_str(), answer, sizeof(answer));
				}
			}
		}
	});
	auto press = [](const std::string & left, const std::string & right = {}) {
		const std::string buttons = left + "\n" + right + "\n";
		CHECK(platform::replace_file(directory / "press.txt", buttons, false));
		auto seen = [&] {
			std::stringstream text;
			text << std::ifstream(directory / "seen.txt", std::ios::binary).rdbuf();
			return text.str() == buttons;
		};
		wait(10s, seen);
		CHECK(seen());
		wait(150ms);
	};
	auto read = [](const char * name) {
		std::stringstream text;
		text << std::ifstream(directory / name).rdbuf();
		return text.str();
	};
	auto lift = [](int device, float up) {
		for (int i = 0; i < 30; ++i)
		{
			{
				std::lock_guard lock(host.mutex);
				host.devices[device].current->position.y() += up / 30;
			}
			wait(15ms);
		}
		wait(600ms);
	};
	auto height = [](const char * side) { return position(std::string("shauna_fbt_simulation_") + side + "_foot").y(); };
	auto shown = [](int device) { std::lock_guard lock(host.mutex); return host.devices[device].shown.value_or(pose{{0, 0, 0}, Eigen::Quaternionf::Identity()}); };
	auto hardware = [](int device) { std::lock_guard lock(host.mutex); return *host.devices[device].current; };
	auto apart = [&](int device) { return (shown(device).position - hardware(device).position).norm(); };
	const auto mark = directory / "still-hands.txt";
	{
		std::lock_guard lock(host.mutex);
		host.talking = true;
	}

	wait(12s, [&] { return read("log-space-drag.txt").find("listos") != std::string::npos and tracked("shauna_fbt_simulation_left_foot"); });
	wait(2500ms);
	const float left = height("left"), right = height("right");
	CHECK(apart(1) < 1e-4f and apart(3) < 1e-4f);
	CHECK(not logged("Manos quietas") and not fs::exists(mark));
	press("S");
	press("");
	press("T");
	press("");
	lift(1, 0.3f);
	CHECK(std::abs(height("left") - left) < 0.02f);
	lift(1, -0.3f);

	press("TS");
	press("");
	const auto connection = nlohmann::json::parse(read("connection.json"));
	const std::string key = connection["key"];
	const uint16_t port = uint16_t(std::stoi(connection["url"].get<std::string>().substr(17)));
	auto now = [&] { return nlohmann::json::parse(ask(port, key, "GET", "/v1/state").body); };
	const auto state = now();
	const std::string all = "trigger + grip + stick + a + b";
	CHECK(state["buttons"]["connected"] == true and state["buttons"]["paused"] == false and state["buttons"]["error"] == "");
	CHECK(state["buttons"]["left"]["given"] == all and state["buttons"]["right"]["given"] == all);
	CHECK(state["legs_by_hand"]["left"] == true and state["legs_by_hand"]["right"] == false);
	CHECK(logged("Manos quietas al mover las piernas: preparado") and fs::exists(mark));
	const auto before_leg = shown(1);
	const auto elbow = position("shauna_fbt_simulation_left_elbow");
	lift(1, 0.3f);
	std::printf("La mano izquierda del juego se mueve %.1f mm, y la otra %.1f\n", (shown(1).position - before_leg.position).norm() * 1000, apart(3) * 1000);
	CHECK((shown(1).position - before_leg.position).norm() < 1e-3f and shown(1).orientation.angularDistance(before_leg.orientation) < 1e-3f);
	CHECK(std::abs(apart(1) - 0.3f) < 1e-3f and apart(3) < 1e-4f);
	CHECK((position("shauna_fbt_simulation_left_elbow") - elbow).norm() < 0.02f);
	auto walk = [](float x) {
		for (int i = 0; i < 20; ++i)
		{
			{
				std::lock_guard lock(host.mutex);
				for (int device: {0, 1, 3})
					host.devices[device].current->position.x() += x / 20;
			}
			wait(10ms);
		}
		wait(50ms);
	};
	walk(0.2f);
	CHECK(std::abs(shown(1).position.x() - before_leg.position.x() - 0.2f) < 1e-3f);
	walk(-0.2f);
	wait(600ms);
	std::printf("El pie izquierdo sube %.0f cm y el derecho %.0f cm\n", (height("left") - left) * 100, (height("right") - right) * 100);
	CHECK(height("left") - left > 0.1f);
	CHECK(std::abs(height("right") - right) < 0.02f);
	press("G", "SA");
	CHECK(now()["buttons"]["left"]["pressed"] == "grip" and now()["buttons"]["right"]["pressed"] == "stick + a");
	press("");
	CHECK(now()["buttons"]["left"]["pressed"] == "" and now()["buttons"]["left"]["leg"] == true);
	press("ST");
	press("");
	wait(1s);
	CHECK(apart(1) < 1e-4f);
	wait(1s);
	CHECK(not fs::exists(mark));
	CHECK(std::abs(height("left") - left) < 0.02f);
	CHECK(logged("Pierna izquierda: la mano se movió hasta 30 cm"));
	CHECK(logged("Mano izquierda: SteamVR repite la misma posición"));
	CHECK(not logged("no se puede dejar quieta") and not logged("No se pueden dejar quietas"));

	auto times = [&] {
		const auto log = read("log-space-drag.txt");
		int res = 0;
		for (size_t at = 0; (at = log.find("Pierna derecha: sigue", at)) != std::string::npos; ++at)
			++res;
		return res;
	};
	write_settings(R"(, "space_drag": {"enabled": true})");
	wait(2500ms);
	press("", "S>TS");
	press("");
	CHECK(times() == 1);
	press("", "TS");
	press("");
	press("", "S");
	wait(500ms);
	press("", "TS");
	press("");
	CHECK(times() == 1);

	press("MTS");
	CHECK(now()["buttons"]["paused"] == true and now()["legs_by_hand"]["left"] == false and now()["buttons"]["left"]["given"] == all);
	press("");
	press("N");
	CHECK(now()["buttons"]["connected"] == true and now()["buttons"]["left"]["given"] == "");
	press("");

	write_settings(R"(, "hands_with_legs": true)");
	wait(2500ms);
	press("TS");
	press("");
	const float foot = height("left");
	lift(1, 0.1f);
	CHECK(apart(1) < 1e-4f and height("left") - foot > 0.03f);
	lift(1, -0.1f);
	press("TS");
	press("");

	write_settings(R"(, "buttons": {"legs_mode": "hold"})");
	wait(2500ms);
	press("TS");
	CHECK(now()["legs_by_hand"]["left"] == true);
	wait(500ms);
	CHECK(now()["legs_by_hand"]["left"] == true);
	press("T");
	CHECK(now()["legs_by_hand"]["left"] == true);
	press("");
	CHECK(now()["legs_by_hand"]["left"] == false);
	press("T");
	CHECK(now()["legs_by_hand"]["left"] == false);
	press("");
	CHECK(through_steamvr == 0);

	const int before = times();
	write_settings(R"(, "space_drag": {"enabled": true}, "buttons": {"drag_mode": "toggle"})");
	wait(2500ms);
	press("", "S");
	press("");
	wait(500ms);
	press("", "TS");
	press("");
	CHECK(times() == before);
	press("", "TS");
	press("");
	CHECK(times() == before + 1);
	press("", "TS");
	press("");
	press("", "S>TS");
	press("");
	CHECK(times() == before + 2);
	wait(500ms);
	press("", "TS");
	press("");
	press("", "TS");
	press("");
	CHECK(times() == before + 3);
	press("", "TS");
	press("");
	press("", "S");
	press("");
	wait(500ms);
	press("", "TS>>TS");
	press("");
	CHECK(times() == before + 4);
	press("", "TS");
	press("");
	press("", "S");
	press("");
	wait(500ms);
	press("", "TS");
	press("");
	CHECK(times() == before + 4);

	write_settings(R"(, "advanced": {"local_connection": false}, "buttons": {"legs": "grip + a"})");
	wait(2500ms);
	CHECK(not fs::exists(directory / "connection.json"));
	press("", "TS");
	press("");
	lift(3, 0.3f);
	CHECK(std::abs(height("right") - right) < 0.02f);
	lift(3, -0.3f);
	press("", "GA");
	press("");
	lift(3, 0.3f);
	CHECK(height("right") - right > 0.1f);
	CHECK(through_steamvr > 0);
	working = false;
	wait(2500ms);
	CHECK(std::abs(height("right") - right) < 0.02f);
	CHECK(logged("ha dejado de avisar"));
	CHECK(read("space-drag-test.txt").find("FALLO") == std::string::npos);

	const auto report = make_report(directory, directory, state.dump());
	for (const char * part: {"grip + a", "Pierna izquierda: sigue a la mano", "Mano izquierda: pulsa trigger + stick", "SteamVR entrega trigger + grip + stick + a + b", "Visor de prueba", SHAUNA_FBT_SIMULATION_VERSION})
		CHECK(report.find(part) != std::string::npos);
	CHECK(report.find(key) == std::string::npos);
	CHECK(not logged("El driver no contesta"));
	if (failures)
		std::printf("%s", report.c_str());

	between.request_stop();
	between.join();
	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	vr::IVRServerDriverHost * volatile server = &host;
	const int heard = host.notices;
	const pose last{{1, 2, 3}, Eigen::Quaternionf(Eigen::AngleAxisf(0.7, Eigen::Vector3f::UnitZ()))};
	server->TrackedDevicePoseUpdated(1, driver_pose(last), sizeof(vr::DriverPose_t));
	CHECK(host.notices == heard + 1 and (shown(1).position - last.position).norm() < 1e-4f);
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int test_menu()
{
	const auto connection = directory / "connection.json";
	wait(3s, [&] { return tracked("shauna_fbt_simulation_waist") and fs::exists(connection); });
	std::stringstream text;
	text << std::ifstream(connection).rdbuf();
	const auto json = nlohmann::json::parse(text.str(), nullptr, false);
	CHECK(json.is_object());
	const uint16_t port = uint16_t(std::stoi(json["url"].get<std::string>().substr(17)));
	const std::string key = json["key"];
	auto state = [&] { return nlohmann::json::parse(ask(port, key, "GET", "/v1/state").body); };

	wait(300ms);
	CHECK(state()["tracked"] == true and state()["posture"] == "standing" and state()["height_cm"] == 170.0);
	CHECK(state()["headset"] == "Visor de prueba" and state()["controllers"]["left"] == "Touch" and state()["controllers"]["right"] == "Index");
	CHECK(nlohmann::json::parse(ask(port, key, "GET", "/v1/poses").body)["chair"]["titles"].size() >= 8);

	CHECK(ask(port, key, "PATCH", "/v1/settings", R"({"height_cm": 180, "trackers": {"feet": false}})").status == 200);
	wait(400ms, [&] { return state()["height_cm"] == 180.0 and not tracked("shauna_fbt_simulation_left_foot"); });
	CHECK(state()["height_cm"] == 180.0);
	CHECK(not tracked("shauna_fbt_simulation_left_foot") and tracked("shauna_fbt_simulation_waist"));

	const int before = state()["calibrations"];
	CHECK(ask(port, key, "POST", "/v1/calibrate").status == 200);
	wait(3s, [&] { return state()["calibrations"] == before + 1; });
	CHECK(state()["calibrations"] == before + 1);

	const auto results = directory / "menu-test.txt";
	auto written = [&](std::string_view what) {
		std::stringstream content;
		content << std::ifstream(results).rdbuf();
		return content.str().find(what) != std::string::npos;
	};
	wait(8s, [&] { return written("dibujado"); });
	CHECK(written("dibujado"));
	CHECK(tracked("shauna_fbt_simulation_chest"));
	std::ofstream(directory / "press-chest") << "1";
	wait(4s, [&] { return not tracked("shauna_fbt_simulation_chest"); });
	CHECK(not tracked("shauna_fbt_simulation_chest") and tracked("shauna_fbt_simulation_waist"));
	CHECK(ask(port, key, "PATCH", "/v1/settings", R"({"advanced": {"steamvr_menu": false}})").status == 200);
	wait(4s, [&] { return written("cerrado"); });
	CHECK(written("se quita de la barra") and written("cerrado") and not written("FALLO"));
	CHECK(not logged("se ha cerrado solo"));
	if (failures)
	{
		std::stringstream content;
		content << std::ifstream(results).rdbuf() << std::ifstream(directory / "log-menu-steamvr.txt").rdbuf();
		std::puts(content.str().c_str());
	}

	CHECK(ask(port, key, "PATCH", "/v1/settings", R"({"advanced": {"local_connection": false}})").status == 200);
	wait(1s, [&] { return not fs::exists(connection); });
	CHECK(not fs::exists(connection));
	CHECK(ask(port, key, "GET", "/v1/state").status == 0);
	CHECK(tracked("shauna_fbt_simulation_waist"));

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	if (failures)
		std::puts(host.log.c_str());
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int test_calibration(const pose & head)
{
	udp_listener vrchat;
	const auto more = ", \"advanced\": {\"vrchat_port\": " + std::to_string(vrchat.port()) + "}";
	write_settings(more);
	wait(3s, [] { return tracked("shauna_fbt_simulation_waist"); });
	wait(1500ms);
	auto count = [](const fs::path & file) {
		std::ifstream text(file);
		return std::count(std::istreambuf_iterator<char>(text), {}, '\n');
	};
	const auto played = directory / "played.txt";
	CHECK(count(played) == 0);
	auto arms = [&](float out, float down) {
		std::lock_guard lock(host.mutex);
		for (int side = 0; side < 2; ++side)
		{
			const auto left_grip = grip_offset{{0.02, 0.03, 0.09}, {35, 5, 0}};
			const pose hand{head.position + head.orientation * Eigen::Vector3f((side ? 1 : -1) * out, -down, 0), head.orientation};
			host.devices[side ? 3 : 1].current = controller_for(hand, side ? *known_grip("knuckles", 1) : left_grip);
		}
	};
	arms(0.75, 0.2);
	wait(2s);
	CHECK(not logged("Pose en T"));
	wait(1500ms, [] { return logged("Pose en T"); });
	CHECK(logged("Pose en T"));
	wait(300ms);
#ifndef _WIN32
	CHECK(count(played) == 1);
#endif
	arms(0.3, 0.7);
	wait(500ms);
	CHECK(vrchat.read().empty());

	fs::create_directories(directory / "VRChat");
	std::ofstream log(directory / "VRChat" / "output_log_2026-12-31_20-00-00.txt", std::ios::binary);
	auto write = [&](const std::string & text) {
		log << "2026.12.31 20:00:01 Debug      -  [VRCTrackingManager] [IK Debug Log] " << text << "\r\n";
		log.flush();
	};
	write("Nothing yet");
	wait(3500ms);
	write("Preparing for calibration...");
	wait(1s);
	CHECK(logged("el cuerpo simulado se pone recto"));
	const auto on = osc_message("/input/UseLeft", 1), off = osc_message("/input/UseLeft", 0);
	auto first = vrchat.read();
	CHECK(not first.empty() and first.front() == off and std::ranges::find(first, on) == first.end());
	std::vector<std::string> all;
	wait(2s, [&] {
		const auto next = vrchat.read();
		all.insert(all.end(), next.begin(), next.end());
		return std::ranges::find(all, on) != all.end();
	});
	CHECK(std::ranges::find(all, on) != all.end());
	write("Calibrating trackers...");
	wait(2500ms);
	all = vrchat.read();
	CHECK(std::ranges::find(all, off) != all.end() and std::ranges::find(all, on) == all.end());
	CHECK(logged("VRChat ha calibrado los trackers") and logged("VRChat ha terminado de calibrar"));
	CHECK(not logged("no ha respondido"));
#ifndef _WIN32
	CHECK(count(played) == 2);
#endif

	write_settings(more + ", \"vrchat_calibration\": false, \"calibration_sound\": false");
	wait(1500ms);
	write("Preparing for calibration...");
	wait(2s);
	write("Calibrating trackers...");
	wait(1s);
	CHECK(vrchat.read().empty());
#ifndef _WIN32
	CHECK(count(played) == 2);
#endif
	CHECK(not logged("No se puede hacer sonar"));

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	if (failures)
		std::puts(host.log.c_str());
	log.close();
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

struct simulated
{
	const char * name;
	device_info headset;
	device_info controller;
	grip_offset grip;
	enum
	{
		by_model,
		by_table,
		general,
	} source;
	bool sides = true;
	bool known = true;
	bool invented = false;
	bool unsure = false;
};

int test_discord()
{
	fake_discord discord(directory);
	auto comes = [](std::chrono::milliseconds limit, const std::function<bool()> & condition) {
		wait(limit, condition);
		return condition();
	};
	const std::string others = R"(, "advanced": {"steamvr_menu": false, "show_in_discord": )";
	write_settings(others + "false}");
	CHECK(comes(4s, [] { return tracked("shauna_fbt_simulation_waist"); }));
	wait(1500ms);
	CHECK(discord.arrived() == 0);

	write_settings(R"(, "advanced": {"steamvr_menu": false})");
	CHECK(comes(4s, [&] { return discord.cards().size() == 1; }));
	const auto heard = discord.heard();
	CHECK(not heard.empty() and heard[0].content["client_id"] == names::discord_application);
	auto card = [&] { const auto all = discord.cards(); return all.empty() ? nlohmann::json() : all.back(); };
	const auto first = card();
	CHECK(first["details"] == text("discord.details", "es") and first["state"] == "Visor de prueba");
	CHECK(first["assets"]["large_image"] == names::discord_picture);
	CHECK(first["buttons"].size() == 2 and first["buttons"][0]["url"] == names::page and first["buttons"][1]["url"] == "https://" + std::string(names::discord_invite));
	for (const auto & i: first["buttons"])
		CHECK(i["label"].get<std::string>().size() <= 32);
	wait(1500ms);
	CHECK(discord.cards().size() == 1);
	CHECK(logged(text("discord.shown", "es")));

	std::ofstream(directory / "settings.json", std::ios::binary) << R"({"language": "en", "height_cm": 170)" << others << "true}}";
	CHECK(comes(8s, [&] { return card()["details"] == text("discord.details", "en"); }));
	CHECK(card()["timestamps"] == first["timestamps"] and card()["buttons"][0]["label"] == text("discord.download", "en"));

	write_settings(R"(, "enabled": false)" + others + "true}");
	CHECK(comes(4s, [&] { return card().is_null() and discord.left() == 1; }));
	write_settings(others + "true}");
	CHECK(comes(8s, [&] { return discord.arrived() == 2 and not card().is_null(); }));
	provider->Cleanup();
	CHECK(soon([&] { return card().is_null() and discord.left() == 2; }));
	if (failures)
		std::puts(host.log.c_str());
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int test_headsets(const std::function<pose(float)> & hand)
{
	write_settings(R"(, "advanced": {"steamvr_menu": false})");
	const auto connection = directory / "connection.json";
	wait(4s, [&] { return tracked("shauna_fbt_simulation_waist") and fs::exists(connection); });
	wait(2500ms);
	std::stringstream text;
	text << std::ifstream(connection).rdbuf();
	const auto json = nlohmann::json::parse(text.str(), nullptr, false);
	CHECK(json.is_object());
	const uint16_t port = uint16_t(std::stoi(json["url"].get<std::string>().substr(17)));
	const std::string key = json["key"];
	auto state = [&] { return nlohmann::json::parse(ask(port, key, "GET", "/v1/state").body); };

	std::map<std::string, Eigen::Vector3f> right_place;
	for (const auto & [serial, _]: joints)
		right_place[serial] = position(serial);

	const auto touch = *known_grip("oculus_touch", 0), index = *known_grip("knuckles", 0), wand = *known_grip("vive_controller", 0), mixed = *known_grip("holographic_controller", 0);
	const device_info quest_2_touch{"Miramar (left Controller)", "Oculus", "oculus", "oculus_touch", "oculus_quest2_controller_left"};
	const device_info touch_plus{"Meta Quest 3 (left Controller)", "Meta", "oculus", "oculus_touch", "oculus_quest_plus_controller_left"};
	const device_info knuckles{"Knuckles left", "Valve", "lighthouse", "knuckles", "{indexcontroller}valve_controller_knu_1_0_left"};
	const device_info vive_wand{"Vive. Controller MV", "HTC", "lighthouse", "vive_controller", "vr_controller_vive_1_5"};
	const grip_offset other{{0.004f, -0.012f, 0.115f}, {25, 3, 0}};
	using s = simulated;
	const std::vector<simulated> all{
	        {.name = "Meta Quest 2", .headset = {"Miramar", "Oculus", "oculus", "", "generic_hmd"}, .controller = quest_2_touch, .grip = touch, .source = s::by_table, .unsure = true},
	        {.name = "Meta Quest 3 / 3S", .headset = {"Meta Quest 3", "Oculus", "oculus", "", ""}, .controller = touch_plus, .grip = other, .source = s::by_model, .invented = true, .unsure = true},
	        {.name = "Meta Quest 3", .headset = {"Meta Quest 3", "Meta", "vrlink", "", ""}, .controller = touch_plus, .grip = other, .source = s::by_model, .invented = true},
	        {.name = "Meta Quest 3S", .headset = {"Meta Quest 3S", "Meta", "vrlink", "", ""}, .controller = touch_plus, .grip = other, .source = s::by_model, .invented = true},
	        {.name = "Meta Quest 3S", .headset = {"Ventura", "Oculus", "oculus", "", ""}, .controller = touch_plus, .grip = other, .source = s::by_model},
	        {.name = "Meta Quest Pro", .headset = {"Meta Quest Pro", "Oculus", "oculus", "", "generic_hmd"}, .controller = {"Meta Quest Pro (left Controller)", "Meta", "oculus", "oculus_touch", "oculus_quest_pro_controller_left"}, .grip = touch, .source = s::by_table},
	        {.name = "Oculus Rift S", .headset = {"Oculus Rift S", "Oculus", "oculus", "rift", "generic_hmd"}, .controller = {"Oculus Rift S (left Controller)", "Oculus", "oculus", "oculus_touch", "oculus_rifts_controller_left"}, .grip = touch, .source = s::by_table},
	        {.name = "PICO 4", .headset = {"PICO 4", "ByteDance", "vrlink", "", "generic_hmd"}, .controller = {"PICO 4 (left Controller)", "ByteDance", "vrlink", "pico_controller", "{vrlink}/rendermodels/pico_4_controller_left"}, .grip = other, .source = s::by_model},
	        {.name = "Valve Index", .headset = {"Index", "Valve", "lighthouse", "indexhmd", ""}, .controller = knuckles, .grip = index, .source = s::by_table},
	        {.name = "HTC Vive", .headset = {"Vive. MV", "HTC", "lighthouse", "vive", "generic_hmd"}, .controller = vive_wand, .grip = wand, .source = s::by_table, .sides = false},
	        {.name = "HTC Vive Pro 2", .headset = {"VIVE_Pro 2 MV", "HTC", "lighthouse", "vive_pro", ""}, .controller = knuckles, .grip = index, .source = s::by_table, .invented = true},
	        {.name = "HTC Vive Cosmos", .headset = {"Vive Cosmos", "HTC", "vive_eyes", "vive_cosmos", ""}, .controller = {"Vive Cosmos Controller left", "HTC", "vive_eyes", "vive_cosmos_controller", "cosmos_left"}, .grip = other, .source = s::general, .invented = true},
	        {.name = "HP Reverb G2", .headset = {"HP Reverb G2", "WindowsMR", "holographic", "holographic_hmd", ""}, .controller = {"WindowsMR", "WindowsMR", "holographic", "hpmotioncontroller", "g2_left"}, .grip = mixed, .source = s::by_table, .invented = true},
	        {.name = "Lenovo Explorer", .headset = {"Lenovo Explorer", "WindowsMR", "holographic", "holographic_hmd", ""}, .controller = {"WindowsMR", "WindowsMR", "holographic", "holographic_controller", "wmr_left"}, .grip = mixed, .source = s::by_table},
	        {.name = "Steam Frame", .headset = {"", "Valve", "", "frame_hmd", ""}, .controller = {"Frame left", "Valve", "", "frame_controller", "frame_left"}, .grip = other, .source = s::by_model, .invented = true},
	        {.name = "PlayStation VR2", .headset = {"PlayStation VR2", "Sony", "playstation_vr2", "", ""}, .controller = {"PlayStation VR2 Sense left", "", "playstation_vr2", "playstation_vr2_sense", "sense_left"}, .grip = other, .source = s::general, .invented = true},
	        {.name = "Bigscreen Beyond", .headset = {"Beyond", "Bigscreen", "lighthouse", "", ""}, .controller = knuckles, .grip = index, .source = s::by_table, .invented = true},
	        {.name = "Pimax Crystal", .headset = {"Pimax Crystal", "Pimax", "aapvr", "", ""}, .controller = knuckles, .grip = index, .source = s::by_table, .invented = true},
	        {.name = "Varjo Aero", .headset = {"Aero", "Varjo", "lighthouse", "", ""}, .controller = knuckles, .grip = index, .source = s::by_table, .invented = true},
	        {.name = "Acme ZX-9000", .headset = {"ZX-9000", "Acme", "acme", "", ""}, .controller = {"Acme left", "Acme", "acme", "acme_controller", "acme_left"}, .grip = other, .source = s::general, .known = false, .invented = true},
	        {.name = "Acme ZX-9000", .headset = {"ZX-9000", "Acme", "acme", "", ""}, .controller = {"", "", "", "", ""}, .grip = touch, .source = s::general, .sides = false, .known = false, .invented = true},
	};

	device_info last_headset, last_controller;
	for (const auto & i: all)
	{
		{
			std::lock_guard lock(host.mutex);
			host.log.clear();
			auto fill = [](device & d, const device_info & info, bool right) {
				auto set = [&](int id, std::string text) {
					if (const auto at = text.find("left"); right and at != std::string::npos)
						text.replace(at, 4, "right");
					d.set(id, text);
				};
				set(vr::Prop_ModelNumber_String, info.model);
				set(vr::Prop_ManufacturerName_String, info.manufacturer);
				set(vr::Prop_TrackingSystemName_String, info.system);
				set(vr::Prop_ControllerType_String, info.type);
				set(vr::Prop_RenderModelName_String, info.render_model);
			};
			fill(host.devices[0], i.headset, false);
			host.devices.erase(2);
			host.resources.clear();
			for (int side: {0, 1})
			{
				auto & controller = host.devices[side ? 3 : 1];
				fill(controller, i.controller, side);
				controller.set(vr::Prop_ControllerRoleHint_Int32, int32_t(not i.sides ? vr::TrackedControllerRole_Invalid : side ? vr::TrackedControllerRole_RightHand :
				                                                                                                                vr::TrackedControllerRole_LeftHand));
				auto grip = i.grip;
				if (side)
				{
					grip.position[0] *= -1;
					grip.rotation[1] *= -1;
					grip.rotation[2] *= -1;
				}
				controller.current = controller_for(hand(side ? 1 : -1), grip);
				if (i.source != s::by_model)
					continue;
				const auto model = controller.string(vr::Prop_RenderModelName_String);
				const auto end = model.find('}');
				const auto base = model.substr(model.find_last_of("/}") + 1);
				host.resources[(end == std::string::npos ? "" : model.substr(0, end + 1) + "/") + "rendermodels/" + base + "/" + base + ".json"] =
				        nlohmann::json{{"components", {{"openxr_grip", {{"component_local", {{"origin", grip.position}, {"rotate_xyz", grip.rotation}}}}}}}}.dump();
			}
		}
		const std::string source = i.source == s::by_model ? "la del modelo del mando" : i.source == s::by_table ? "la de la tabla de mandos conocidos" :
		                                                                                                           "la general";
		const bool new_headset = i.headset != last_headset, new_controller = i.controller != last_controller;
		last_headset = i.headset;
		last_controller = i.controller;
		wait(2500ms, [&] { return state()["headset"] == i.name and (not new_headset or logged("Visor: ")) and (not new_controller or logged("pose de agarre: ")); });
		wait(350ms);
		const auto now = state();
		CHECK(now["headset"] == i.name and now["headset_unsure"] == i.unsure);
		CHECK(logged("Visor: " + std::string(i.name) + ";") == new_headset and logged("pose de agarre: " + source) == new_controller);
		CHECK(logged("Este visor funciona como los demás") == (new_headset and not i.known));
		CHECK(logged("Para añadir este mando") == (new_controller and i.source == s::general));
		float worst = 0;
		for (const auto & [serial, _]: joints)
		{
			CHECK(tracked(serial));
			worst = std::max(worst, (position(serial) - right_place[serial]).norm());
		}
		CHECK(worst < (i.source == s::general ? 0.06f : 0.01f));
		std::printf("%-20s %-36s el cuerpo se aparta %4.1f mm%s\n", i.name, source.c_str(), worst * 1000, i.invented ? "  (nombres supuestos)" : "");
	}

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	if (failures)
		std::puts(host.log.c_str());
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}

int main(int argc, char ** argv)
{
	if (argc > 1 and argv[1] == std::string_view(fake_game::argument))
	{
		std::this_thread::sleep_for(100s);
		return 0;
	}
	fake_game::own = fs::absolute(argv[0]);
	directory = fs::temp_directory_path() / ("fbt-steamvr-" + std::to_string(std::random_device{}()));
	fs::create_directories(directory);
#ifdef _WIN32
	_wputenv_s(L"SHAUNA_FBT_SIMULATION_DIR", directory.c_str());
	SetEnvironmentVariableA("VR_OVERRIDE", SHAUNA_FBT_SIMULATION_FAKE_RUNTIME);
	SetEnvironmentVariableW(L"SHAUNA_FBT_SIMULATION_DIR", directory.c_str());
	const auto library = LoadLibraryA(argv[1]);
	const auto factory = library ? reinterpret_cast<void * (*)(const char *, int *)>(reinterpret_cast<void *>(GetProcAddress(library, "HmdDriverFactory"))) : nullptr;
#else
	setenv("SHAUNA_FBT_SIMULATION_DIR", directory.c_str(), 1);
	setenv("VR_OVERRIDE", SHAUNA_FBT_SIMULATION_FAKE_RUNTIME, 1);
	fs::create_directories(directory / "bin");
	std::ofstream(directory / "bin" / "pw-play") << "#!/bin/sh\necho \"$1\" >> '" << (directory / "played.txt").string() << "'\n";
	fs::permissions(directory / "bin" / "pw-play", fs::perms::owner_all);
	setenv("PATH", (directory / "bin").c_str(), 1);
	void * library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (not library)
		std::puts(dlerror());
	const auto factory = library ? reinterpret_cast<void * (*)(const char *, int *)>(dlsym(library, "HmdDriverFactory")) : nullptr;
#endif
	CHECK(factory);
	if (not factory)
		return finish();

	int code = 0;
	CHECK(not factory("IVRSomethingElse_001", &code) and code == vr::VRInitError_Init_InterfaceNotFound);
	provider = static_cast<vr::IServerTrackedDeviceProvider *>(factory(vr::IServerTrackedDeviceProvider_Version, &code));
	CHECK(provider);

	const std::string_view only = argc > 2 ? argv[2] : "";
	write_settings(only == "space_drag" ? R"(, "legs_by_hand": false)" : only == "discord" ? R"(, "advanced": {"steamvr_menu": false, "show_in_discord": false})" : "");
	if (only == "legs" or only == "simple" or only == "bed")
		std::ofstream(directory / "press.txt") << "\n\n";
	if (only == "bed")
		std::ofstream(directory / "bed.txt") << "\n";
	if (only.empty())
		std::ofstream(directory / "still-hands.txt") << SHAUNA_FBT_SIMULATION_VERSION << "\n";
	CHECK(provider->Init(&host) == vr::VRInitError_None);
	wait(100ms);
	CHECK(host.trackers.empty());

	const pose head{{0.4, 0.936f * user_height, -0.3}, Eigen::Quaternionf(Eigen::AngleAxisf(0.5, Eigen::Vector3f::UnitY()))};
	auto hand = [&](float side) {
		const Eigen::Quaternionf orientation = head.orientation * Eigen::Quaternionf(Eigen::AngleAxisf(0.6, Eigen::Vector3f::UnitX()));
		return pose{head.position + head.orientation * Eigen::Vector3f(side * 0.3f, -0.45, -0.3), orientation};
	};
	const grip_offset left_grip{{0.02, 0.03, 0.09}, {35, 5, 0}};
	const auto right_grip = *known_grip("knuckles", 1);
	const std::string left_model = R"({"components": {"openxr_grip": {"component_local": {"origin": [0.02, 0.03, 0.09], "rotate_xyz": [35, 5, 0]}}}})";
	{
		std::lock_guard lock(host.mutex);
		auto & headset = host.devices[0];
		headset.set(vr::Prop_DeviceClass_Int32, int32_t(vr::TrackedDeviceClass_HMD));
		headset.set(vr::Prop_ModelNumber_String, "Visor de prueba");
		headset.set(vr::Prop_TrackingSystemName_String, "prueba");
		headset.set(vr::Prop_CurrentUniverseId_Uint64, universe);
		headset.set(vr::Prop_DriverProvidedChaperoneJson_String, R"({"universes": [{"universeID": ")" + std::to_string(universe) + R"(", "standing": {"translation": [0, 1.25, 0], "yaw": 0.3}}]})");
		headset.current = raw(head);

		auto & left = host.devices[1];
		left.set(vr::Prop_DeviceClass_Int32, int32_t(vr::TrackedDeviceClass_Controller));
		left.set(vr::Prop_ControllerRoleHint_Int32, int32_t(vr::TrackedControllerRole_LeftHand));
		left.set(vr::Prop_ModelNumber_String, "Mando izquierdo");
		left.set(vr::Prop_ControllerType_String, "oculus_touch");
		left.set(vr::Prop_RenderModelName_String, "{oculus}/rendermodels/mando_left");
		host.resources["{oculus}/rendermodels/mando_left/mando_left.json"] = left_model;
		left.current = controller_for(hand(-1), left_grip);

		auto & other = host.devices[2];
		other = left;
		other.set(vr::Prop_ModelNumber_String, "Otra mano izquierda");
		other.current.reset();

		auto & right = host.devices[3];
		right.set(vr::Prop_DeviceClass_Int32, int32_t(vr::TrackedDeviceClass_Controller));
		right.set(vr::Prop_ControllerRoleHint_Int32, int32_t(vr::TrackedControllerRole_RightHand));
		right.set(vr::Prop_ModelNumber_String, "Mando derecho");
		right.set(vr::Prop_ControllerType_String, "knuckles");
		right.set(vr::Prop_RenderModelName_String, "sin_modelo");
		right.current = controller_for(hand(1), right_grip);

		host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_chest"] = "TrackerRole_None";
	}
	if (argc > 2 and std::string_view(argv[2]) == "space_drag")
		return test_space_drag();
	if (only == "legs")
		return test_legs();
	if (only == "simple")
		return test_simple_mode();
	if (only == "bed")
		return test_bed(head);
	if (argc > 2 and std::string_view(argv[2]) == "menu")
		return test_menu();
	if (argc > 2 and std::string_view(argv[2]) == "calibration")
		return test_calibration(head);
	if (only == "discord")
		return test_discord();
	if (argc > 2 and std::string_view(argv[2]) == "headsets")
		return test_headsets(hand);
	wait(3s, [] { return tracked("shauna_fbt_simulation_waist"); });
	wait(2500ms);

	std::unique_lock look(host.mutex);
	CHECK(host.trackers.size() == joints.size());
	CHECK(host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_chest"] == "TrackerRole_None");
	CHECK(host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_waist"] == "TrackerRole_Waist");
	CHECK(host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_left_foot"] == "TrackerRole_LeftFoot");
	CHECK(host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_right_knee"] == "TrackerRole_RightKnee");
	CHECK(host.settings["trackers|/devices/shauna_fbt_simulation/shauna_fbt_simulation_right_elbow"] == "TrackerRole_RightElbow");
	CHECK(host.written_settings == 7);
	CHECK(std::abs(host.prediction - 0.02f) < 1e-6);
	{
		const auto & hip = host.devices[tracker("shauna_fbt_simulation_waist").index];
		CHECK(hip.string(vr::Prop_ControllerType_String) == "vive_tracker_waist");
		const auto resources = fs::path(argv[1]).parent_path().parent_path().parent_path() / "resources";
		int found = 0;
		for (const auto & [serial, i]: host.trackers)
		{
			auto exists = [&](const std::string & path) {
				constexpr std::string_view start = "{shauna_fbt_simulation}/";
				const bool good = path.starts_with(start) and fs::is_regular_file(resources / path.substr(start.size()));
				CHECK(good);
				found += good;
			};
			const auto & device = host.devices.at(i.index);
			const auto model = device.string(vr::Prop_RenderModelName_String);
			for (const char * extension: {".obj", ".mtl", ".png"})
				exists(model + model.substr(model.rfind('/')) + extension);
			for (auto icon: {vr::Prop_NamedIconPathDeviceOff_String, vr::Prop_NamedIconPathDeviceSearching_String, vr::Prop_NamedIconPathDeviceSearchingAlert_String, vr::Prop_NamedIconPathDeviceReady_String, vr::Prop_NamedIconPathDeviceReadyAlert_String, vr::Prop_NamedIconPathDeviceNotReady_String, vr::Prop_NamedIconPathDeviceStandby_String, vr::Prop_NamedIconPathDeviceAlertLow_String})
				exists(device.string(icon));
		}
		CHECK(found == 8 * 11);
		CHECK(hip.string(vr::Prop_SerialNumber_String) == "shauna_fbt_simulation_waist");
		CHECK(hip.properties.at(vr::Prop_CurrentUniverseId_Uint64).data == host.devices[0].properties.at(vr::Prop_CurrentUniverseId_Uint64).data);
	}
	look.unlock();

	settings expected_settings;
	expected_settings.user_height = user_height;
	expected_settings.language = "es";
	auto expected = [&](const settings & s, const std::array<std::optional<pose>, 2> & hands) {
		body_simulation body(directory, {});
		body.apply(s);
		std::optional<body_simulation::output> out;
		for (int i = 0; i < 400; ++i)
			out = body.update({.time = 1'000'000'000 + i * 11'111'111ll, .head = head, .hands = hands});
		return *out;
	};
	auto compare = [&](const char * what, const body_simulation::output & body) {
		float worst = 0, turned = 0;
		for (const auto & [serial, joint]: joints)
		{
			CHECK(tracked(serial));
			const auto p = tracker(serial).last;
			const auto wanted = raw(body.joints[joint]);
			worst = std::max(worst, (position(serial) - wanted.position).norm());
			turned = std::max(turned, Eigen::Quaternionf(p.qRotation.w, p.qRotation.x, p.qRotation.y, p.qRotation.z).angularDistance(wanted.orientation));
			CHECK(p.qWorldFromDriverRotation.w == 1 and p.qDriverFromHeadRotation.w == 1);
		}
		std::printf("%s: el tracker que más se aparta está a %.2f mm y %.2f grados\n", what, worst * 1000, turned * 57.29578f);
		CHECK(worst < 0.01f);
		CHECK(turned < 0.05f);
	};
	const auto standing = expected(expected_settings, {hand(-1), hand(1)});
	compare("de pie", standing);
	CHECK(position("shauna_fbt_simulation_left_foot").y() + origin < 0.2f and position("shauna_fbt_simulation_left_foot").y() + origin > -0.05f);
	CHECK(position("shauna_fbt_simulation_waist").y() + origin > 0.7f);
	const auto wrong = expected(expected_settings, {pose{head.position + (controller_for(hand(-1), left_grip).position + Eigen::Vector3f(0, origin, 0) - head.position), controller_for(hand(-1), left_grip).orientation}, hand(1)});
	CHECK((wrong.joints[body_solver::left_elbow].position - standing.joints[body_solver::left_elbow].position).norm() > 0.02f);

	const int before = tracker("shauna_fbt_simulation_waist").updates;
	wait(2s);
	const float rate = (tracker("shauna_fbt_simulation_waist").updates - before) / 2.f;
	std::printf("%.1f poses por segundo\n", rate);
	CHECK(rate > 60 and rate < 95);

	const auto place = position("shauna_fbt_simulation_waist");
	{
		std::lock_guard lock(host.mutex);
		host.devices[0].current.reset();
	}
	wait(500ms);
	CHECK(tracked("shauna_fbt_simulation_waist"));
	wait(1200ms);
	CHECK(not tracked("shauna_fbt_simulation_waist"));
	CHECK(tracker("shauna_fbt_simulation_waist").last.deviceIsConnected);
	CHECK((position("shauna_fbt_simulation_waist") - place).norm() < 0.01f);
	{
		std::lock_guard lock(host.mutex);
		host.devices[0].current = raw(head);
	}
	wait(1s, [] { return tracked("shauna_fbt_simulation_waist"); });
	CHECK(tracked("shauna_fbt_simulation_waist"));

	{
		std::lock_guard lock(host.mutex);
		host.devices[1].current.reset();
	}
	wait(600ms);
	CHECK(tracked("shauna_fbt_simulation_left_elbow"));
	{
		std::lock_guard lock(host.mutex);
		host.devices[1].current = controller_for(hand(-1), left_grip);
	}

	write_settings(R"(, "trackers": {"feet": false, "elbows": false})");
	wait(2s, [] { return not tracked("shauna_fbt_simulation_left_foot"); });
	wait(100ms);
	CHECK(not tracker("shauna_fbt_simulation_left_foot").last.deviceIsConnected);
	CHECK(not tracker("shauna_fbt_simulation_right_elbow").last.deviceIsConnected);
	CHECK(tracked("shauna_fbt_simulation_waist") and tracked("shauna_fbt_simulation_left_knee"));

	write_settings(R"(, "trackers": )");
	wait(1300ms);
	CHECK(tracked("shauna_fbt_simulation_waist") and not tracked("shauna_fbt_simulation_left_foot"));
	CHECK(logged("Hay un error en los ajustes"));

	{
		std::lock_guard lock(host.mutex);
		host.devices[3].current = controller_for(hand(1), {{0, 0, 0.05f}, {45, 0, 0}});
	}
	write_settings(R"(, "advanced": {"grip": {"right": {"position": [0, 0, 0.05], "rotation": [45, 0, 0]}}})");
	wait(2s, [] { return tracked("shauna_fbt_simulation_left_foot"); });
	wait(2500ms);
	compare("con el agarre de los ajustes", standing);

	{
		char answer[256];
		auto * driver = tracker("shauna_fbt_simulation_waist").driver;
		driver->DebugRequest("feet 1", answer, sizeof(answer));
		wait(200ms);
		driver->DebugRequest("feet 0", answer, sizeof(answer));
		wait(100ms);
	}

	write_settings(R"(, "enabled": false)");
	wait(2s, [] { return not tracked("shauna_fbt_simulation_waist"); });
	wait(100ms);
	CHECK(not tracker("shauna_fbt_simulation_waist").last.deviceIsConnected);

	{
		char answer[256];
		auto * driver = tracker("shauna_fbt_simulation_waist").driver;
		driver->DebugRequest("feet 3", answer, sizeof(answer));
		CHECK(std::strstr(answer, "\"feet\": 3"));
		driver->DebugRequest("feet 9", answer, sizeof(answer));
		CHECK(std::strstr(answer, "\"feet\": 3"));
		char tiny[4];
		driver->DebugRequest("status", tiny, sizeof(tiny));
		CHECK(std::strlen(tiny) == 3);
		driver->DebugRequest("feet 0", answer, sizeof(answer));
	}

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	CHECK(logged("Visor: Visor de prueba; SteamVR lo llama «Visor de prueba» (prueba)"));
	CHECK(logged("El suelo de SteamVR está a -1.25 m"));
	CHECK(logged("Mano izquierda: Mando izquierdo (oculus_touch); pose de agarre: la del modelo del mando"));
	CHECK(logged("Mano derecha: Mando derecho (knuckles); pose de agarre: la de la tabla de mandos conocidos"));
	CHECK(logged("Mano derecha: Mando derecho (knuckles); pose de agarre: la de los ajustes"));
	CHECK(not logged("Otra mano izquierda"));
	CHECK(logged("Las manos no se dejan quietas") and fs::exists(directory / "still-hands.txt"));
	std::ifstream file(directory / "log.txt", std::ios::binary);
	std::stringstream content;
	content << file.rdbuf();
	file.close();
	CHECK(content.str().find("Visor de prueba") != std::string::npos);

	host.trackers.clear();
	host.written_settings = 0;
	host.rejected = "shauna_fbt_simulation_chest";
	write_settings("");
	CHECK(provider->Init(&host) == vr::VRInitError_None);
	wait(3s, [] { return tracked("shauna_fbt_simulation_right_elbow"); });
	CHECK(host.trackers.size() == joints.size() - 1);
	CHECK(host.written_settings == 0);
	CHECK(fs::exists(directory / "log-previous.txt"));

	{
		std::lock_guard lock(host.mutex);
		host.devices.erase(1);
		host.devices.erase(2);
		for (int i: {3, 4})
		{
			auto & wand = host.devices[i == 3 ? 3 : 40];
			wand.set(vr::Prop_DeviceClass_Int32, int32_t(vr::TrackedDeviceClass_Controller));
			wand.set(vr::Prop_ControllerRoleHint_Int32, int32_t(vr::TrackedControllerRole_Invalid));
			wand.set(vr::Prop_ControllerType_String, "vive_controller");
			wand.set(vr::Prop_ModelNumber_String, i == 3 ? "Vara derecha" : "Vara izquierda");
			wand.set(vr::Prop_RenderModelName_String, "vara");
			wand.current = controller_for(hand(i == 3 ? 1 : -1), *known_grip("vive_controller", 0));
		}
		host.log.clear();
	}
	wait(2500ms);
	CHECK(logged("Mano derecha: Vara derecha"));
	CHECK(logged("Mano izquierda: Vara izquierda"));

	for (auto & [_, i]: host.trackers)
		i.driver->Deactivate();
	provider->Cleanup();
	if (failures)
		std::puts(host.log.c_str());

	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}
