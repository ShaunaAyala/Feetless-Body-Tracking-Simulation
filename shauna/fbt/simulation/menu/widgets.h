#pragma once

#include "shauna/fbt/simulation/menu/painter.h"

#include <imgui.h>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation::menu
{
namespace colors
{
inline constexpr ImU32 ground = IM_COL32(0xd6, 0xc8, 0xf2, 255);
inline constexpr ImU32 paper = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 ink = IM_COL32(0x1f, 0x16, 0x33, 255);
inline constexpr ImU32 soft = IM_COL32(0x5b, 0x52, 0x6f, 255);
inline constexpr ImU32 purple = IM_COL32(0x6a, 0x2f, 0xd0, 255);
inline constexpr ImU32 deep = IM_COL32(0x58, 0x22, 0xb4, 255);
inline constexpr ImU32 lilac = IM_COL32(0xf1, 0xec, 0xfa, 255);
inline constexpr ImU32 lilac_over = IM_COL32(0xe4, 0xda, 0xf6, 255);
inline constexpr ImU32 line = IM_COL32(0xe2, 0xdc, 0xee, 255);
inline constexpr ImU32 off = IM_COL32(0xc9, 0xb8, 0xe4, 255);
inline constexpr ImU32 night = IM_COL32(0x1b, 0x1e, 0x26, 255);
inline constexpr ImU32 good = IM_COL32(0x1c, 0x85, 0x5a, 255);
inline constexpr ImU32 coral = IM_COL32(0xff, 0x5e, 0x5b, 255);
inline constexpr ImU32 coral_over = IM_COL32(0xe8, 0x3f, 0x3c, 255);
inline constexpr ImU32 discord = IM_COL32(0x58, 0x65, 0xf2, 255);
inline constexpr ImU32 discord_over = IM_COL32(0x47, 0x52, 0xc4, 255);
inline constexpr ImU32 bad = IM_COL32(0xb0, 0x21, 0x4a, 255);
}

enum class look
{
	main,
	second,
	quiet,
	chosen,
	warm,
};

enum class sign
{
	close,
	minimize,
	power,
};

inline constexpr float letters_middle = .54f;

class widgets
{
	painter & paint;
	const float s;
	ImVec2 origin;
	ImDrawList * list;

public:
	explicit widgets(painter &);

	ImVec2 at(float x, float y) const
	{
		return {origin.x + x * s, origin.y + y * s};
	}
	void box(float x, float y, float width, float height, ImU32 color, float round = 0);
	void rule(float x, float y, float width);
	float write(float x, float y, float width, std::string_view text, float size = 16, ImU32 color = colors::ink, bool bold = false, float align = 0);
	float measure(std::string_view text, float size, bool bold) const;
	float text_height(std::string_view text, float size, bool bold, float width) const;
	float tag(float x, float middle, std::string_view text, const std::string & icon = {});
	bool picture(const std::string & name, float x, float y, float width, float height, float fade = 1);

	bool button(const std::string & id, float x, float y, float width, float height, std::string_view label, look = look::main, bool enabled = true);
	bool button(const std::string & id, float x, float y, float size, sign, bool on = false);
	bool heart(const std::string & id, float x, float y, float width, float height, std::string_view label);
	bool discord(const std::string & id, float x, float y, float size);
	bool zone(const std::string & id, float x, float y, float width, float height);
	float toggle(const std::string & id, float x, float y, float width, std::string_view title, std::string_view about, bool & value, bool & changed, const std::string & icon = {});
	float slider(const std::string & id, float x, float y, float width, std::string_view title, std::string_view about, std::string_view shown, float & value, float from, float to, float step, bool & changed, bool set = true);
	float choices(const std::string & id, float x, float y, float width, const std::vector<std::string> & names, int & chosen, bool & changed);
	bool card(const std::string & id, float x, float y, float width, float height, std::string_view title, const std::string & picture, bool chosen);
	void progress(float x, float y, float width, float part);
	void end(float height);
};
}
