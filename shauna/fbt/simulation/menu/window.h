#pragma once

#include "shauna/fbt/simulation/menu/painter.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace shauna::fbt::simulation::menu
{
class window
{
	struct data;
	std::unique_ptr<data> own;

public:
	static float scale(int width, int height);

	using grip = std::function<bool(float x, float y)>;

	window(const std::string & title, const painter &, grip);
	~window();

	bool wait(painter &, int milliseconds);
	void show(const painter &);
	void close();
	void minimize();
	std::string copied();
	void copy(const std::string & text);

	static bool find(const std::string & title);
	static void show_error(const std::string & title, const std::string & message);
	static void open_page(const std::string & url);
	static bool open_program(const std::filesystem::path &, const std::string & arguments);
};
}
