#include "shauna/fbt/simulation/space_drag/room.h"

#include <algorithm>

namespace shauna::fbt::simulation
{
bool room::read()
{
	restore();
	setup.RevertWorkingCopy();
	if (not setup.GetWorkingStandingZeroPoseToRawTrackingPose(&center))
		return false;
	uint32_t count = 0;
	setup.GetWorkingCollisionBoundsInfo(nullptr, &count);
	walls.resize(count);
	if (count and not setup.GetWorkingCollisionBoundsInfo(walls.data(), &count))
		count = 0;
	walls.resize(count);
	return true;
}

void room::move(const glm::vec3 & offset)
{
	auto matrix = center;
	for (int i = 0; i < 3; ++i)
		matrix.m[i][3] += offset[i];
	setup.SetWorkingStandingZeroPoseToRawTrackingPose(&matrix);

	if (not walls.empty())
	{
		glm::vec3 inside{};
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j)
				inside[i] += center.m[j][i] * offset[j];
		auto real = walls;
		for (auto & wall: real)
		{
			for (auto & corner: wall.vCorners)
			{
				corner.v[0] -= inside.x;
				corner.v[2] -= inside.z;
				if (corner.v[1] > 0)
					corner.v[1] += std::max(0.f, -inside.y);
			}
		}
		setup.SetWorkingCollisionBoundsInfo(real.data(), uint32_t(real.size()));
	}
	setup.ShowWorkingSetPreview();
	moved = true;
}

void room::restore()
{
	if (not moved)
		return;
	moved = false;
	setup.HideWorkingSetPreview();
	setup.RevertWorkingCopy();
}
}
