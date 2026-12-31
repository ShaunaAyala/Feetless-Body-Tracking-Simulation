#include "shauna/fbt/simulation/core/vrchat_options.h"

#include <memory>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <windows.h>

#include <tlhelp32.h>
#endif

namespace shauna::fbt::simulation::vrchat_options
{
const std::vector<option> & needed()
{
	static const std::vector<option> res{
	        {"VRC_INPUT_OSC", "OSC"},
	        {"UI.Settings.Osc", "OSC"},
	        {"VRC_IK_ONE_HANDED_CALIBRATION", "One Handed Calibration"},
	        {"LOGGING_ENABLED", "Logging"},
	        {"VRC_IK_DEBUG_LOGGING", "IK Debug Logging"},
	};
	return res;
}

std::string registry_name(std::string_view name)
{
	uint32_t hash = 5381;
	for (unsigned char c: name)
		hash = (hash * 33) ^ c;
	return std::string(name) + "_h" + std::to_string(hash);
}

#ifdef _WIN32
namespace
{
struct close_key
{
	using pointer = HKEY;
	void operator()(HKEY key) const
	{
		RegCloseKey(key);
	}
};
using key_handle = std::unique_ptr<HKEY, close_key>;

key_handle open(const char * path, REGSAM access)
{
	HKEY key = nullptr;
	if (RegOpenKeyExA(HKEY_CURRENT_USER, path, 0, access, &key) != ERROR_SUCCESS)
		return {};
	return key_handle(key);
}

bool is_on(HKEY key, const option & i)
{
	DWORD value = 0, size = sizeof(value);
	return RegGetValueA(key, nullptr, registry_name(i.name).c_str(), RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS and value == 1;
}
}

result read(const char * path)
{
	const auto key = open(path, KEY_QUERY_VALUE);
	if (not key)
		return {state::not_installed, {}};
	result res{state::ready, {}};
	for (const auto & i: needed())
	{
		if (is_on(key.get(), i))
			continue;
		res.now = state::missing;
		if (res.off.empty() or res.off.back() != i.title)
			res.off.push_back(i.title);
	}
	return res;
}

void prepare(const char * path)
{
	const auto key = open(path, KEY_QUERY_VALUE | KEY_SET_VALUE);
	if (not key)
		throw std::system_error(ERROR_FILE_NOT_FOUND, std::system_category());
	for (const auto & i: needed())
	{
		if (is_on(key.get(), i))
			continue;
		const DWORD on = 1;
		if (const auto error = RegSetValueExA(key.get(), registry_name(i.name).c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE *>(&on), sizeof(on)); error != ERROR_SUCCESS)
			throw std::system_error(int(error), std::system_category());
	}
}

bool vrchat_is_open()
{
	const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (list == INVALID_HANDLE_VALUE)
		return true;
	PROCESSENTRY32W process{};
	process.dwSize = sizeof(process);
	bool res = false;
	for (BOOL more = Process32FirstW(list, &process); more and not res; more = Process32NextW(list, &process))
		res = _wcsicmp(process.szExeFile, L"VRChat.exe") == 0;
	CloseHandle(list);
	return res;
}
#else
result read(const char *)
{
	return {};
}

void prepare(const char *)
{
	throw std::system_error(std::make_error_code(std::errc::not_supported));
}

bool vrchat_is_open()
{
	return false;
}
#endif
}
