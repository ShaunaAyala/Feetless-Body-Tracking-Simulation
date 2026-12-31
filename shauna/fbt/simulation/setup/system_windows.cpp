#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/setup/install.h"

#include <iterator>
#include <string>
#include <windows.h>

#include <objbase.h>
#include <shlobj.h>
#include <tlhelp32.h>

namespace fs = std::filesystem;

namespace shauna::fbt::simulation::setup
{
namespace
{
constexpr wchar_t uninstall_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\shauna.fbt.simulation";

fs::path folder(const KNOWNFOLDERID & id)
{
	wchar_t * path = nullptr;
	fs::path res;
	if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
		res = path;
	CoTaskMemFree(path);
	return res;
}

fs::path shortcut_in(const KNOWNFOLDERID & id)
{
	return folder(id) / (std::string(names::display) + ".lnk");
}

void make_shortcut(const fs::path & where, const fs::path & program)
{
	IShellLinkW * link = nullptr;
	if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void **>(&link))))
		return;
	link->SetPath(program.c_str());
	link->SetWorkingDirectory(program.parent_path().c_str());
	IPersistFile * file = nullptr;
	if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file))))
	{
		file->Save(where.c_str(), TRUE);
		file->Release();
	}
	link->Release();
}

struct com
{
	const bool ready = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
	~com()
	{
		if (ready)
			CoUninitialize();
	}
};
}

std::string_view package()
{
	const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(100), MAKEINTRESOURCEW(10));
	const HGLOBAL data = found ? LoadResource(nullptr, found) : nullptr;
	return data ? std::string_view(static_cast<const char *>(LockResource(data)), SizeofResource(nullptr, found)) : std::string_view();
}

places places::of_this_user()
{
	return {folder(FOLDERID_LocalAppData) / "Programs" / names::id, platform::openvr_paths_file(), true};
}

bool in_use()
{
	const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (list == INVALID_HANDLE_VALUE)
		return false;
	bool res = false;
	PROCESSENTRY32W one{};
	one.dwSize = sizeof(one);
	for (BOOL more = Process32FirstW(list, &one); more and not res; more = Process32NextW(list, &one))
	{
		for (const wchar_t * name: {L"vrserver.exe", L"vrmonitor.exe", L"shauna_fbt_simulation_menu.exe", L"shauna_fbt_simulation_space_drag.exe"})
			res = res or not _wcsicmp(one.szExeFile, name);
	}
	CloseHandle(list);
	return res;
}

void add_to_system(const places & where)
{
	const com started;
	make_shortcut(shortcut_in(FOLDERID_Programs), where.menu());
	make_shortcut(shortcut_in(FOLDERID_Desktop), where.menu());

	auto text = [](const wchar_t * name, const std::wstring & value) {
		RegSetKeyValueW(HKEY_CURRENT_USER, uninstall_key, name, REG_SZ, value.c_str(), DWORD((value.size() + 1) * sizeof(wchar_t)));
	};
	auto number = [](const wchar_t * name, DWORD value) {
		RegSetKeyValueW(HKEY_CURRENT_USER, uninstall_key, name, REG_DWORD, &value, sizeof(value));
	};
	const std::string version = installed_version(where).value_or("");
	uint64_t size = 0;
	std::error_code ec;
	for (const auto & i: fs::recursive_directory_iterator(where.root, ec))
	{
		if (i.is_regular_file(ec))
			size += i.file_size(ec);
	}
	text(L"DisplayName", fs::path(names::display).wstring());
	text(L"DisplayVersion", std::wstring(version.begin(), version.end()));
	text(L"Publisher", L"ShaunaAyala");
	text(L"DisplayIcon", where.menu().wstring());
	text(L"InstallLocation", where.root.wstring());
	text(L"UninstallString", L"\"" + where.installer().wstring() + L"\" --uninstall");
	text(L"URLInfoAbout", L"https://github.com/ShaunaAyala/Feetless-Body-Tracking-Simulation");
	number(L"EstimatedSize", DWORD(size / 1024));
	number(L"NoModify", 1);
	number(L"NoRepair", 1);
}

void remove_from_system(const places &)
{
	std::error_code ec;
	fs::remove(shortcut_in(FOLDERID_Programs), ec);
	fs::remove(shortcut_in(FOLDERID_Desktop), ec);
	RegDeleteTreeW(HKEY_CURRENT_USER, uninstall_key);
}
}
