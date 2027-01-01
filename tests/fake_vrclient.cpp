#include "openvr_stand_ins.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <glm/glm.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __declspec(dllexport)
#else
#define SHAUNA_FBT_SIMULATION_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace
{
constexpr vr::TrackedDeviceIndex_t controller = 5;
constexpr vr::TrackedDeviceIndex_t own_tracker = 7;
constexpr vr::VRInputValueHandle_t left_hand = 77, right_hand = 78;
enum action : vr::VRActionHandle_t
{
	nothing,
	trigger,
	grip,
	stick,
	button_a,
	button_b,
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
	std::filesystem::path heights;
	bool said = false;
	bool dragged = false;
	int written = 0;

	void write()
	{
		if (heights.empty())
			return;
		std::ofstream(heights, std::ios::app | std::ios::binary) << now().position.y - from(live).position.y << "\n";
		said = not dragged;
		if (++written == 10)
			std::this_thread::sleep_for(std::chrono::milliseconds(600));
	}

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
		write();
	}
	void HideWorkingSetPreview() override
	{
		preview = false;
		write();
	}
	bool CommitWorkingCopy(vr::EChaperoneConfigFile) override
	{
		++saved;
		return true;
	}
} room;

bool dashboard_open = false;

struct inputs;
struct system : stand_in::system
{
	bool sdk_told = false;
	vr::EVRInitError SetSDKVersion(uint32_t major, uint32_t, uint32_t) override
	{
		check(major == 2, "dice con qué versión se hizo");
		sdk_told = true;
		return vr::VRInitError_None;
	}

	glm::vec3 hand{0.3f, 1.1f, -0.2f};
	std::vector<uint32_t> events;
	bool quitting = false;
	uint64_t universe = 1234;

	uint64_t GetUint64TrackedDeviceProperty(vr::TrackedDeviceIndex_t, vr::ETrackedDeviceProperty property, vr::ETrackedPropertyError *) override
	{
		return property == vr::Prop_CurrentUniverseId_Uint64 ? universe : 0;
	}

