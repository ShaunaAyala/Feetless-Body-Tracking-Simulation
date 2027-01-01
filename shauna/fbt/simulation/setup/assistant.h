#pragma once

#include "shauna/fbt/simulation/menu/widgets.h"
#include "shauna/fbt/simulation/setup/install.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace shauna::fbt::simulation::setup
{
class assistant
{
public:
	static constexpr int width = 860;
	static constexpr int height = 540;

	enum mode
	{
		first,
		update,
		uninstall,
	};

	assistant(menu::painter &, places, mode, std::filesystem::path this_program);
	void draw(double time);
	static bool is_grip(float x, float y)
	{
		return y >= 0 and (x < 350 or (y < 70 and x < width - 100));
	}
	std::function<void()> minimize;
	bool must_close() const
	{
		return finished;
	}
	bool busy() const
	{
		return now == waiting or now == working;
	}
	bool wants_menu() const
	{
		return open_menu;
	}

private:
	enum step
	{
		welcome,
		waiting,
		working,
		done,
		failed,
		ask_removal,
		removed,
	};
	menu::painter & paint;
	const places where;
	const mode how;
	const std::filesystem::path this_program;
	const std::optional<std::string> before;

	std::atomic<step> now;
	std::atomic<float> part = 0;
	std::mutex mutex;
	std::string reason;
	double next_look = 0;
	bool finished = false, open_menu = false;
	std::jthread worker;

	void begin();
};
}
