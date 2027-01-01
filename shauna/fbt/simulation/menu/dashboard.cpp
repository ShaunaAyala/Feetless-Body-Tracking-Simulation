#include "shauna/fbt/simulation/menu/dashboard.h"

#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/menu/files.h"
#include "shauna/fbt/simulation/menu/panel.h"

#include <array>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

namespace shauna::fbt::simulation::menu
{
namespace
{
void check(vr::IVROverlay & overlays, vr::EVROverlayError error)
{
	if (error != vr::VROverlayError_None)
		throw std::runtime_error(overlays.GetOverlayErrorNameFromEnum(error));
}
}

int run_dashboard(vr_client & client, link & driver, const parent & steamvr, const std::filesystem::path & resources)
{
	constexpr std::array scales{1.6f, 1.2f, .9f};
	size_t scale = 0;
	auto & system = client.get<vr::IVRSystem>(vr::IVRSystem_Version);
	auto & overlays = client.get<vr::IVROverlay>(vr::IVROverlay_Version);

	vr::VROverlayHandle_t main = vr::k_ulOverlayHandleInvalid, thumbnail = vr::k_ulOverlayHandleInvalid;
	check(overlays, overlays.CreateDashboardOverlay("shauna.fbt.simulation.menu", names::display, &main, &thumbnail));
	const auto icon = (resources / "icon.png").u8string();
	overlays.SetOverlayFromFile(thumbnail, std::string(icon.begin(), icon.end()).c_str());

	std::optional<painter> paint;
	std::optional<panel> menu;
	auto open = [&] {
		menu.reset();
		paint.emplace(panel::width, panel::height, scales[scale], files_in(resources));
		menu.emplace(*paint, panel::actions{
		                             .change = [&](const std::string & json) { driver.change(json); },
		                             .calibrate = [&] { driver.calibrate(); },
		                             .prepare_vrchat = [&](bool wanted) { driver.prepare_vrchat(wanted); },
		                             .save_report = [&] { driver.save_report(); },
		                             .paste_pose = {},
		                             .copy = {},
		                             .open_page = {},
		                             .update = {},
		                             .minimize = {},
		                             .close = {},
		                     });
		const vr::HmdVector2_t size{{float(paint->width()), float(paint->height())}};
		check(overlays, overlays.SetOverlayMouseScale(main, &size));
	};
	open();
	check(overlays, overlays.SetOverlayWidthInMeters(main, 2.4f));
	check(overlays, overlays.SetOverlayInputMethod(main, vr::VROverlayInputMethod_Mouse));
	overlays.SetOverlayFlag(main, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
	log_info("menu.start");

	const auto start = clock_type::now();
	bool drawn = false;
	auto shown = vr::VROverlayError_None;
	int res = closed;
	while (not steamvr.gone())
	{
		vr::VREvent_t event;
		bool quit = false;
		while (system.PollNextEvent(&event, sizeof(event)))
		{
			if (event.eventType == vr::VREvent_Quit)
			{
				system.AcknowledgeQuit_Exiting();
				quit = true;
			}
		}
		if (quit)
			break;
		while (overlays.PollNextOverlayEvent(main, &event, sizeof(event)))
		{
			const auto & mouse = event.data.mouse;
			switch (event.eventType)
			{
				case vr::VREvent_MouseMove:
					paint->move(mouse.x, float(paint->height()) - mouse.y);
					break;
				case vr::VREvent_MouseButtonDown:
				case vr::VREvent_MouseButtonUp:
					paint->move(mouse.x, float(paint->height()) - mouse.y);
					if (mouse.button == vr::VRMouseButton_Left)
						paint->press(event.eventType == vr::VREvent_MouseButtonDown);
					break;
				case vr::VREvent_ScrollSmooth:
				case vr::VREvent_ScrollDiscrete:
					paint->wheel(event.data.scroll.ydelta * (event.eventType == vr::VREvent_ScrollSmooth ? .6f : 1.f));
					break;
				case vr::VREvent_FocusLeave:
				case vr::VREvent_OverlayHidden:
					paint->press(false);
					paint->leave();
					break;
			}
		}

		const auto now = driver.get();
		if (not now.current.steamvr_menu)
		{
			res = not_wanted;
			break;
		}
		const bool seen = overlays.IsOverlayVisible(main);
		if (seen or not drawn)
		{
			const double time = std::chrono::duration<double>(clock_type::now() - start).count();
			if (paint->frame(time, [&] { menu->draw(now, {}, time); }))
			{
				const auto error = overlays.SetOverlayRaw(main, const_cast<uint32_t *>(paint->pixels().data()), uint32_t(paint->width()), uint32_t(paint->height()), 4);
				drawn = error == vr::VROverlayError_None;
				if (error != shown and not drawn)
					log_warning("menu.picture", paint->width(), paint->height(), std::string(overlays.GetOverlayErrorNameFromEnum(error)));
				shown = error;
				if (not drawn and scale + 1 < scales.size())
				{
					++scale;
					shown = vr::VROverlayError_None;
					open();
				}
			}
		}
		std::this_thread::sleep_for(seen ? 25ms : 150ms);
	}
	overlays.DestroyOverlay(main);
	log_info("menu.stop");
	return res;
}
}
