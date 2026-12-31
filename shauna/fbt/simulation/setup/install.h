#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation::setup
{
std::string_view package();
std::map<std::string, std::string> unpack(std::string_view tar_gz);

struct places
{
	std::filesystem::path root;
	std::filesystem::path paths;
	bool shortcuts = false;

	static places of_this_user();
	std::filesystem::path driver() const;
	std::filesystem::path menu() const;
	std::filesystem::path installer() const;
};

std::optional<std::string> installed_version(const places &);
bool has_steamvr(const places &);
bool in_use();

void install(const places &, std::string_view package, const std::filesystem::path & this_program, const std::function<void(float)> & progress);
void uninstall(const places &);

void change_steamvr_paths(const std::filesystem::path & paths, const std::filesystem::path & driver, bool add);

void add_to_system(const places &);
void remove_from_system(const places &);
}
