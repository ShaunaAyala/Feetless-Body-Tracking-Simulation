#include "shauna/fbt/simulation/core/sound.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#ifdef _WIN32
#include <windows.h>

#include <mmsystem.h>
#else
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <string_view>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char ** environ;
#endif

namespace shauna::fbt::simulation
{
namespace
{
constexpr int sample_rate = 48000;
constexpr float duration = 0.25;

float tone(float t, float frequency, float decay)
{
	if (t < 0)
		return 0;
	const float w = 2 * std::numbers::pi_v<float> * frequency * t;
	return std::min(t / 0.0008f, 1.f) * std::exp(-t / decay) * (std::sin(w) + 0.35f * std::sin(2.7f * w));
}
}

std::string calibration_sound::make()
{
	const uint32_t samples = uint32_t(duration * sample_rate);
	std::string res;
	auto number = [&](uint32_t value, int bytes) {
		for (int i = 0; i < bytes; ++i)
			res += char(value >> (8 * i) & 255);
	};
	res += "RIFF";
	number(36 + samples * 2, 4);
	res += "WAVEfmt ";
	number(16, 4);
	number(1, 2);
	number(1, 2);
	number(sample_rate, 4);
	number(sample_rate * 2, 4);
	number(2, 2);
	number(16, 2);
	res += "data";
	number(samples * 2, 4);
	for (uint32_t i = 0; i < samples; ++i)
	{
		const float t = float(i) / sample_rate;
		const float value = 1.7f * (0.3f * tone(t, 1500, 0.012f) + 0.34f * tone(t - 0.085f, 2100, 0.03f));
		number(uint32_t(int32_t(std::clamp(value, -1.f, 1.f) * 32767)), 2);
	}
	return res;
}

#ifdef _WIN32
calibration_sound::calibration_sound(const std::filesystem::path &) :
        wave(make())
{}

calibration_sound::~calibration_sound()
{
	PlaySoundW(nullptr, nullptr, 0);
}

bool calibration_sound::play()
{
	return PlaySoundW(reinterpret_cast<const wchar_t *>(wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
#else
calibration_sound::calibration_sound(const std::filesystem::path & data) :
        wave(make()), file(data / "calibrated.wav")
{}

calibration_sound::~calibration_sound() = default;

bool calibration_sound::play()
{
	std::error_code ec;
	if (std::filesystem::file_size(file, ec) != wave.size() or ec)
	{
		if (not platform::replace_file(file, wave, false))
			return false;
	}
	for (const char * player: {"pw-play", "paplay", "aplay"})
	{
		posix_spawn_file_actions_t files;
		posix_spawn_file_actions_init(&files);
		posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addclosefrom_np(&files, STDERR_FILENO + 1);
		std::string name = player, path = file.string();
		char * arguments[] = {name.data(), path.data(), nullptr};
		pid_t pid = 0;
		const bool done = posix_spawnp(&pid, player, &files, nullptr, arguments, environ) == 0;
		posix_spawn_file_actions_destroy(&files);
		if (not done)
			continue;
		std::thread([pid] { waitpid(pid, nullptr, 0); }).detach();
		return true;
	}
	return false;
}
#endif
}