	vr::ETrackedDeviceClass GetTrackedDeviceClass(vr::TrackedDeviceIndex_t i) override
	{
		return i == own_tracker or i == own_tracker - 1 ? vr::TrackedDeviceClass_GenericTracker : vr::TrackedDeviceClass_Invalid;
	}
	uint32_t GetStringTrackedDeviceProperty(vr::TrackedDeviceIndex_t i, vr::ETrackedDeviceProperty property, char * value, uint32_t size, vr::ETrackedPropertyError *) override
	{
		const std::string text = property != vr::Prop_SerialNumber_String ? "" : i == own_tracker ? "shauna_fbt_simulation_waist" : "LHR-12345678";
		std::strncpy(value, text.c_str(), size);
		return uint32_t(text.size() + 1);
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
		if (std::exchange(room.said, false))
			events.push_back(vr::VREvent_StandingZeroPoseReset);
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

struct debug : stand_in::debug
{
	uint32_t DriverDebugRequest(vr::TrackedDeviceIndex_t i, const char * request, char * answer, uint32_t size) override
	{
		check(i == own_tracker, "habla con el driver");
		std::ofstream(shauna::fbt::simulation::platform::data_directory() / "requests.txt", std::ios::app) << request << std::endl;
		const auto text = "{\"feet\": " + std::string(request).substr(5) + "}";
		std::strncpy(answer, text.c_str(), size);
		return uint32_t(text.size() + 1);
	}
} console;

struct inputs : stand_in::input
{
	bool from_file = false;
	std::string written;
	std::chrono::steady_clock::time_point since;
	bool seen = false, given = false;
	std::string pressed[2];
	bool none = false;
	int frame = 0;
	bool second_time = false;
	bool dragging = false, resetting = false;
	int pulses = 0;
	glm::vec3 grabbed{}, left_at{};
	std::optional<float> hand_down;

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
		for (auto [i, text]: {std::pair{trigger, "/actions/main/in/trigger"}, std::pair{grip, "/actions/main/in/grip"}, std::pair{stick, "/actions/main/in/stick"}, std::pair{button_a, "/actions/main/in/a"}, std::pair{button_b, "/actions/main/in/b"}, std::pair{haptic, "/actions/main/out/haptic"}})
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
		if (from_file)
		{
			const auto directory = shauna::fbt::simulation::platform::data_directory();
			const auto now = std::chrono::steady_clock::now();
			std::stringstream text;
			text << std::ifstream(directory / "press.txt").rdbuf();
			if (text.str().ends_with('\n') and text.str() != written)
			{
				written = text.str();
				since = now;
				seen = given = false;
			}
			bool last = true;
			std::istringstream lines(written);
			for (auto & i: pressed)
			{
				std::getline(lines, i);
				for (int step = int((now - since) / std::chrono::milliseconds(60)); i.contains('>'); --step)
				{
					if (step <= 0)
					{
						last = false;
						i.resize(i.find('>'));
						break;
					}
					i.erase(0, i.find('>') + 1);
				}
			}
			if (std::exchange(given, last) and last and not std::exchange(seen, true))
				std::ofstream(directory / "seen.txt", std::ios::binary) << written;
			dashboard_open = pressed[0].contains('M');
			none = pressed[0].contains('N');
			room.dragged = room.dragged or pressed[1].contains('S');
			if (not hand_down)
				hand_down = headset.hand.y;
			headset.hand.y = pressed[1].contains('U') ? std::min(*hand_down + 0.3f, headset.hand.y + 0.01f) : *hand_down;
			return vr::VRInputError_None;
		}
		step(++frame);
		pressed[0] = resetting ? "S" : "";
		pressed[1] = dragging ? "S" : "";
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetInputSourceHandle(const char * path, vr::VRInputValueHandle_t * handle) override
	{
		*handle = std::strcmp(path, "/user/hand/left") ? right_hand : left_hand;
		return vr::VRInputError_None;
	}
	bool down(vr::VRActionHandle_t action, vr::VRInputValueHandle_t hand) const
	{
		if (dashboard_open)
			return false;
		return pressed[hand == right_hand].find(" TGSAB"[action]) != std::string::npos;
	}
	vr::EVRInputError GetDigitalActionData(vr::VRActionHandle_t action, vr::InputDigitalActionData_t * data, uint32_t, vr::VRInputValueHandle_t hand) override
	{
		if (action < stick or action > button_b)
			return vr::VRInputError_WrongType;
		*data = {.bActive = not none, .activeOrigin = hand, .bState = down(action, hand)};
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetAnalogActionData(vr::VRActionHandle_t action, vr::InputAnalogActionData_t * data, uint32_t, vr::VRInputValueHandle_t hand) override
	{
		if (action != trigger and action != grip)
			return vr::VRInputError_WrongType;
		*data = {.bActive = not none, .activeOrigin = hand, .x = down(action, hand) ? 0.9f : 0.1f};
		return vr::VRInputError_None;
	}
	vr::EVRInputError GetOriginTrackedDeviceInfo(vr::VRInputValueHandle_t origin, vr::InputOriginInfo_t * info, uint32_t) override
	{
		*info = {.devicePath = origin, .trackedDeviceIndex = origin == right_hand ? controller : vr::k_unTrackedDeviceIndexInvalid};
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
			dashboard_open = true;
		if (n == 72)
			dragging = true;
		if (n == 82)
		{
			check(close_to(room.now().position, left_at), "con el menú de SteamVR abierto no se arrastra");
			dashboard_open = false;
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

bool is_menu()
{
#ifdef _WIN32
	wchar_t path[1024];
	return std::wstring_view(path, GetModuleFileNameW(nullptr, path, 1024)).ends_with(L"menu.exe");
#else
	return std::filesystem::read_symlink("/proc/self/exe").string().ends_with("menu");
#endif
}

struct overlay : stand_in::overlay
{
	static constexpr vr::VROverlayHandle_t menu = 11, icon = 12;
	vr::HmdVector2_t size{};
	uint32_t pictures = 0;
	uint32_t last = 0;
	size_t step = 0;
	bool IsDashboardVisible() override
	{
		return dashboard_open;
	}
	const char * GetOverlayErrorNameFromEnum(vr::EVROverlayError) override
	{
		return "VROverlayError_RequestFailed";
	}
	std::filesystem::path order = shauna::fbt::simulation::platform::data_directory() / "press-chest";

	vr::EVROverlayError CreateDashboardOverlay(const char * key, const char * name, vr::VROverlayHandle_t * main, vr::VROverlayHandle_t * thumbnail) override
	{
		check(not std::strcmp(key, "shauna.fbt.simulation.menu") and not std::strcmp(name, "FBT Simulation"), "está en la barra de SteamVR");
		*main = menu;
		*thumbnail = icon;
		return vr::VROverlayError_None;
	}
	vr::EVROverlayError SetOverlayFromFile(vr::VROverlayHandle_t handle, const char * path) override
	{
		check(handle == icon and std::ifstream(std::filesystem::path(reinterpret_cast<const char8_t *>(path))).good(), "tiene su icono");
		return vr::VROverlayError_None;
	}
	vr::EVROverlayError SetOverlayMouseScale(vr::VROverlayHandle_t, const vr::HmdVector2_t * scale) override
	{
		size = *scale;
		return vr::VROverlayError_None;
	}
	vr::EVROverlayError SetOverlayRaw(vr::VROverlayHandle_t handle, void * pixels, uint32_t width, uint32_t height, uint32_t bytes) override
	{
		if (handle != menu or bytes != 4 or float(width) != size.v[0] or float(height) != size.v[1])
			check(false, "el dibujo tiene su tamaño");
		if (width > 1300)
			return vr::VROverlayError_RequestFailed;
		uint32_t sum = 0;
		for (uint32_t i = 0; i < width * height; ++i)
			sum = sum * 31 + static_cast<uint32_t *>(pixels)[i];
		if (++pictures == 1)
			result << "dibujado" << std::endl;
		else if (sum == last)
			check(false, "solo se dibuja lo que cambia");
		last = sum;
		return vr::VROverlayError_None;
	}
	bool IsOverlayVisible(vr::VROverlayHandle_t) override
	{
		std::error_code ec;
		return std::filesystem::exists(order, ec);
	}
	bool PollNextOverlayEvent(vr::VROverlayHandle_t handle, vr::VREvent_t * event, uint32_t bytes) override
	{
		std::memset(event, 0, bytes);
		if (handle != menu or not IsOverlayVisible(menu))
			return false;
		const size_t now = step++;
		if (now % 4 != 0 or now / 4 > 2)
			return false;
		constexpr uint32_t types[]{vr::VREvent_MouseMove, vr::VREvent_MouseButtonDown, vr::VREvent_MouseButtonUp};
		event->eventType = types[now / 4];
		event->data.mouse.x = 910 / 960.f * size.v[0];
		event->data.mouse.y = (1 - 268 / 680.f) * size.v[1];
		event->data.mouse.button = vr::VRMouseButton_Left;
		return true;
	}
	vr::EVROverlayError DestroyOverlay(vr::VROverlayHandle_t handle) override
	{
		check(handle == menu, "se quita de la barra");
		return vr::VROverlayError_None;
	}
} dashboard;

struct applications : stand_in::applications
{
	vr::EVRApplicationError AddApplicationManifest(const char * path, bool temporary) override
	{
		check(temporary and std::ifstream(std::filesystem::path(reinterpret_cast<const char8_t *>(path))).good(), "dice su nombre solo mientras está abierto");
		return vr::VRApplicationError_None;
	}
	vr::EVRApplicationError IdentifyApplication(uint32_t, const char * key) override
	{
		check(key == std::string("shauna.fbt.simulation.") + (is_menu() ? "menu" : "space_drag"), "su nombre");
		return vr::VRApplicationError_None;
	}
	uint32_t GetCurrentSceneProcessId() override
	{
		uint32_t id = 0;
		std::ifstream(shauna::fbt::simulation::platform::data_directory() / "game.txt") >> id;
		return id;
	}
} apps;

class core
{
public:
	virtual vr::EVRInitError Init(vr::EVRApplicationType type, const char * startup)
	{
		const auto path = shauna::fbt::simulation::platform::data_directory() / (is_menu() ? "menu-test.txt" : "space-drag-test.txt");
		buttons.second_time = std::filesystem::exists(path);
		buttons.from_file = std::filesystem::exists(path.parent_path() / "press.txt");
		if (std::filesystem::exists(path.parent_path() / "bed.txt"))
			room.heights = path.parent_path() / "room.txt";
		result.open(path, std::ios::app);
		check(type == vr::VRApplication_Overlay and not startup, "se conecta");
		return vr::VRInitError_None;
	}
	virtual void Cleanup()
	{
		check(not room.preview, "al cerrarse todo queda en su sitio");
		check(headset.sdk_told, "sigue los pasos de VR_Init");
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
		if (not std::strcmp(name, vr::IVRDebug_Version))
			return static_cast<vr::IVRDebug *>(&console);
		if (not std::strcmp(name, vr::IVRInput_Version))
			return static_cast<vr::IVRInput *>(&buttons);
		if (not std::strcmp(name, vr::IVRChaperoneSetup_Version))
			return static_cast<vr::IVRChaperoneSetup *>(&room);
		if (not std::strcmp(name, vr::IVRApplications_Version))
			return static_cast<vr::IVRApplications *>(&apps);
		if (not std::strcmp(name, vr::IVROverlay_Version))
			return static_cast<vr::IVROverlay *>(&dashboard);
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

SHAUNA_FBT_SIMULATION_EXPORT void * VRClientCoreFactory(const char * name, int *)
{
	return std::strcmp(name, "IVRClientCore_003") ? nullptr : &client;
}
