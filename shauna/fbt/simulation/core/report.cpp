#include "shauna/fbt/simulation/core/report.h"

#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/settings.h"
#include "shauna/fbt/simulation/core/text.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;

namespace shauna::fbt::simulation
{
namespace
{
constexpr size_t longest = 60'000;

std::string read_end(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	std::string res{std::istreambuf_iterator<char>(file), {}};
	if (res.size() > longest)
	{
		const auto line = res.find('\n', res.size() - longest);
		res = "...\n" + res.substr(line == std::string::npos ? res.size() - longest : line + 1);
	}
	return res;
}

std::string date(const char * format)
{
	const auto now = platform::local_time(std::time(nullptr));
	char res[64];
	return {res, std::strftime(res, sizeof(res), format, &now)};
}

void replace_all(std::string & text, const std::string & what, std::string_view by)
{
	if (what.size() < 2)
		return;
	for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += by.size())
		text.replace(at, what.size(), by);
}
}

std::string make_report(const fs::path & config, const fs::path & data, std::string_view state)
{
	std::string res = std::string(names::display) + " " + SHAUNA_FBT_SIMULATION_VERSION + "\n" + platform::system_name() + "\n" + date("%Y-%m-%d %H:%M:%S") + "\n";
	auto section = [&](std::string_view title, std::string_view content) {
		res += "\n===== " + std::string(title) + "\n" + std::string(content);
		if (not content.empty() and content.back() != '\n')
			res += '\n';
	};
	section("SteamVR", state.empty() ? std::string_view(text("report.closed")) : state);
	try
	{
		std::ifstream file(config / "settings.json", std::ios::binary);
		section("settings.json", settings::parse(std::string{std::istreambuf_iterator<char>(file), {}}).to_json());
	}
	catch (const std::exception & e)
	{
		section("settings.json", e.what());
	}
	for (const char * name: {"log.txt", "log-space-drag.txt", "log-menu.txt", "log-menu-steamvr.txt", "log-previous.txt"})
	{
		if (const auto content = read_end(data / name); not content.empty())
			section(name, content);
	}

	const auto home = platform::home_directory();
	const auto normal = home.u8string(), other = home.generic_u8string();
	replace_all(res, {normal.begin(), normal.end()}, "~");
	replace_all(res, {other.begin(), other.end()}, "~");
	return res;
}

fs::path save_report(const fs::path & config, const fs::path & data, std::string_view state)
{
	const auto path = platform::desktop_directory() / (std::string("FBT-Simulation-") + date("%Y%m%d-%H%M%S") + ".txt");
	if (not platform::replace_file(path, make_report(config, data, state), false))
		throw std::runtime_error(format_text("report.failed", platform::to_show(path)));
	return path;
}
}
