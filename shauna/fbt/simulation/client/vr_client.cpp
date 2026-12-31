#include "shauna/fbt/simulation/client/vr_client.h"

#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace shauna::fbt::simulation
{
class client_core
{
public:
	virtual vr::EVRInitError Init(vr::EVRApplicationType, const char * startup_info) = 0;
	virtual void Cleanup() = 0;
	virtual vr::EVRInitError IsInterfaceVersionValid(const char *) = 0;
	virtual void * GetGenericInterface(const char *, vr::EVRInitError *) = 0;
	virtual bool BIsHmdPresent() = 0;
	virtual const char * GetEnglishStringForHmdError(vr::EVRInitError) = 0;
	virtual const char * GetIDForVRInitError(vr::EVRInitError) = 0;
};
}

namespace
{
using factory = void * (*)(const char * name, int * error);

#ifdef _WIN32
constexpr const char * client_file = "bin/vrclient_x64.dll";

void * open_library(const fs::path & path)
{
	return LoadLibraryExW(fs::path(path).make_preferred().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
}
void * find_symbol(void * library, const char * name)
{
	return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(library), name));
}
void close_library(void * library)
{
	FreeLibrary(static_cast<HMODULE>(library));
}
#else
constexpr const char * client_file = "bin/linux64/vrclient.so";

void * open_library(const fs::path & path)
{
	return dlopen(path.c_str(), RTLD_LOCAL | RTLD_NOW);
}
void * find_symbol(void * library, const char * name)
{
	return dlsym(library, name);
}
void close_library(void * library)
{
	dlclose(library);
}
#endif
}

namespace shauna::fbt::simulation
{
std::vector<fs::path> vr_client::runtimes()
{
	std::vector<fs::path> res;
#ifdef _WIN32
	if (const wchar_t * chosen = _wgetenv(L"VR_OVERRIDE"); chosen and *chosen)
#else
	if (const char * chosen = std::getenv("VR_OVERRIDE"); chosen and *chosen)
#endif
		res.emplace_back(chosen);

	std::ifstream file(platform::openvr_paths_file());
	const auto paths = nlohmann::json::parse(file, nullptr, false);
	if (const auto it = paths.is_object() ? paths.find("runtime") : paths.end(); it != paths.end() and it->is_array())
	{
		for (const auto & i: *it)
		{
			if (not i.is_string())
				continue;
			const auto text = i.get<std::string>();
			res.emplace_back(std::u8string(text.begin(), text.end()));
		}
	}
	return res;
}

vr_client::vr_client(vr::EVRApplicationType type)
{
	for (const auto & runtime: runtimes())
	{
		std::error_code ec;
		if (const auto path = runtime / client_file; not library and fs::exists(path, ec))
			library = open_library(path);
	}
	if (not library)
		throw std::runtime_error("vrclient");

	int code = 0;
	if (const auto create = reinterpret_cast<factory>(find_symbol(library, "VRClientCoreFactory")))
		core = create("IVRClientCore_003", &code);
	if (not core)
	{
		close_library(library);
		throw std::runtime_error("IVRClientCore_003 (" + std::to_string(code) + ")");
	}

	auto * client = static_cast<client_core *>(core);
	auto fail = [&](vr::EVRInitError error) {
		const char * name = client->GetIDForVRInitError(error);
		const std::string reason = name ? name : std::to_string(int(error));
		client->Cleanup();
		close_library(library);
		throw std::runtime_error(reason);
	};
	if (const auto error = client->Init(type, nullptr); error != vr::VRInitError_None)
		fail(error);
	auto error = vr::VRInitError_None;
	auto * system = static_cast<vr::IVRSystem *>(client->GetGenericInterface(vr::IVRSystem_Version, &error));
	if (not system)
	{
		client->Cleanup();
		close_library(library);
		throw std::runtime_error(format_text("client.old", std::string(vr::IVRSystem_Version)));
	}
	if (error = system->SetSDKVersion(vr::k_nSteamVRVersionMajor, vr::k_nSteamVRVersionMinor, vr::k_nSteamVRVersionBuild); error != vr::VRInitError_None)
		fail(error);
}

vr_client::~vr_client()
{
	static_cast<client_core *>(core)->Cleanup();
	close_library(library);
}

void * vr_client::get(const char * version)
{
	auto error = vr::VRInitError_None;
	void * res = static_cast<client_core *>(core)->GetGenericInterface(version, &error);
	if (not res or error != vr::VRInitError_None)
		throw std::runtime_error(format_text("client.old", std::string(version)));
	return res;
}
}
