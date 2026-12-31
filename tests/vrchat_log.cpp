#include "shauna/fbt/simulation/core/vrchat_log.h"

#include <cstdio>

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;
static int failures = 0;
#define CHECK(cond)                                                  \
	do                                                           \
	{                                                            \
		if (not(cond))                                       \
		{                                                    \
			++failures;                                  \
			printf("FALLO línea %d: %s\n", __LINE__, #cond); \
		}                                                    \
	} while (0)

int main()
{
	const auto path = std::filesystem::temp_directory_path() / "prueba_vrchat_log.txt";
	const std::string debug = "2026.12.31 03:47:00 Debug      -  ";
	std::ofstream out(path, std::ios::binary);
	auto write = [&](const std::string & text) { out << text; out.flush(); };

	vrchat_calibration calibration;
	log_follower log;
	auto now = vrchat_calibration::clock::now();
	auto read = [&] { log.read([&](std::string_view line) { calibration.read(line, now); }); return calibration.active(now); };

	write(debug + "[VRCTrackingManager] [IK Debug Log] Preparing for calibration...\r\n");
	log.open(path, true);
	CHECK(not read());

	write(debug + "Preparing for calibration...\r\n");
	CHECK(not read());

	write(debug + "[VRCTrackingManager] [IK Debug Log] Preparing for ");
	CHECK(not read());
	write("calibration...\r\n");
	CHECK(read());
	now += 20s;
	CHECK(read());

	write(debug + "[VRCTrackingManager] [IK Debug Log] Calibrating trackers...\r\n" +
	      debug + "[VRCTrackingSteam] [IK Debug Log] [Steam] Avatar calibration for tracker: shauna_fbt_simulation_waist as 13 (primary)\r\n" +
	      debug + "[VRCTrackingSteam] [IK Debug Log] [Steam] Avatar calibration for tracker: shauna_fbt_simulation_left_knee as 11 (primary)\r\n" +
	      debug + "[VRCTrackingSteam] [IK Debug Log] [Steam] Avatar calibration for tracker: shauna_fbt_simulation_right_knee as 12 (primary)\r\n");
	CHECK(not calibration.take_calibrated());
	CHECK(read());
	CHECK(calibration.take_calibrated());
	CHECK(not calibration.take_calibrated());
	CHECK(calibration.take_wrong_feet() == "shauna_fbt_simulation_left_knee, shauna_fbt_simulation_right_knee");
	CHECK(not calibration.take_wrong_feet());
	now += 1s;
	CHECK(not read());

	write(debug + "[VRCTrackingManager] [IK Debug Log] Preparing for calibration...\r\n" +
	      debug + "[VRCTrackingManager] [IK Debug Log] Calibrating trackers...\r\n" +
	      debug + "[VRCTrackingSteam] [IK Debug Log] [Steam] Avatar calibration for tracker: shauna_fbt_simulation_left_foot as 11 (primary)\r\n");
	CHECK(read());
	CHECK(not calibration.take_wrong_feet());

	now += 1s;
	CHECK(not read());
	write(debug + "[VRCTrackingManager] [IK Debug Log] Preparing for calibration...\r\n");
	CHECK(read());
	now += 121s;
	CHECK(not read());

	{
		automatic_triggers triggers;
		CHECK(not triggers.value(now));
		triggers.begin(now);
		int pulls = 0;
		bool pulled = false;
		for (auto t = 0ms; t < 20s; t += 10ms)
		{
			const auto value = triggers.value(now + t);
			if (t < 1s)
				CHECK(value == 0.f);
			if (t > 6s)
				CHECK(not value);
			if (value.value_or(0) > 0 and not pulled)
				++pulls;
			pulled = value.value_or(0) > 0;
		}
		CHECK(pulls == 3);
		triggers.begin(now);
		CHECK(triggers.value(now + 1300ms) == 1.f);
		triggers.end();
		CHECK(not triggers.value(now + 1300ms));
	}

	out.close();
	log = {};
	std::filesystem::remove(path);
	printf(failures ? "%d fallos\n" : "todo correcto\n", failures);
	return failures != 0;
}
