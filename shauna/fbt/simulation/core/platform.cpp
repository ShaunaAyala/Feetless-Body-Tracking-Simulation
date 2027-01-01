#include "shauna/fbt/simulation/core/platform.h"

#include "shauna/fbt/simulation/core/names.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>

#ifdef _WIN32
#include <windows.h>

#include <io.h>
#include <shellapi.h>
#include <shlobj.h>
#include <timeapi.h>
#include <tlhelp32.h>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace names = shauna::fbt::simulation::names;

namespace
{
#ifdef _WIN32
fs::path environment(const wchar_t * name)
{
	const wchar_t * value = _wgetenv(name);
	return value ? fs::path(value) : fs::path{};
}

fs::path known_folder(const KNOWNFOLDERID & id)
{
	wchar_t * text = nullptr;
	fs::path res;
	if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &text)))
		res = text;
	CoTaskMemFree(text);
	return res;
}
#else
fs::path environment(const char * name)
{
	const char * value = std::getenv(name);
	return value ? fs::path(value) : fs::path{};
}

fs::path xdg_directory(const char * name, const char * fallback)
{
	if (auto path = environment(name); path.is_absolute())
		return path / names::id;
	const auto home = environment("HOME");
	return home.empty() ? fs::path{} : home / fallback / names::id;
}
#endif

fs::path chosen_directory()
{
#ifdef _WIN32
	return environment(L"SHAUNA_FBT_SIMULATION_DIR");
#else
	return environment("SHAUNA_FBT_SIMULATION_DIR");
#endif
}
}

