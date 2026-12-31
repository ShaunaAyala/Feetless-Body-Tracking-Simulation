#pragma once

#include <glm/glm.hpp>
#include <openvr.h>
#include <vector>

namespace shauna::fbt::simulation
{
class room
{
	vr::IVRChaperoneSetup & setup;
	vr::HmdMatrix34_t center{};
	std::vector<vr::HmdQuad_t> walls;
	bool moved = false;

public:
	explicit room(vr::IVRChaperoneSetup & setup) :
	        setup(setup) {}
	room(const room &) = delete;
	~room()
	{
		restore();
	}

	bool read();
	void move(const glm::vec3 & offset);
	void restore();
};
}
