#pragma once

#include <cstdint>
#include <functional>
#include <imgui.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace shauna::fbt::simulation::menu
{
struct picture
{
	struct level
	{
		int width = 0;
		int height = 0;
		std::vector<uint32_t> pixels;
	};
	std::vector<level> levels;

	int width() const
	{
		return levels.at(0).width;
	}
	int height() const
	{
		return levels.at(0).height;
	}
	static picture decode(const std::string & png);
};

class painter
{
	struct texture;

	int width_, height_;
	float scale_;
	ImGuiContext * context;
	std::string regular, bold;
	std::map<std::string, std::pair<picture, std::unique_ptr<texture>>> pictures;
	std::map<const ImTextureData *, std::unique_ptr<texture>> textures;
	std::vector<uint32_t> picture_;
	std::vector<uint32_t> before;
	std::vector<uint32_t> last_draw;
	double last_time = 0;

	void draw(const ImDrawData &);
	void update_textures(ImDrawData &);

public:
	ImFont * regular_font = nullptr;
	ImFont * bold_font = nullptr;

	using reader = std::function<std::string(const std::string & name)>;

	painter(int width, int height, float scale, reader);
	painter(const painter &) = delete;
	~painter();

	int width() const
	{
		return width_;
	}
	int height() const
	{
		return height_;
	}
	float scale() const
	{
		return scale_;
	}

	void move(float x, float y);
	void leave();
	void press(bool down);
	void wheel(float lines);

	bool frame(double time, const std::function<void()> & contents);
	const std::vector<uint32_t> & pixels() const
	{
		return picture_;
	}

	struct image
	{
		ImTextureID id = ImTextureID_Invalid;
		float width = 0;
		float height = 0;
	};
	image find(const std::string & name);

private:
	reader read;
};
}
