#include "shauna/fbt/simulation/driver/still_hands.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace shauna::fbt::simulation
{
namespace
{
using clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

Eigen::Quaterniond to_eigen(const vr::HmdQuaternion_t & q)
{
	return {q.w, q.x, q.y, q.z};
}

Eigen::Vector3d to_eigen(const double (&v)[3])
{
	return {v[0], v[1], v[2]};
}

bool is_good(const vr::DriverPose_t & pose)
{
	return pose.poseIsValid and pose.deviceIsConnected and std::abs(to_eigen(pose.qRotation).squaredNorm() - 1) < 0.1 and to_eigen(pose.vecPosition).allFinite();
}

struct hand
{
	bool held = false;
	bool known = false;
	vr::DriverPose_t start, real;
	Eigen::Vector3d head_start;
	clock::time_point time;
};

std::atomic<uint64_t> watched = 0;
std::atomic<uint32_t> calls = 0;
std::mutex mutex;
std::array<hand, vr::k_unMaxTrackedDeviceCount> hands;
Eigen::Vector3d head;

vr::DriverPose_t change(uint32_t device, const vr::DriverPose_t & pose)
{
	std::lock_guard lock(mutex);
	auto & i = hands[device];
	if (not i.held)
	{
		i.known = false;
		watched &= ~(uint64_t(1) << device);
		return pose;
	}
	if (not i.known)
	{
		if (not is_good(pose))
			return pose;
		i.known = true;
		i.start = pose;
		i.head_start = head;
	}
	i.real = pose;
	i.time = clock::now();
	if (not is_good(pose))
		return pose;

	auto res = i.start;
	for (int axis = 0; axis < 3; ++axis)
	{
		res.vecWorldFromDriverTranslation[axis] += head[axis] - i.head_start[axis];
		res.vecVelocity[axis] = res.vecAcceleration[axis] = res.vecAngularVelocity[axis] = res.vecAngularAcceleration[axis] = 0;
	}
	res.poseTimeOffset = pose.poseTimeOffset;
	return res;
}

using update_function = void (*)(void *, uint32_t, const vr::DriverPose_t &, uint32_t);

struct place
{
	void ** entry = nullptr;
	std::atomic<update_function> original = nullptr;
};
constexpr std::array versions{"IVRServerDriverHost_006", "IVRServerDriverHost_005"};
constexpr int update_index = 1;
std::array<place, versions.size()> places;

template <int version>
void update(void * host, uint32_t device, const vr::DriverPose_t & pose, uint32_t size)
{
	const auto original = places[version].original.load();
	++calls;
	if (device >= hands.size() or size != sizeof(pose) or not(watched >> device & 1))
		original(host, device, pose, size);
	else
		original(host, device, change(device, pose), size);
}
constexpr std::array<update_function, versions.size()> updates{&update<0>, &update<1>};

bool stay()
{
#ifdef _WIN32
	HMODULE module;
	return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<const wchar_t *>(&stay), &module);
#else
	Dl_info info{};
	return dladdr(reinterpret_cast<const void *>(&stay), &info) and info.dli_fname and dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
#endif
}

bool write(void ** entry, void * value)
{
#ifdef _WIN32
	MEMORY_BASIC_INFORMATION info;
	if (not VirtualQuery(entry, &info, sizeof(info)) or info.State != MEM_COMMIT)
		return false;
	const bool code = info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY);
	DWORD before;
	if (not VirtualProtect(entry, sizeof(value), code ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &before))
		return false;
	std::atomic_ref(*entry).store(value);
	VirtualProtect(entry, sizeof(value), before, &before);
	return true;
#else
	int before = -1;
	if (std::FILE * maps = std::fopen("/proc/self/maps", "r"))
	{
		char line[1024];
		while (before < 0 and std::fgets(line, sizeof(line), maps))
		{
			unsigned long begin, end;
			char r, w, x;
			if (std::sscanf(line, "%lx-%lx %c%c%c", &begin, &end, &r, &w, &x) == 5 and uintptr_t(entry) >= begin and uintptr_t(entry) < end)
				before = (r == 'r' ? PROT_READ : 0) | (w == 'w' ? PROT_WRITE : 0) | (x == 'x' ? PROT_EXEC : 0);
		}
		std::fclose(maps);
	}
	if (before < 0)
		return false;
	const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE));
	void * const start = reinterpret_cast<void *>(uintptr_t(entry) / page * page);
	if (not(before & PROT_WRITE) and mprotect(start, page, before | PROT_WRITE) != 0)
		return false;
	std::atomic_ref(*entry).store(value);
	if (not(before & PROT_WRITE))
		mprotect(start, page, before);
	return true;
#endif
}

int64_t milliseconds()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count();
}
}

