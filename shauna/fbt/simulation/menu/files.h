#pragma once

#include "shauna/fbt/simulation/menu/painter.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace shauna::fbt::simulation::menu
{
inline painter::reader files_in(std::filesystem::path folder)
{
	return [folder = std::move(folder)](const std::string & name) -> std::string {
		std::ifstream file(folder / std::filesystem::path(std::u8string(name.begin(), name.end())), std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	};
}
}
