#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
std::string make_report(const std::filesystem::path & config, const std::filesystem::path & data, std::string_view state);

std::filesystem::path save_report(const std::filesystem::path & config, const std::filesystem::path & data, std::string_view state);
}
