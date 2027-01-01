#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shauna::fbt::simulation::platform
{
std::filesystem::path config_directory();
std::filesystem::path data_directory();

std::filesystem::path home_directory();
std::filesystem::path desktop_directory();
void show_in_folder(const std::filesystem::path &);
std::string system_name();
std::string process_name(uint32_t id);

std::filesystem::path own_directory();
std::filesystem::path openvr_paths_file();
bool hold_single_instance(const std::filesystem::path & lock);

std::vector<std::filesystem::path> steam_directories();
std::vector<std::filesystem::path> vrchat_log_directories();

std::string system_language();

std::tm local_time(std::time_t);
std::FILE * open_to_write(const std::filesystem::path &);
std::optional<std::string> read_whole(const std::filesystem::path &);
bool replace_file(const std::filesystem::path &, std::string_view content, bool only_for_this_user);
std::string to_show(const std::filesystem::path &);

class precise_timers
{
public:
	precise_timers();
	~precise_timers();
	precise_timers(const precise_timers &) = delete;
};
}
