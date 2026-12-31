#include "shauna/fbt/simulation/driver/tracker.h"

#include "shauna/fbt/simulation/core/names.h"

#include <cstring>
#include <utility>

namespace shauna::fbt::simulation
{
namespace
{
constexpr std::pair<vr::ETrackedDeviceProperty, const char *> icons[]{
        {vr::Prop_NamedIconPathDeviceOff_String, "off"},
        {vr::Prop_NamedIconPathDeviceSearching_String, "searching"},
        {vr::Prop_NamedIconPathDeviceSearchingAlert_String, "searching_alert"},
        {vr::Prop_NamedIconPathDeviceReady_String, "ready"},
        {vr::Prop_NamedIconPathDeviceReadyAlert_String, "ready_alert"},
        {vr::Prop_NamedIconPathDeviceNotReady_String, "not_ready"},
        {vr::Prop_NamedIconPathDeviceStandby_String, "standby"},
        {vr::Prop_NamedIconPathDeviceAlertLow_String, "alert_low"},
};

vr::DriverPose_t empty_pose()
{
	vr::DriverPose_t res{};
	res.qWorldFromDriverRotation = {1, 0, 0, 0};
	res.qDriverFromHeadRotation = {1, 0, 0, 0};
	res.qRotation = {1, 0, 0, 0};
	res.result = vr::TrackingResult_Running_OutOfRange;
	res.poseIsValid = false;
	res.deviceIsConnected = true;
	return res;
}
}

tracker::tracker(const description & info, std::function<std::string(std::string_view)> debug) :
        info_(info), debug(std::move(debug)), pose(empty_pose())
{}

void tracker::update(tracker_state state, const body_solver::pose & p)
{
	vr::DriverPose_t next;
	{
		std::lock_guard lock(mutex);
		if (state == tracker_state::tracked)
		{
			for (int i = 0; i < 3; ++i)
				pose.vecPosition[i] = p.position[i];
			const auto & q = p.orientation;
			pose.qRotation = {q.w(), q.x(), q.y(), q.z()};
		}
		pose.poseIsValid = state == tracker_state::tracked;
		pose.result = state == tracker_state::tracked ? vr::TrackingResult_Running_OK : vr::TrackingResult_Running_OutOfRange;
		pose.deviceIsConnected = state != tracker_state::disconnected;
		next = pose;
	}
	if (const uint32_t device = id; device != vr::k_unTrackedDeviceIndexInvalid)
		vr::VRServerDriverHost()->TrackedDevicePoseUpdated(device, next, sizeof(next));
}

vr::DriverPose_t tracker::GetPose()
{
	std::lock_guard lock(mutex);
	return pose;
}

vr::EVRInitError tracker::Activate(uint32_t device)
{
	auto * properties = vr::VRProperties();
	const auto container = properties->TrackedDeviceToPropertyContainer(device);
	auto set = [&](vr::ETrackedDeviceProperty property, const std::string & value) {
		properties->SetStringProperty(container, property, value.c_str());
	};

	const std::string path = std::string(names::driver) + "/" + info_.serial;
	set(vr::Prop_TrackingSystemName_String, names::driver);
	set(vr::Prop_ManufacturerName_String, names::display);
	set(vr::Prop_ModelNumber_String, info_.name);
	set(vr::Prop_SerialNumber_String, info_.serial);
	set(vr::Prop_RegisteredDeviceType_String, path);
	set(vr::Prop_ControllerType_String, info_.controller_type);
	set(vr::Prop_InputProfilePath_String, "{htc}/input/vive_tracker_profile.json");
	const std::string resources = "{" + std::string(names::driver) + "}/";
	set(vr::Prop_RenderModelName_String, resources + "rendermodels/" + info_.serial);
	for (auto [property, state]: icons)
		set(property, resources + "icons/" + info_.serial + "_" + state + "@2x.png");
	properties->SetInt32Property(container, vr::Prop_ControllerRoleHint_Int32, vr::TrackedControllerRole_OptOut);
	properties->SetBoolProperty(container, vr::Prop_DeviceProvidesBatteryStatus_Bool, false);
	properties->SetBoolProperty(container, vr::Prop_WillDriftInYaw_Bool, false);

	vr::ETrackedPropertyError error;
	const auto headset = properties->TrackedDeviceToPropertyContainer(vr::k_unTrackedDeviceIndex_Hmd);
	const auto universe = properties->GetUint64Property(headset, vr::Prop_CurrentUniverseId_Uint64, &error);
	if (error == vr::TrackedProp_Success and universe != 0)
		properties->SetUint64Property(container, vr::Prop_CurrentUniverseId_Uint64, universe);

	const std::string key = "/devices/" + path;
	char role[vr::k_unMaxSettingsKeyLength] = "";
	vr::VRSettings()->GetString(vr::k_pch_Trackers_Section, key.c_str(), role, sizeof(role));
	if (role[0] == 0)
		vr::VRSettings()->SetString(vr::k_pch_Trackers_Section, key.c_str(), info_.role);

	id = device;
	return vr::VRInitError_None;
}

void tracker::Deactivate()
{
	id = vr::k_unTrackedDeviceIndexInvalid;
}

void tracker::DebugRequest(const char * request, char * response, uint32_t size)
{
	if (size == 0)
		return;
	const auto text = debug(request ? request : "");
	const size_t length = std::min<size_t>(text.size(), size - 1);
	std::memcpy(response, text.data(), length);
	response[length] = 0;
}
}
