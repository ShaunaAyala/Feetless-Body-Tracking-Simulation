#include "check.h"
#include "shauna/fbt/simulation/core/device_names.h"
#include "shauna/fbt/simulation/core/sound.h"
#include "shauna/fbt/simulation/core/vrchat_options.h"
#include "shauna/fbt/simulation/core/vrchat_triggers.h"
#include "udp_listener.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace
{
void messages()
{
	CHECK(osc_message("/input/UseLeft", 1) == std::string("/input/UseLeft\0\0,i\0\0\0\0\0\1", 24));
	CHECK(osc_message("/input/UseRight", 0) == std::string("/input/UseRight\0,i\0\0\0\0\0\0", 24));
	CHECK(osc_message("/abc", 258) == std::string("/abc\0\0\0\0,i\0\0\0\0\1\2", 16));
}

void pull()
{
	udp_listener vrchat;
	const auto start = clock_type::now();
	auto play = [&](vrchat_triggers & triggers, std::chrono::milliseconds duration, bool enabled = true) {
		int gave_up = 0;
		for (auto t = 0ms; t < duration; t += 10ms)
			gave_up += triggers.update(start + t, enabled, vrchat.port());
		return gave_up;
	};
	const auto left_off = osc_message("/input/UseLeft", 0), left_on = osc_message("/input/UseLeft", 1);
	const auto right_off = osc_message("/input/UseRight", 0), right_on = osc_message("/input/UseRight", 1);
	const std::vector released{left_off, right_off}, pulled{left_on, right_on};
	auto expected = [&](int pulls) {
		auto res = released;
		for (int i = 0; i < pulls; ++i)
		{
			res.insert(res.end(), pulled.begin(), pulled.end());
			res.insert(res.end(), released.begin(), released.end());
		}
		return res;
	};
	{
		vrchat_triggers triggers;
		CHECK(play(triggers, 8s) == 0);
		CHECK(vrchat.read().empty());

		triggers.begin(start);
		CHECK(play(triggers, 8s) == 1);
		CHECK(vrchat.read() == expected(3));

		triggers.begin(start);
		CHECK(play(triggers, 1300ms) == 0);
		triggers.end();
		CHECK(play(triggers, 8s) == 0);
		CHECK(vrchat.read() == expected(1));

		triggers.begin(start);
		CHECK(play(triggers, 8s, false) == 0);
		CHECK(vrchat.read().empty());

		triggers.begin(start);
		play(triggers, 1300ms);
		CHECK(play(triggers, 10ms, false) == 0);
		CHECK(vrchat.read() == expected(1));
		triggers.begin(start);
		play(triggers, 1300ms);
	}
	CHECK(vrchat.read() == expected(1));
}

void options()
{
	CHECK(vrchat_options::registry_name("VRC_INPUT_OSC") == "VRC_INPUT_OSC_h1104161515");
	CHECK(vrchat_options::registry_name("UI.Settings.Osc") == "UI.Settings.Osc_h1043380067");
	CHECK(vrchat_options::registry_name("VRC_IK_ONE_HANDED_CALIBRATION") == "VRC_IK_ONE_HANDED_CALIBRATION_h1441143116");
	CHECK(vrchat_options::registry_name("LOGGING_ENABLED") == "LOGGING_ENABLED_h120798204");
	CHECK(vrchat_options::registry_name("VRC_IK_DEBUG_LOGGING") == "VRC_IK_DEBUG_LOGGING_h1722378125");
#ifdef _WIN32
	using enum vrchat_options::state;
	const char * path = "Software\\shauna.fbt.simulation.tests";
	RegDeleteTreeA(HKEY_CURRENT_USER, path);
	CHECK(vrchat_options::read(path).now == not_installed);
	bool failed = false;
	try
	{
		vrchat_options::prepare(path);
	}
	catch (const std::exception &)
	{
		failed = true;
	}
	CHECK(failed and vrchat_options::read(path).now == not_installed);

	HKEY key;
	CHECK(RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS);
	auto set = [&](const std::string & name, DWORD value) { RegSetValueExA(key, name.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value)); };
	auto get = [&](const std::string & name) {
		DWORD value = 12345, size = sizeof(value);
		RegGetValueA(key, nullptr, name.c_str(), RRF_RT_REG_DWORD, nullptr, &value, &size);
		return value;
	};
	set("LOGGING_ENABLED_h120798204", 1);
	set("VRC_INPUT_OSC_h1104161515", 0);
	set("VRC_IK_FBT_LOCOMOTION_h2043840926", 0);
	auto found = vrchat_options::read(path);
	CHECK(found.now == missing and (found.off == std::vector<std::string>{"OSC", "One Handed Calibration", "IK Debug Logging"}));
	vrchat_options::prepare(path);
	found = vrchat_options::read(path);
	CHECK(found.now == ready and found.off.empty());
	CHECK(get("VRC_INPUT_OSC_h1104161515") == 1 and get("VRC_IK_DEBUG_LOGGING_h1722378125") == 1);
	CHECK(get("VRC_IK_FBT_LOCOMOTION_h2043840926") == 0);
	DWORD values = 0;
	RegQueryInfoKeyA(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &values, nullptr, nullptr, nullptr, nullptr);
	CHECK(values == 6);
	RegCloseKey(key);
	RegDeleteTreeA(HKEY_CURRENT_USER, path);
#else
	CHECK(vrchat_options::read().now == vrchat_options::state::unsupported);
#endif
}

