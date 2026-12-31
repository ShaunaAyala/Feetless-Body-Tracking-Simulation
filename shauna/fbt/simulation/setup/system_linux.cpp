#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/setup/install.h"

#include <cstdlib>

__asm__(".section .rodata\n"
        ".global shauna_fbt_simulation_package\n"
        ".hidden shauna_fbt_simulation_package\n"
        ".global shauna_fbt_simulation_package_end\n"
        ".hidden shauna_fbt_simulation_package_end\n"
        "shauna_fbt_simulation_package:\n"
        ".incbin \"" SHAUNA_FBT_SIMULATION_PACKAGE "\"\n"
        "shauna_fbt_simulation_package_end:\n"
        ".byte 0\n"
        ".previous\n");
extern "C" __attribute__((visibility("hidden"))) const char shauna_fbt_simulation_package[], shauna_fbt_simulation_package_end[];

namespace shauna::fbt::simulation::setup
{
std::string_view package()
{
	return {shauna_fbt_simulation_package, size_t(shauna_fbt_simulation_package_end - shauna_fbt_simulation_package)};
}

places places::of_this_user()
{
	const auto test = platform::data_directory() / "setup-test";
	return {test / "programs" / names::id, test / "openvrpaths.vrpath", false};
}

bool in_use()
{
	std::error_code ec;
	return std::filesystem::exists(platform::data_directory() / "setup-test" / "in-use", ec);
}

void add_to_system(const places &) {}
void remove_from_system(const places &) {}
}
