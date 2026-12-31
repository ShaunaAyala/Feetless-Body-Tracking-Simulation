#include "openvr_stand_ins.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#ifdef _WIN32
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __declspec(dllexport)
#else
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace
{
constexpr vr::TrackedDeviceIndex_t controller = 5;
constexpr vr::VRInputValueHandle_t right_stick = 77, left_stick = 78;
enum action : vr::VRActionHandle_t
{
	nothing,
	drag,
	reset,
	haptic
};

std::ofstream result;
void check(bool good, const std::string & what)
{
	result << (good ? "bien: " : "FALLO: ") << what << std::endl;
}

bool close_to(const glm::vec3 & a, const glm::vec3 & b)
{
	return glm::length(a - b) < 1e-4f;
}

struct placement
{
	glm::mat3 turn{1};
	glm::vec3 position{};

	glm::vec3 inside(const glm::vec3 & raw) const
	{
		return glm::transpose(turn) * (raw - position);
	}
};

placement from(const vr::HmdMatrix34_t & m)
{
	placement res;
	for (int i = 0; i < 3; ++i)
	{
		for (int j = 0; j < 3; ++j)
			res.turn[j][i] = m.m[i][j];
		res.position[i] = m.m[i][3];
	}
	return res;
}

struct chaperone : stand_in::chaperonesetup
{
	vr::HmdMatrix34_t live{}, working{}, shown{};
	std::vector<vr::HmdQuad_t> live_walls, working_walls;
	bool preview = false;
	int saved = 0;

	chaperone()
	{
		const float c = std::cos(0.5f), s = std::sin(0.5f);
		live = {{{c, 0, s, 1}, {0, 1, 0, -1.25f}, {-s, 0, c, 2}}};
		live_walls.push_back({{{{-1, 0, -1}}, {{-1, 2.4f, -1}}, {{1, 2.4f, -1}}, {{1, 0, -1}}}});
	}
	placement now() const
	{
		return from(preview ? shown : live);
	}

	void RevertWorkingCopy() override
	{
		working = live;
		working_walls = live_walls;
	}
	bool GetWorkingStandingZeroPoseToRawTrackingPose(vr::HmdMatrix34_t * m) override
	{
		*m = working;
		return true;
	}
	void SetWorkingStandingZeroPoseToRawTrackingPose(const vr::HmdMatrix34_t * m) override
	{
		working = *m;
	}
	bool GetWorkingCollisionBoundsInfo(vr::HmdQuad_t * quads, uint32_t * count) override
	{
		if (quads)
			std::copy(working_walls.begin(), working_walls.end(), quads);
		*count = uint32_t(working_walls.size());
		return quads;
	}
	void SetWorkingCollisionBoundsInfo(vr::HmdQuad_t * quads, uint32_t count) override
	{
		working_walls.assign(quads, quads + count);
	}
	void ShowWorkingSetPreview() override
	{
		shown = working;
		preview = true;
	}
	void HideWorkingSetPreview() override
	{
		preview = false;
	}
	bool CommitWorkingCopy(vr::EChaperoneConfigFile) override
	{
		++saved;
		return true;
	}
} room;

struct inputs;
struct system : stand_in::system
{
	glm::vec3 hand{0.3f, 1.1f, -0.2f};
	std::vector<uint32_t> events;
	bool quitting = false;
	uint64_t universe = 1234;

	uint64_t GetUint64TrackedDeviceProperty(vr::TrackedDeviceIndex_t, vr::ETrackedDeviceProperty property, vr::ETrackedPropertyError *) override
	{
		return property == vr::Prop_CurrentUniverseId_Uint64 ? universe : 0;
	}

	void GetDeviceToAbsoluteTrackingPose(vr::ETrackingUniverseOrigin origin, float, vr::TrackedDevicePose_t * poses, uint32_t count) override
	{
		std::memset(poses, 0, count * sizeof(*poses));
		if (origin != vr::TrackingUniverseRawAndUncalibrated or count <= controller)
			return;
		auto & pose = poses[controller];
		pose.bPoseIsValid = pose.bDeviceIsConnected = true;
		for (int i = 0; i < 3; ++i)
		{
			pose.mDeviceToAbsoluteTracking.m[i][i] = 1;
			pose.mDeviceToAbsoluteTracking.m[i][3] = hand[i];
		}
	}
	bool PollNextEvent(vr::VREvent_t * event, uint32_t size) override
	{
		if (events.empty())
			return false;
		std::memset(event, 0, size);
		event->eventType = events.front();
		events.erase(events.begin());
		return true;
	}
	void AcknowledgeQuit_Exiting() override
	{
		quitting = true;
		check(true, "SteamVR se cierra");
	}
} headset;

struct inputs : stand_in::input
{
	int frame = 0;
	bool second_time = false;
	bool dragging = false, resetting = false;
	int pulses = 0;
	glm::vec3 grabbed{}, left_at{};

	vr::EVRInputError SetActionManifestPath(const char * path) override
	{
		check(std::ifstream(std::filesystem::path(reinterpret_cast<const char8_t *>(path))).good(), "encuentra sus botones");
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetActionSetHandle(const char * name, vr::VRActionSetHandle_t * handle) override
	{
		*handle = 1;
		return std::strcmp(name, "/actions/main") ? vr::VRInputError_NameNotFound : vr::VRInputError_None;
	}
	vr::EVRInputError GetActionHandle(const char * name, vr::VRActionHandle_t * handle) override
	{
		*handle = nothing;
		for (auto [i, text]: {std::pair{drag, "/actions/main/in/drag"}, std::pair{reset, "/actions/main/in/reset"}, std::pair{haptic, "/actions/main/out/haptic"}})
		{
			if (not std::strcmp(name, text))
				*handle = i;
		}
		return *handle == nothing ? vr::VRInputError_NameNotFound : vr::VRInputError_None;
	}
	vr::EVRInputError UpdateActionState(vr::VRActiveActionSet_t * sets, uint32_t size, uint32_t count) override
	{
		if (count != 1 or size != sizeof(*sets) or sets->ulActionSet != 1)
			return vr::VRInputError_InvalidParam;
		step(++frame);
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetDigitalActionData(vr::VRActionHandle_t action, vr::InputDigitalActionData_t * data, uint32_t, vr::VRInputValueHandle_t) override
	{
		*data = {.bActive = true, .activeOrigin = action == drag ? right_stick : left_stick, .bState = action == drag ? dragging : resetting};
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetOriginTrackedDeviceInfo(vr::VRInputValueHandle_t origin, vr::InputOriginInfo_t * info, uint32_t) override
	{
		*info = {.devicePath = origin, .trackedDeviceIndex = origin == right_stick ? controller : vr::k_unTrackedDeviceIndexInvalid};
		return vr::VRInputError_None;
	}
	vr::EVRInputError TriggerHapticVibrationAction(vr::VRActionHandle_t action, float, float, float, float, vr::VRInputValueHandle_t) override
	{
		pulses += action == haptic;
		return vr::VRInputError_None;
	}

	void step(int n)
	{
		if (second_time)
		{
			if (n == 5)
				headset.events.push_back(vr::VREvent_Quit);
			return;
		}
		const auto moves = [&](int first, int last, glm::vec3 by) {
			if (n >= first and n < last)
				headset.hand += by / float(last - first);
		};
		if (n == 10)
		{
			check(not room.preview, "no toca nada hasta que se arrastra");
			dragging = true;
			grabbed = room.now().inside(headset.hand);
		}
		if (n == 30)
			headset.events.push_back(vr::VREvent_ChaperoneUniverseHasChanged);
		if (n == 50)
		{
			check(close_to(room.now().inside(headset.hand), grabbed), "el mundo va con la mano");
			const auto before = from(room.live), after = room.now();
			check(close_to(after.position - before.position, {0.2f, 0.1f, -0.3f}), "se mueve lo mismo que la mano");
			bool walls = room.working_walls.size() == 1;
			for (int i = 0; walls and i < 4; ++i)
			{
				const auto & a = room.live_walls[0].vCorners[i].v;
				const auto & b = room.working_walls[0].vCorners[i].v;
				glm::vec3 d = after.position + after.turn * glm::vec3(b[0], b[1], b[2]) - before.position - before.turn * glm::vec3(a[0], a[1], a[2]);
				d.y = 0;
				walls = glm::length(d) < 1e-4f and (a[1] > 0 or b[1] == 0);
			}
			check(walls, "las paredes de verdad no se mueven");
			dragging = false;
			left_at = after.position;
		}
		if (n == 65)
			check(close_to(room.now().position, left_at), "al soltar se queda ahí");
		if (n == 70)
			headset.events.push_back(vr::VREvent_DashboardActivated);
		if (n == 72)
			dragging = true;
		if (n == 82)
		{
			check(close_to(room.now().position, left_at), "con el menú de SteamVR abierto no se arrastra");
			headset.events.push_back(vr::VREvent_DashboardDeactivated);
		}
		if (n == 88)
		{
			check(close_to(room.now().position, left_at), "hay que soltar para volver a arrastrar");
			dragging = false;
		}
		if (n == 90)
			dragging = true;
		if (n == 101)
		{
			check(close_to(room.now().position, left_at + glm::vec3(0, 0, 0.2f)), "se puede arrastrar otra vez desde donde estaba");
			dragging = false;
		}
		if (n == 110)
			resetting = true;
		if (n == 113)
			resetting = false;
		if (n == 150)
		{
			check(not room.preview, "el otro stick lo deja todo en su sitio");
			check(pulses == 3, "vibra al arrastrar y al volver: " + std::to_string(pulses));
			dragging = true;
		}
		if (n == 160)
			check(room.preview, "y se puede volver a empezar");
		if (n == 161)
			headset.events.push_back(vr::VREvent_StandingZeroPoseReset);
		if (n == 170)
		{
			check(not room.preview, "al centrar la sala se olvida lo movido");
			dragging = false;
		}
		if (n == 175)
			dragging = true;
		if (n == 190)
		{
			headset.universe = 5678;
			headset.events.push_back(vr::VREvent_ChaperoneUniverseHasChanged);
			dragging = false;
		}
		if (n == 195)
		{
			check(not room.preview, "en otra sala se olvida lo movido");
			dragging = true;
		}
		if (n == 210)
		{
			check(room.preview, "movido al cerrar");
			check(room.saved == 0, "no guarda nada en SteamVR");
			result << "listo" << std::endl;
		}
		moves(11, 50, {0.2f, 0.1f, -0.3f});
		moves(52, 60, {0.1f, 0, 0});
		moves(73, 86, {0.3f, 0, 0});
		moves(91, 100, {0, 0, 0.2f});
		moves(151, 160, {0.1f, 0, 0});
		moves(162, 168, {0.1f, 0, 0});
		moves(176, 189, {0.1f, 0, 0});
		moves(196, 209, {0.1f, 0, 0});
	}
} buttons;

struct applications : stand_in::applications
{
	vr::EVRApplicationError AddApplicationManifest(const char * path, bool temporary) override
	{
		check(temporary and std::ifstream(std::filesystem::path(reinterpret_cast<const char8_t *>(path))).good(), "dice su nombre solo mientras está abierto");
		return vr::VRApplicationError_None;
	}
	vr::EVRApplicationError IdentifyApplication(uint32_t, const char * key) override
	{
		check(not std::strcmp(key, "shauna.fbt.simulation.space_drag"), "su nombre");
		return vr::VRApplicationError_None;
	}
} apps;

class core
{
public:
	virtual vr::EVRInitError Init(vr::EVRApplicationType type, const char *)
	{
		const auto path = shauna::fbt::simulation::platform::data_directory() / "space-drag-test.txt";
		buttons.second_time = std::filesystem::exists(path);
		result.open(path, std::ios::app);
		check(type == vr::VRApplication_Overlay, "se conecta");
		return vr::VRInitError_None;
	}
	virtual void Cleanup()
	{
		check(not room.preview, "al cerrarse todo queda en su sitio");
		result << "cerrado" << std::endl;
	}
	virtual vr::EVRInitError IsInterfaceVersionValid(const char *)
	{
		return vr::VRInitError_None;
	}
	virtual void * GetGenericInterface(const char * name, vr::EVRInitError * error)
	{
		*error = vr::VRInitError_None;
		if (not std::strcmp(name, vr::IVRSystem_Version))
			return static_cast<vr::IVRSystem *>(&headset);
		if (not std::strcmp(name, vr::IVRInput_Version))
			return static_cast<vr::IVRInput *>(&buttons);
		if (not std::strcmp(name, vr::IVRChaperoneSetup_Version))
			return static_cast<vr::IVRChaperoneSetup *>(&room);
		if (not std::strcmp(name, vr::IVRApplications_Version))
			return static_cast<vr::IVRApplications *>(&apps);
		*error = vr::VRInitError_Init_InterfaceNotFound;
		return nullptr;
	}
	virtual bool BIsHmdPresent()
	{
		return true;
	}
	virtual const char * GetEnglishStringForHmdError(vr::EVRInitError)
	{
		return "";
	}
	virtual const char * GetIDForVRInitError(vr::EVRInitError)
	{
		return "";
	}
} client;
}

SHAUNA_FBT_SIMULATION_EXPORT void * HmdClientCoreFactory(const char * name, int *)
{
	return std::strcmp(name, "IVRClientCore_003") ? nullptr : &client;
}
