#pragma once

#include <filesystem>
#include <string>

namespace shauna::fbt::simulation
{
class calibration_sound
{
	const std::string wave;
	const std::filesystem::path file;

public:
	explicit calibration_sound(const std::filesystem::path & data);
	~calibration_sound();
	calibration_sound(const calibration_sound &) = delete;

	bool play();

	static std::string make();
};
}
