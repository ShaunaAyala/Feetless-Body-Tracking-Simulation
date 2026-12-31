#include "shauna/fbt/simulation/setup/install.h"

#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <thread>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>

namespace fs = std::filesystem;
using nlohmann::json;
using namespace std::chrono_literals;

namespace shauna::fbt::simulation::setup
{
namespace
{
std::string read_file(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

fs::path path_of(const std::string & utf8)
{
	return fs::path(std::u8string(utf8.begin(), utf8.end()));
}
std::string utf8_of(const fs::path & path)
{
	const auto res = path.u8string();
	return {res.begin(), res.end()};
}

uint32_t crc32(std::string_view content)
{
	static const auto table = [] {
		std::array<uint32_t, 256> res;
		for (uint32_t i = 0; i < 256; ++i)
		{
			uint32_t c = i;
			for (int k = 0; k < 8; ++k)
				c = c & 1 ? 0xedb88320 ^ c >> 1 : c >> 1;
			res[i] = c;
		}
		return res;
	}();
	uint32_t c = 0xffffffff;
	for (unsigned char i: content)
		c = table[(c ^ i) & 255] ^ c >> 8;
	return ~c;
}

[[noreturn]] void broken()
{
	throw std::runtime_error(text("setup.broken"));
}

bool is_safe(const std::string & name)
{
	if (name.empty() or name.front() == '/' or name.find_first_of("\\:") != std::string::npos)
		return false;
	for (const auto & part: fs::path(name))
	{
		if (part == ".." or part == ".")
			return false;
	}
	return true;
}

void rename_with_patience(const fs::path & from, const fs::path & to)
{
	for (int i = 0;; ++i)
	{
		std::error_code ec;
		fs::rename(from, to, ec);
		if (not ec)
			return;
		if (i == 20)
			throw std::runtime_error(format_text("setup.cannot_write", platform::to_show(to)));
		std::this_thread::sleep_for(150ms);
	}
}
}

std::map<std::string, std::string> unpack(std::string_view file)
{
	const auto * bytes = reinterpret_cast<const unsigned char *>(file.data());
	auto number = [&](size_t at) { return uint32_t(bytes[at]) | uint32_t(bytes[at + 1]) << 8 | uint32_t(bytes[at + 2]) << 16 | uint32_t(bytes[at + 3]) << 24; };
	if (file.size() < 18 or bytes[0] != 0x1f or bytes[1] != 0x8b or bytes[2] != 8)
		broken();
	size_t start = 10;
	const unsigned char flags = bytes[3];
	if (flags & 4)
		start += 2 + (bytes[10] | bytes[11] << 8);
	for (int i: {8, 16})
	{
		if (flags & i)
		{
			while (start < file.size() and bytes[start])
				++start;
			++start;
		}
	}
	if (flags & 2)
		start += 2;
	if (start + 8 > file.size())
		broken();

	const uint32_t size = number(file.size() - 4);
	int got = 0;
	const std::unique_ptr<char, void (*)(void *)> data(stbi_zlib_decode_malloc_guesssize_headerflag(file.data() + start, int(file.size() - start - 8), int(std::clamp<uint32_t>(size, 1, 1 << 28)), &got, 0), stbi_image_free);
	if (not data or uint32_t(got) != size or crc32({data.get(), size_t(got)}) != number(file.size() - 8))
		broken();
	const std::string_view tar(data.get(), size_t(got));

	std::map<std::string, std::string> res;
	std::string long_name;
	auto word = [](std::string_view field) { return std::string(field.substr(0, std::min(field.find('\0'), field.size()))); };
	for (size_t at = 0; at + 512 <= tar.size();)
	{
		const auto head = tar.substr(at, 512);
		if (head[0] == 0)
			break;
		size_t length = 0;
		for (char c: head.substr(124, 12))
		{
			if (c >= '0' and c <= '7')
				length = length * 8 + size_t(c - '0');
		}
		if (length > tar.size() - at - 512)
			broken();
		const auto content = tar.substr(at + 512, length);
		at += 512 + (length + 511) / 512 * 512;

		const char type = head[156];
		if (type == 'L')
		{
			long_name = word(content);
			continue;
		}
		if (type == 'x')
		{
			for (size_t i = 0; i < content.size();)
			{
				const auto space = content.find(' ', i);
				const size_t line = size_t(std::atoi(std::string(content.substr(i, 10)).c_str()));
				if (space == std::string_view::npos or line == 0 or i + line > content.size())
					broken();
				if (const auto pair = content.substr(space + 1, i + line - space - 2); pair.starts_with("path="))
					long_name = pair.substr(5);
				i += line;
			}
			continue;
		}
		std::string name = word(head.substr(0, 100));
		if (const auto before = word(head.substr(345, 155)); head.substr(257, 6) == std::string_view("ustar\0", 6) and not before.empty())
			name = before + "/" + name;
		if (not long_name.empty())
			name = std::exchange(long_name, {});
		if (type != '0' and type != 0)
			continue;
		if (not is_safe(name))
			broken();
		res[name] = content;
	}
	if (res.empty())
		broken();
	return res;
}

fs::path places::driver() const
{
	return root / names::driver;
}

fs::path places::menu() const
{
#ifdef _WIN32
	return driver() / "bin" / "win64" / "shauna_fbt_simulation_menu.exe";
#else
	return driver() / "bin" / "linux64" / "shauna_fbt_simulation_menu";
#endif
}

fs::path places::installer() const
{
	return root / "FBT-Simulation-Setup.exe";
}

std::optional<std::string> installed_version(const places & where)
{
	std::error_code ec;
	auto res = read_file(where.driver() / "version.txt");
	while (not res.empty() and std::isspace(static_cast<unsigned char>(res.back())))
		res.pop_back();
	if (res.empty() or not fs::exists(where.menu(), ec) or not fs::exists(where.driver() / "driver.vrdrivermanifest", ec))
		return std::nullopt;
	return res;
}

bool has_steamvr(const places & where)
{
	return json::parse(read_file(where.paths), nullptr, false).is_object();
}

void change_steamvr_paths(const fs::path & paths, const fs::path & driver, bool add)
{
	const auto before = read_file(paths);
	auto file = json::parse(before, nullptr, false);
	if (not file.is_object())
		throw std::runtime_error(text("setup.no_steamvr.about"));
	json drivers = json::array();
	const auto old = file.find("external_drivers");
	for (const auto & i: old != file.end() and old->is_array() ? *old : json::array())
	{
		if (i.is_string())
		{
			auto path = path_of(i.get<std::string>());
			if (not path.has_filename())
				path = path.parent_path();
			if (path.filename() == driver.filename())
				continue;
		}
		drivers.push_back(i);
	}
	if (add)
		drivers.push_back(utf8_of(fs::path(driver).make_preferred()));
	if (old != file.end() and *old == drivers)
		return;
	file["external_drivers"] = drivers;
	if (not platform::replace_file(paths, file.dump(1, '\t', false, json::error_handler_t::replace) + "\n", false))
		throw std::runtime_error(format_text("setup.cannot_write", platform::to_show(paths)));
}

void install(const places & where, std::string_view package, const fs::path & this_program, const std::function<void(float)> & progress)
{
	if (not has_steamvr(where))
		throw std::runtime_error(text("setup.no_steamvr.about"));
	const auto files = unpack(package);
	progress(.2f);

	const auto fresh = where.root / "new", old = where.root / "old";
	std::error_code ec;
	fs::remove_all(fresh, ec);
	fs::remove_all(old, ec);
	size_t done = 0;
	for (const auto & [name, content]: files)
	{
		const auto path = fresh / path_of(name);
		fs::create_directories(path.parent_path(), ec);
		std::ofstream file(path, std::ios::binary);
		file.write(content.data(), std::streamsize(content.size()));
		if (not file.flush())
			throw std::runtime_error(format_text("setup.cannot_write", platform::to_show(path)));
		file.close();
		if (name.find("/bin/") != std::string::npos)
			fs::permissions(path, fs::perms::owner_exec, fs::perm_options::add, ec);
		progress(.2f + .6f * float(++done) / float(files.size()));
	}

	const auto next = fresh / names::driver;
	if (not fs::exists(next / "driver.vrdrivermanifest", ec))
		broken();
	const bool replaces = fs::exists(where.driver(), ec);
	if (replaces)
		rename_with_patience(where.driver(), old);
	try
	{
		rename_with_patience(next, where.driver());
		change_steamvr_paths(where.paths, where.driver(), true);
	}
	catch (...)
	{
		if (replaces)
		{
			fs::remove_all(where.driver(), ec);
			fs::rename(old, where.driver(), ec);
		}
		throw;
	}
	progress(.9f);
	fs::remove_all(fresh, ec);
	fs::remove_all(old, ec);
	if (not fs::equivalent(this_program, where.installer(), ec))
		fs::copy_file(this_program, where.installer(), fs::copy_options::overwrite_existing, ec);
	if (where.shortcuts)
		add_to_system(where);
	progress(1);
}

void uninstall(const places & where)
{
	if (has_steamvr(where))
		change_steamvr_paths(where.paths, where.driver(), false);
	std::error_code ec;
	fs::remove_all(where.driver(), ec);
	if (fs::exists(where.driver(), ec))
		throw std::runtime_error(format_text("setup.cannot_write", platform::to_show(where.driver())));
	if (where.shortcuts)
		remove_from_system(where);
	if (fs::exists(where.installer(), ec))
	{
		fs::remove(where.installer(), ec);
		if (ec)
			fs::rename(where.installer(), fs::temp_directory_path() / ("FBT-Simulation-Setup-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".exe"), ec);
	}
	fs::remove(where.root, ec);
}
}