void sound()
{
	const auto wave = calibration_sound::make();
	uint32_t size, rate;
	std::memcpy(&size, wave.data() + 4, 4);
	std::memcpy(&rate, wave.data() + 24, 4);
	CHECK(wave.starts_with("RIFF") and size + 8 == wave.size() and rate == 48000);
	std::memcpy(&size, wave.data() + 40, 4);
	CHECK(wave.substr(36, 4) == "data" and size + 44 == wave.size());
	std::vector<int16_t> samples(size / 2);
	std::memcpy(samples.data(), wave.data() + 44, size);
	auto loudest = [&](float from, float to) {
		int res = 0;
		for (size_t i = size_t(from * rate); i < size_t(to * rate); ++i)
			res = std::max(res, std::abs(int(samples[i])));
		return res;
	};
	CHECK(loudest(0, 0.02f) > 12000 and loudest(0.07f, 0.084f) < 400 and loudest(0.085f, 0.11f) > 12000 and loudest(0.24f, 0.25f) < 400);
	CHECK(loudest(0, 0.25f) < 32767);
}

void names()
{
	auto name = [](const char * model, const char * system, headset_choice choice = headset_choice::automatic) {
		return headset_name({.model = model, .manufacturer = {}, .system = system, .type = {}, .render_model = {}}, choice);
	};
	CHECK(name("Oculus Quest2", "oculus") == "Meta Quest 2" and name("Miramar", "oculus") == "Meta Quest 2");
	CHECK(name("Meta Quest 3", "oculus") == "Meta Quest 3 / 3S" and name("Meta Quest 3", "vrlink") == "Meta Quest 3");
	CHECK(name("Meta Quest 3S", "vrlink") == "Meta Quest 3S" and name("Ventura", "oculus") == "Meta Quest 3S" and name("unknown_panther", "") == "Meta Quest 3S");
	CHECK(name("Meta Quest 3", "oculus", headset_choice::quest_3s) == "Meta Quest 3S");
	CHECK(name("Meta Quest 3S", "oculus", headset_choice::quest_3) == "Meta Quest 3");
	CHECK(name("Miramar", "oculus", headset_choice::quest_3s) == "Meta Quest 3S");
	CHECK(name("Oculus Quest2", "oculus", headset_choice::quest_3s) == "Meta Quest 2");
	CHECK(name("Index", "lighthouse", headset_choice::quest_3s) == "Valve Index");
	CHECK(name("", "").empty());
	CHECK(headset_name({.model = "", .manufacturer = "Valve", .system = "", .type = "frame_hmd", .render_model = ""}) == "Steam Frame");
	const device_info unknown{.model = "ZX-9000", .manufacturer = "Acme", .system = "acme", .type = "", .render_model = ""};
	CHECK(headset_name(unknown) == "Acme ZX-9000" and not is_known_headset(unknown) and not is_unsure_headset(unknown));
	const device_info pimax{.model = "Pimax Crystal", .manufacturer = "Pimax", .system = "", .type = "", .render_model = ""};
	CHECK(headset_name(pimax) == "Pimax Crystal" and is_known_headset(pimax));
	CHECK(headset_picture("Meta Quest 3 / 3S") == "quest-3" and headset_picture("Meta Quest 3S") == "quest-3s");
	CHECK(headset_picture("Meta Quest 2") == "quest-2" and headset_picture("HTC Vive") == "headset" and headset_picture("") == "headset");
	CHECK(controller_name({.model = "Miramar (Left Controller)", .manufacturer = "", .system = "", .type = "oculus_touch", .render_model = ""}) == "Touch");
	CHECK(controller_name({.model = "Something", .manufacturer = "", .system = "", .type = "new", .render_model = ""}) == "Something");
}
}

int main()
{
	messages();
	pull();
	options();
	sound();
	names();
	return finish();
}
