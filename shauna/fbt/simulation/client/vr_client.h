#pragma once

#include <filesystem>
#include <openvr.h>
#include <string>
#include <vector>

namespace shauna::fbt::simulation
{
class vr_client
{
	void * library = nullptr;
	void * core = nullptr;

public:
	explicit vr_client(vr::EVRApplicationType);
	vr_client(const vr_client &) = delete;
	~vr_client();

	void * get(const char * version);
	template <typename T>
	T & get(const char * version)
	{
		return *static_cast<T *>(get(version));
	}

	static std::vector<std::filesystem::path> runtimes();
};
}
