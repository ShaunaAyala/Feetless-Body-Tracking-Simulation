#include "shauna/fbt/simulation/driver/device_finder.h"

#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace shauna::fbt::simulation
{
namespace
{
std::string load_resource(const std::string & name)
{
	auto * resources = vr::VRResources();
	const uint32_t size = resources->LoadSharedResource(name.c_str(), nullptr, 0);
	if (size == 0 or size > 4 * 1024 * 1024)
		return {};
	std::string text(size, 0);
	const uint32_t read = resources->LoadSharedResource(name.c_str(), text.data(), size);
	text.resize(std::min(read, size));
	while (not text.empty() and text.back() == 0)
		text.pop_back();
	return text;
}

std::vector<std::string> model_files(const std::string & render_model)
{
	if (render_model.empty())
		return {};
	std::string driver;
	std::string name = render_model;
	if (const auto end = name.find('}'); name.front() == '{' and end != std::string::npos)
	{
		driver = name.substr(0, end + 1) + "/";
		name = name.substr(end + 1);
	}
	while (not name.empty() and name.back() == '/')
		name.pop_back();
	const std::string base = name.substr(name.find_last_of('/') + 1);
	const std::string directory = name.substr(0, name.size() - base.size());
	std::vector<std::string> res{driver + "rendermodels/" + base + "/" + base + ".json"};
	if (const auto start = directory.find_first_not_of('/'); start != std::string::npos)
		res.push_back(driver + directory.substr(start) + base + "/" + base + ".json");
	return res;
}

std::string read_file(const std::filesystem::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}
}

device_info read_info(vr::PropertyContainerHandle_t device)
{
	auto read = [&](vr::ETrackedDeviceProperty property) { return vr::VRProperties()->GetStringProperty(device, property); };
	return {
	        .model = read(vr::Prop_ModelNumber_String),
	        .manufacturer = read(vr::Prop_ManufacturerName_String),
	        .system = read(vr::Prop_TrackingSystemName_String),
	        .type = read(vr::Prop_ControllerType_String),
	        .render_model = read(vr::Prop_RenderModelName_String),
	};
}

std::optional<body_solver::pose> read_pose(const vr::TrackedDevicePose_t & pose)
{
	if (not pose.bPoseIsValid or not pose.bDeviceIsConnected)
		return std::nullopt;
	const auto & m = pose.mDeviceToAbsoluteTracking.m;
	Eigen::Matrix3f rotation;
	rotation << m[0][0], m[0][1], m[0][2], m[1][0], m[1][1], m[1][2], m[2][0], m[2][1], m[2][2];
	if (not rotation.allFinite() or rotation.determinant() < 0.5f)
		return std::nullopt;
	return body_solver::pose{
	        .position = {m[0][3], m[1][3], m[2][3]},
	        .orientation = Eigen::Quaternionf(rotation).normalized(),
	};
}

std::pair<std::optional<grip_offset>, const char *> device_finder::find_grip(const std::string & type, const std::string & render_model, int side)
{
	const auto key = type + "\n" + render_model + "\n" + std::to_string(side);
	if (const auto it = grips.find(key); it != grips.end())
		return it->second;

	std::pair<std::optional<grip_offset>, const char *> res{std::nullopt, "driver.grip_general"};
	std::vector<std::string> models;
	for (const auto & file: model_files(render_model))
	{
		if (auto text = load_resource(file); not text.empty())
			models.push_back(std::move(text));
	}
	for (const auto & model: models)
	{
		if (const auto grip = grip_from_model(model, "openxr_grip"); grip and not res.first)
			res = {grip, "driver.grip_model"};
	}
	if (not res.first)
	{
		if (const auto grip = known_grip(type, side))
			res = {grip, "driver.grip_table"};
	}
	for (const auto & model: models)
	{
		if (const auto grip = grip_from_model(model, "handgrip"); grip and not res.first)
			res = {grip, "driver.grip_model"};
	}
	if (not res.first and models.empty())
		return res;
	return grips[key] = res;
}

std::optional<float> device_finder::find_floor(vr::PropertyContainerHandle_t headset)
{
	auto * properties = vr::VRProperties();
	const uint64_t universe = properties->GetUint64Property(headset, vr::Prop_CurrentUniverseId_Uint64);
	if (universe == 0)
		return std::nullopt;

	if (const auto json = properties->GetStringProperty(headset, vr::Prop_DriverProvidedChaperoneJson_String); not json.empty())
	{
		if (const auto height = height_from_floor(json, universe))
			return height;
	}
	std::vector<std::filesystem::path> files;
	if (const auto path = properties->GetStringProperty(headset, vr::Prop_DriverProvidedChaperonePath_String); not path.empty())
		files.push_back(std::u8string(path.begin(), path.end()));
	for (const auto & steam: platform::steam_directories())
		files.push_back(steam / "config" / "chaperone_info.vrchap");

	for (const auto & file: files)
	{
		std::error_code ec;
		const auto time = std::filesystem::last_write_time(file, ec);
		if (ec)
			continue;
		if (time != rooms_time or universe != rooms_universe)
		{
			const auto height = height_from_floor(read_file(file), universe);
			if (not height)
				continue;
			rooms_time = time;
			rooms_universe = universe;
			rooms_height = height;
		}
		return rooms_height;
	}
	return universe == rooms_universe ? rooms_height : std::nullopt;
}

void device_finder::guess_sides(const std::vector<uint32_t> & unknown)
{
	std::erase_if(guessed_sides, [&](const auto & i) { return std::ranges::find(unknown, i.first) == unknown.end(); });
	if (unknown.empty())
		return;

	vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
	vr::VRServerDriverHost()->GetRawTrackedDevicePoses(0, poses, vr::k_unMaxTrackedDeviceCount);
	const auto head = read_pose(poses[vr::k_unTrackedDeviceIndex_Hmd]);
	if (not head)
		return;
	std::vector<std::pair<float, uint32_t>> visible;
	for (uint32_t i: unknown)
	{
		if (const auto pose = read_pose(poses[i]))
			visible.emplace_back((head->orientation.inverse() * (pose->position - head->position)).x(), i);
	}
	std::ranges::sort(visible);
	if (visible.size() >= 2)
	{
		const auto left = visible.front().second;
		const auto right = visible.back().second;
		const bool known = guessed_sides.contains(left) and guessed_sides.contains(right);
		const bool wrong = known and guessed_sides[left] == 1 and visible.back().first - visible.front().first > 0.25f;
		crossed = wrong ? crossed + 1 : 0;
		if (not known or crossed >= 5)
		{
			guessed_sides = {{left, 0}, {right, 1}};
			crossed = 0;
		}
	}
	else if (visible.size() == 1 and guessed_sides.empty())
		guessed_sides[visible.front().second] = visible.front().first < 0 ? 0 : 1;
}

devices device_finder::find()
{
	devices res;
	auto * properties = vr::VRProperties();
	const auto headset = properties->TrackedDeviceToPropertyContainer(vr::k_unTrackedDeviceIndex_Hmd);
	if (properties->GetInt32Property(headset, vr::Prop_DeviceClass_Int32) != vr::TrackedDeviceClass_HMD)
		return res;
	res.headset = read_info(headset);
	res.height_from_floor = find_floor(headset);

	std::vector<uint32_t> unknown;
	std::vector<std::pair<uint32_t, int>> found;
	for (uint32_t i = 1; i < vr::k_unMaxTrackedDeviceCount; ++i)
	{
		const auto container = properties->TrackedDeviceToPropertyContainer(i);
		if (properties->GetInt32Property(container, vr::Prop_DeviceClass_Int32) != vr::TrackedDeviceClass_Controller)
			continue;
		const auto role = properties->GetInt32Property(container, vr::Prop_ControllerRoleHint_Int32);
		if (role == vr::TrackedControllerRole_LeftHand)
			found.emplace_back(i, 0);
		else if (role == vr::TrackedControllerRole_RightHand)
			found.emplace_back(i, 1);
		else if (role == vr::TrackedControllerRole_Invalid)
			unknown.push_back(i);
	}
	guess_sides(unknown);
	for (const auto & [index, side]: guessed_sides)
		found.emplace_back(index, side);

	for (const auto & [index, side]: found)
	{
		controller c{.index = index, .info = read_info(properties->TrackedDeviceToPropertyContainer(index)), .grip = {}};
		const auto [grip, source] = find_grip(c.info.type, c.info.render_model, side);
		c.grip = grip.value_or(general_grip());
		c.known = grip.has_value();
		c.grip_source = source;
		res.hands[side].push_back(std::move(c));
	}
	return res;
}
}