namespace shauna::fbt::simulation::platform
{
fs::path config_directory()
{
	if (auto path = chosen_directory(); not path.empty())
		return path;
#ifdef _WIN32
	const auto base = known_folder(FOLDERID_RoamingAppData);
	return base.empty() ? base : base / names::id;
#else
	return xdg_directory("XDG_CONFIG_HOME", ".config");
#endif
}

fs::path data_directory()
{
	if (auto path = chosen_directory(); not path.empty())
		return path;
#ifdef _WIN32
	const auto base = known_folder(FOLDERID_LocalAppData);
	return base.empty() ? base : base / names::id;
#else
	return xdg_directory("XDG_DATA_HOME", ".local/share");
#endif
}

fs::path home_directory()
{
#ifdef _WIN32
	return environment(L"USERPROFILE");
#else
	return environment("HOME");
#endif
}

fs::path desktop_directory()
{
#ifdef _WIN32
	if (chosen_directory().empty())
	{
		if (const auto path = known_folder(FOLDERID_Desktop); not path.empty())
			return path;
	}
#endif
	return data_directory();
}

void show_in_folder([[maybe_unused]] const fs::path & path)
{
#ifdef _WIN32
	ShellExecuteW(nullptr, nullptr, L"explorer.exe", (L"/select,\"" + path.wstring() + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
#endif
}

std::string system_name()
{
#ifdef _WIN32
	using function = LONG(WINAPI *)(OSVERSIONINFOW *);
	OSVERSIONINFOW info{};
	info.dwOSVersionInfoSize = sizeof(info);
	if (const auto library = GetModuleHandleW(L"ntdll.dll"))
	{
		if (const auto get = reinterpret_cast<function>(reinterpret_cast<void *>(GetProcAddress(library, "RtlGetVersion"))))
			get(&info);
	}
	return "Windows " + std::to_string(info.dwMajorVersion) + "." + std::to_string(info.dwMinorVersion) + "." + std::to_string(info.dwBuildNumber);
#else
	std::ifstream file("/etc/os-release");
	for (std::string line; std::getline(file, line);)
	{
		constexpr std::string_view key = "PRETTY_NAME=\"";
		if (line.starts_with(key))
			return line.substr(key.size(), line.rfind('"') - key.size());
	}
	return "Linux";
#endif
}

fs::path own_directory()
{
	std::error_code ec;
#ifdef _WIN32
	HMODULE module = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const wchar_t *>(&own_directory), &module);
	std::wstring path(32768, L'\0');
	path.resize(GetModuleFileNameW(module, path.data(), DWORD(path.size())));
	return fs::path(path).parent_path();
#else
	Dl_info info{};
	if (not dladdr(reinterpret_cast<const void *>(&own_directory), &info) or not info.dli_fname)
		return {};
	return fs::canonical(info.dli_fname, ec).parent_path();
#endif
}

fs::path openvr_paths_file()
{
#ifdef _WIN32
	return known_folder(FOLDERID_LocalAppData) / "openvr" / "openvrpaths.vrpath";
#else
	if (auto path = environment("XDG_CONFIG_HOME"); path.is_absolute())
		return path / "openvr" / "openvrpaths.vrpath";
	return environment("HOME") / ".config" / "openvr" / "openvrpaths.vrpath";
#endif
}

bool hold_single_instance(const fs::path & lock)
{
#ifdef _WIN32
	static HANDLE file = INVALID_HANDLE_VALUE;
	if (file == INVALID_HANDLE_VALUE)
		file = CreateFileW(lock.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	return file != INVALID_HANDLE_VALUE;
#else
	static int file = -1;
	if (file < 0)
		file = open(lock.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
	return file >= 0 and flock(file, LOCK_EX | LOCK_NB) == 0;
#endif
}

std::vector<fs::path> steam_directories()
{
	std::vector<fs::path> res;
#ifdef _WIN32
	wchar_t path[1024];
	DWORD size = sizeof(path);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS)
		res.emplace_back(path);
	if (const auto programs = known_folder(FOLDERID_ProgramFilesX86); not programs.empty())
		res.push_back(programs / "Steam");
#else
	if (const auto home = environment("HOME"); not home.empty())
	{
		for (const char * steam: {".local/share/Steam", ".steam/root", ".var/app/com.valvesoftware.Steam/.local/share/Steam"})
			res.push_back(home / steam);
	}
#endif
	return res;
}

std::vector<fs::path> vrchat_log_directories()
{
	std::vector<fs::path> res;
	if (auto path = chosen_directory(); not path.empty())
		return {path / "VRChat"};
#ifdef _WIN32
	if (const auto base = known_folder(FOLDERID_LocalAppDataLow); not base.empty())
		res.push_back(base / "VRChat" / "VRChat");
#else
	for (const auto & steam: steam_directories())
		res.push_back(steam / "steamapps/compatdata/438100/pfx/drive_c/users/steamuser/AppData/LocalLow/VRChat/VRChat");
#endif
	return res;
}

std::string process_name(uint32_t id)
{
	if (id == 0)
		return {};
#ifdef _WIN32
	const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (all == INVALID_HANDLE_VALUE)
		return {};
	std::string res;
	PROCESSENTRY32W entry{.dwSize = sizeof(entry)};
	for (BOOL more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry))
	{
		if (entry.th32ProcessID != id)
			continue;
		const auto name = fs::path(entry.szExeFile).filename().u8string();
		res.assign(name.begin(), name.end());
		break;
	}
	CloseHandle(all);
	return res;
#else
	std::string res = read_whole("/proc/" + std::to_string(id) + "/cmdline").value_or("");
	res.resize(std::min(res.size(), res.find('\0')));
	return res.substr(res.find_last_of("/\\") + 1);
#endif
}

std::string system_language()
{
#ifdef _WIN32
	wchar_t name[LOCALE_NAME_MAX_LENGTH];
	if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) <= 0)
		return {};
	std::string res;
	for (const wchar_t * i = name; *i; ++i)
		res += static_cast<char>(*i);
	return res;
#else
	for (const char * name: {"LC_ALL", "LC_MESSAGES", "LANG"})
	{
		if (const char * value = std::getenv(name); value and *value)
			return value;
	}
	return {};
#endif
}

std::tm local_time(std::time_t time)
{
	std::tm res{};
#ifdef _WIN32
	localtime_s(&res, &time);
#else
	localtime_r(&time, &res);
#endif
	return res;
}

std::FILE * open_to_write(const fs::path & path)
{
#ifdef _WIN32
	return _wfopen(path.c_str(), L"wb");
#else
	return std::fopen(path.c_str(), "w");
#endif
}

