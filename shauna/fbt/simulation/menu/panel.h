#pragma once

#include "shauna/fbt/simulation/menu/link.h"
#include "shauna/fbt/simulation/menu/widgets.h"

#include <functional>
#include <string>

namespace shauna::fbt::simulation::menu
{
struct update_state
{
	enum
	{
		none,
		available,
		downloading,
		failed,
	} step = none;
	std::string version;
	float part = 0;
	std::string reason;
};

class panel
{
public:
	static constexpr int width = 960;
	static constexpr int height = 680;

	enum page
	{
		home,
		poses,
		body,
		controllers,
		more,
	};

	struct actions
	{
		std::function<void(const std::string & json)> change;
		std::function<void()> calibrate;
		std::function<void(bool wanted)> prepare_vrchat;
		std::function<void()> save_report;
		std::function<void()> paste_pose;
		std::function<void(const std::string & text)> copy;
		std::function<void(const std::string & url)> open_page;
		std::function<void()> update;
		std::function<void()> minimize;
		std::function<void()> close;
	};

	panel(painter & paint, actions act) :
	        paint(paint), act(std::move(act)) {}

	void draw(const snapshot &, const update_state &, double time);
	static bool is_grip(float x, float y);
	void show(page next)
	{
		current = next;
		donating = false;
	}

private:
	painter & paint;
	const actions act;
	page current = home;
	body_posture chosen_posture = body_posture::chair;
	double countdown = 0;
	int calibrations = 0;
	double calibrated = 0;
	double message_until = 0;
	int messages = 0;
	bool update_hidden = false;
	int chosen_action = 0;
	bool donating = false;
	std::string note;
	std::string copied;
	double copied_until = 0;
	float donations_height = 560;

	void left(const snapshot &, double time);
	void device(widgets &, const snapshot &);
	float home_page(widgets &, const snapshot &);
	float poses_page(widgets &, const snapshot &);
	float body_page(widgets &, const snapshot &);
	float controllers_page(widgets &, const snapshot &);
	float more_page(widgets &, const snapshot &);
	void donate(double time);
	float donations_list(widgets &, double time);
};
}