std::optional<body_solver::pose> read_pose(const vr::DriverPose_t & pose, float seconds)
{
	if (not is_good(pose))
		return std::nullopt;
	const auto world = to_eigen(pose.qWorldFromDriverRotation), rotation = to_eigen(pose.qRotation);
	const Eigen::Vector3d position = to_eigen(pose.vecPosition) + to_eigen(pose.vecVelocity) * (seconds + pose.poseTimeOffset) + rotation * to_eigen(pose.vecDriverFromHeadTranslation);
	const body_solver::pose res{
	        .position = (to_eigen(pose.vecWorldFromDriverTranslation) + world * position).cast<float>(),
	        .orientation = (world * rotation * to_eigen(pose.qDriverFromHeadRotation)).normalized().cast<float>(),
	};
	if (not res.position.allFinite() or not res.orientation.coeffs().allFinite())
		return std::nullopt;
	return res;
}

still_hands::still_hands(const std::filesystem::path & directory) :
        mark(directory / "still-hands.txt") {}

still_hands::~still_hands()
{
	{
		std::lock_guard lock(mutex);
		for (auto & i: hands)
			i.held = false;
	}
	for (size_t i = 0; i < places.size(); ++i)
	{
		auto & [entry, original] = places[i];
		if (entry and *entry == reinterpret_cast<void *>(updates[i]) and write(entry, reinterpret_cast<void *>(original.load())))
			entry = nullptr;
	}
	if (state == trying)
	{
		std::error_code ec;
		std::filesystem::remove(mark, ec);
	}
}

void still_hands::install()
{
	state = failed;
	if (const auto last = platform::read_whole(mark); last and last->starts_with(SHAUNA_FBT_SIMULATION_VERSION))
	{
		log_warning("hands.skipped", platform::to_show(mark));
		return;
	}
	if (not platform::replace_file(mark, std::string(SHAUNA_FBT_SIMULATION_VERSION) + "\n", false) or not stay())
	{
		log_warning("hands.failed");
		return;
	}
	bool done = false;
	for (size_t i = 0; i < places.size(); ++i)
	{
		auto & [entry, original] = places[i];
		if (not entry)
		{
			vr::EVRInitError error = vr::VRInitError_None;
			void * const host = vr::VRDriverContext()->GetGenericInterface(versions[i], &error);
			if (not host or error != vr::VRInitError_None)
				continue;
			void ** const found = *static_cast<void ***>(host) + update_index;
			if (std::ranges::any_of(places, [&](const place & other) { return other.entry == found; }))
				continue;
			original = reinterpret_cast<update_function>(*found);
			if (not write(found, reinterpret_cast<void *>(updates[i])))
				continue;
			entry = found;
		}
		done = true;
	}
	if (not done)
	{
		std::error_code ec;
		std::filesystem::remove(mark, ec);
		log_warning("hands.failed");
		return;
	}
	state = trying;
	since = milliseconds();
	calls = 0;
	log_info("hands.ready");
}

void still_hands::hold(const std::array<uint64_t, 2> & devices, const std::optional<body_solver::pose> & now)
{
	const auto time = milliseconds();
	if ((devices[0] | devices[1]) and state == waiting)
		install();
	if (state == trying and time - since > 3000)
	{
		state = installed;
		std::error_code ec;
		std::filesystem::remove(mark, ec);
	}
	if (state == waiting or state == failed)
		return;

	{
		std::lock_guard lock(mutex);
		if (now)
			head = now->position.cast<double>();
		const uint64_t all = now ? devices[0] | devices[1] : watched & (devices[0] | devices[1]);
		for (uint32_t i = 0; i < hands.size(); ++i)
		{
			const bool next = all >> i & 1;
			if (next and not hands[i].held)
				hands[i].known = false;
			hands[i].held = next;
			if (next)
				watched |= uint64_t(1) << i;
		}
	}
	for (int side = 0; side < 2; ++side)
	{
		if (not devices[side] or not wanted[side])
			wanted_since[side] = time;
		wanted[side] = devices[side];
		if (devices[side] and time - wanted_since[side] > 1000 and not(still() >> side & 1) and not std::exchange(told[side], true))
			log_warning("hands.not_seen", text(side == 0 ? "driver.left" : "driver.right"), calls.load());
	}
}

void still_hands::correct(uint32_t device, std::optional<body_solver::pose> & pose, float seconds) const
{
	if (device >= hands.size() or not(watched >> device & 1))
		return;
	std::lock_guard lock(mutex);
	const auto & i = hands[device];
	const auto age = clock::now() - i.time;
	if (i.known and (i.held or age < 100ms))
		pose = read_pose(i.real, seconds + std::min(std::chrono::duration<float>(age).count(), 0.05f));
}

uint8_t still_hands::still() const
{
	std::lock_guard lock(mutex);
	uint8_t res = 0;
	for (int side = 0; side < 2; ++side)
	{
		for (uint32_t i = 0; i < hands.size(); ++i)
		{
			if (wanted[side] >> i & 1 and hands[i].held and hands[i].known)
				res |= 1 << side;
		}
	}
	return res;
}
}
