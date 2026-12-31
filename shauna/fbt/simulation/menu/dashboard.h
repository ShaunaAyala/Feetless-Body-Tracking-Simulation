#pragma once

#include "shauna/fbt/simulation/client/program.h"
#include "shauna/fbt/simulation/menu/link.h"

#include <filesystem>

namespace shauna::fbt::simulation::menu
{
int run_dashboard(vr_client &, link &, const parent & steamvr, const std::filesystem::path & resources);
}