std::optional<std::string> read_whole(const fs::path & path)
{
#ifdef _WIN32
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return std::nullopt;
	std::string res;
	char part[4096];
	DWORD count = 0;
	bool good = false;
	while ((good = ReadFile(file, part, sizeof(part), &count, nullptr)) and count > 0)
		res.append(part, count);
	CloseHandle(file);
	return good ? std::optional(std::move(res)) : std::nullopt;
#else
	std::FILE * file = std::fopen(path.c_str(), "r");
	if (not file)
		return std::nullopt;
	std::string res;
	char part[4096];
	while (const size_t count = std::fread(part, 1, sizeof(part), file))
		res.append(part, count);
	const bool good = not std::ferror(file);
	std::fclose(file);
	return good ? std::optional(std::move(res)) : std::nullopt;
#endif
}

namespace
{
bool rename_over(const fs::path & from, const fs::path & to)
{
	std::error_code ec;
#ifdef _WIN32
	const HANDLE file = CreateFileW(from.c_str(), DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file != INVALID_HANDLE_VALUE)
	{
		const std::wstring name = fs::absolute(to, ec).wstring();
		const size_t size = name.size() * sizeof(wchar_t);
		std::vector<uint64_t> buffer((sizeof(FILE_RENAME_INFO) + size) / sizeof(uint64_t) + 1);
		auto * const info = reinterpret_cast<FILE_RENAME_INFO *>(buffer.data());
		const DWORD flags = 1 | 2;
		std::memcpy(static_cast<void *>(info), &flags, sizeof(flags));
		info->FileNameLength = DWORD(size);
		std::memcpy(info->FileName, name.data(), size);
		constexpr auto rename_info_ex = FILE_INFO_BY_HANDLE_CLASS(22);
		const bool done = SetFileInformationByHandle(file, rename_info_ex, info, DWORD(buffer.size() * sizeof(uint64_t)));
		CloseHandle(file);
		if (done)
			return true;
	}
#endif
	fs::rename(from, to, ec);
	return not ec;
}

bool try_to_replace(const fs::path & path, std::string_view content, bool only_for_this_user)
{
	std::error_code ec;
	auto temporary = path;
	temporary += ".tmp";
	fs::create_directories(path.parent_path(), ec);
	fs::remove(temporary, ec);
#ifdef _WIN32
	(void)only_for_this_user;
	std::FILE * file = open_to_write(temporary);
#else
	const int descriptor = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, only_for_this_user ? 0600 : 0666);
	std::FILE * file = descriptor < 0 ? nullptr : fdopen(descriptor, "w");
#endif
	if (not file)
		return false;
	bool written = std::fwrite(content.data(), 1, content.size(), file) == content.size() and std::fflush(file) == 0;
#ifdef _WIN32
	written = written and _commit(_fileno(file)) == 0;
#else
	written = written and fsync(fileno(file)) == 0;
#endif
	const bool closed = std::fclose(file) == 0;
	if (written and closed and rename_over(temporary, path))
		return true;
	fs::remove(temporary, ec);
	return false;
}
}

bool replace_file(const fs::path & chosen, std::string_view content, bool only_for_this_user)
{
	std::error_code ec;
	const auto path = fs::is_symlink(chosen, ec) ? fs::weakly_canonical(chosen, ec) : chosen;
#ifdef _WIN32
	const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(1);
	while (std::chrono::steady_clock::now() < limit)
	{
		if (try_to_replace(path, content, only_for_this_user))
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
#endif
	return try_to_replace(path, content, only_for_this_user);
}

std::string to_show(const fs::path & path)
{
#ifdef _WIN32
	const auto home = environment(L"USERPROFILE");
	const fs::path short_home = "%USERPROFILE%";
#else
	const auto home = environment("HOME");
	const fs::path short_home = "~";
#endif
	const auto relative = home.empty() ? fs::path{} : path.lexically_relative(home);
	const bool inside = not relative.empty() and *relative.begin() != "..";
	const auto text = (inside ? short_home / relative : path).u8string();
	return {text.begin(), text.end()};
}

precise_timers::precise_timers()
{
#ifdef _WIN32
	timeBeginPeriod(1);
#endif
}

precise_timers::~precise_timers()
{
#ifdef _WIN32
	timeEndPeriod(1);
#endif
}
}
