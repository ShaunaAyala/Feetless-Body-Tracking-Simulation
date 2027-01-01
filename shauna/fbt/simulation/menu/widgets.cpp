#include "shauna/fbt/simulation/menu/widgets.h"

#include <algorithm>
#include <cmath>

namespace shauna::fbt::simulation::menu
{
namespace
{
ImU32 mix(ImU32 a, ImU32 b, float t)
{
	ImU32 res = 0;
	for (int i = 0; i < 32; i += 8)
		res |= ImU32(std::lround(float(a >> i & 255) * (1 - t) + float(b >> i & 255) * t)) << i;
	return res;
}

float soften(ImGuiID id, bool on)
{
	auto * storage = ImGui::GetStateStorage();
	float * value = storage->GetFloatRef(id, on ? 1.f : 0.f);
	const float step = ImGui::GetIO().DeltaTime / .12f;
	*value = on ? std::min(1.f, *value + step) : std::max(0.f, *value - step);
	return *value;
}
}

widgets::widgets(painter & paint) :
        paint(paint), s(paint.scale()), origin(ImGui::GetCursorScreenPos()), list(ImGui::GetWindowDrawList()) {}

void widgets::box(float x, float y, float width, float height, ImU32 color, float round)
{
	list->AddRectFilled(at(x, y), at(x + width, y + height), color, round * s);
}

void widgets::rule(float x, float y, float width)
{
	const auto from = at(x, y);
	list->AddRectFilled({from.x, std::round(from.y)}, {from.x + width * s, std::round(from.y) + std::max(1.f, std::round(s))}, colors::line);
}

float widgets::text_height(std::string_view text, float size, bool bold, float width) const
{
	auto * font = bold ? paint.bold_font : paint.regular_font;
	return std::ceil(font->CalcTextSizeA(size * s, FLT_MAX, width * s, text.data(), text.data() + text.size()).y / s);
}

float widgets::measure(std::string_view text, float size, bool bold) const
{
	auto * font = bold ? paint.bold_font : paint.regular_font;
	return font->CalcTextSizeA(size * s, FLT_MAX, 0, text.data(), text.data() + text.size()).x / s;
}

float widgets::write(float x, float y, float width, std::string_view text, float size, ImU32 color, bool bold, float align)
{
	auto * font = bold ? paint.bold_font : paint.regular_font;
	if (align > 0)
		x += std::max(0.f, width - measure(text, size, bold)) * align;
	auto where = at(x, y);
	where = {std::round(where.x), std::round(where.y)};
	list->AddText(font, size * s, where, color, text.data(), text.data() + text.size(), align > 0 ? 0 : width * s);
	return text_height(text, size, bold, align > 0 ? 0 : width);
}

bool widgets::picture(const std::string & name, float x, float y, float width, float height, float fade)
{
	const auto image = paint.find(name);
	if (image.id == ImTextureID_Invalid)
		return false;
	const float fit = std::min(width / image.width, height / image.height);
	const float w = image.width * fit, h = image.height * fit;
	const auto from = at(x + (width - w) / 2, y + (height - h) / 2);
	list->AddImage(ImTextureRef(image.id), from, {from.x + w * s, from.y + h * s}, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, int(fade * 255)));
	return true;
}

bool widgets::button(const std::string & id, float x, float y, float width, float height, std::string_view label, look style, bool enabled)
{
	ImGui::SetCursorScreenPos(at(x, y));
	ImGui::BeginDisabled(not enabled);
	const bool pressed = ImGui::InvisibleButton(id.c_str(), {width * s, height * s});
	const float over = soften(ImGui::GetItemID(), ImGui::IsItemHovered());
	ImGui::EndDisabled();

	ImU32 back = 0, front = colors::purple;
	switch (style)
	{
		case look::main:
			back = mix(colors::purple, colors::deep, over);
			front = colors::paper;
			break;
		case look::second:
			back = mix(colors::lilac, colors::lilac_over, over);
			front = colors::ink;
			break;
		case look::quiet:
			back = mix(colors::lilac & 0xffffff, colors::lilac, over);
			break;
		case look::warm:
			back = mix(colors::coral, colors::coral_over, over);
			front = colors::paper;
			break;
		case look::chosen:
			back = colors::ink;
			front = colors::paper;
			break;
	}
	if (not enabled)
	{
		back = colors::line;
		front = colors::soft;
	}
	if (back >> 24)
		box(x, y, width, height, back, 10);
	const float size = 16;
	write(x, y + (height - text_height(label, size, true, 0)) / 2, width, label, size, front, true, .5f);
	return pressed;
}

bool widgets::button(const std::string & id, float x, float y, float size, sign what, bool on)
{
	ImGui::SetCursorScreenPos(at(x, y));
	const bool pressed = ImGui::InvisibleButton(id.c_str(), {size * s, size * s});
	const float over = soften(ImGui::GetItemID(), ImGui::IsItemHovered());
	const float middle_x = x + size / 2, middle_y = y + size / 2, thick = 2.2f * s;
	ImU32 color = mix(colors::soft, colors::ink, over);
	if (what == sign::power)
	{
		color = on ? colors::paper : colors::purple;
		list->AddCircleFilled(at(middle_x, middle_y), size / 2 * s, on ? mix(colors::purple, colors::deep, over) : mix(colors::paper, colors::lilac, over));
		constexpr float up = -1.5707963f, open = .72f;
		list->PathArcTo(at(middle_x, middle_y + 1), size * .2f * s, up + open, up + 6.2831853f - open, 32);
		list->PathStroke(color, thick);
		list->AddLine(at(middle_x, middle_y - size * .24f), at(middle_x, middle_y - size * .02f), color, thick);
		return pressed;
	}
	list->AddCircleFilled(at(middle_x, middle_y), size / 2 * s, mix(colors::lilac & 0xffffff, colors::lilac_over, over));
	const float half = size * .15f;
	if (what == sign::minimize)
		list->AddLine(at(middle_x - half, middle_y), at(middle_x + half, middle_y), color, thick);
	else
	{
		list->AddLine(at(middle_x - half, middle_y - half), at(middle_x + half, middle_y + half), color, thick);
		list->AddLine(at(middle_x - half, middle_y + half), at(middle_x + half, middle_y - half), color, thick);
	}
	return pressed;
}

bool widgets::heart(const std::string & id, float x, float y, float width, float height, std::string_view label)
{
	ImGui::SetCursorScreenPos(at(x, y));
	const bool pressed = ImGui::InvisibleButton(id.c_str(), {width * s, height * s});
	const float over = soften(ImGui::GetItemID(), ImGui::IsItemHovered());
	box(x, y, width, height, mix(colors::coral, colors::coral_over, over), 10);
	const ImU32 color = colors::paper;
	const float half = 8, middle_x = x + 24, top = y + height / 2 - 2;
	const ImVec2 bottom = at(middle_x, top + 10), dip = at(middle_x, top - 2);
	list->PathLineTo(bottom);
	list->PathBezierCubicCurveTo(at(middle_x - half * 1.9f, top + 1), at(middle_x - half * .9f, top - 9), dip, 16);
	list->PathBezierCubicCurveTo(at(middle_x + half * .9f, top - 9), at(middle_x + half * 1.9f, top + 1), bottom, 16);
	list->_Path.pop_back();
	list->PathFillConcave(color);
	write(middle_x + half + 7, y + (height - text_height(label, 17, true, 0)) / 2, width, label, 17, color, true);
	return pressed;
}

bool widgets::discord(const std::string & id, float x, float y, float size)
{
	ImGui::SetCursorScreenPos(at(x, y));
	const bool pressed = ImGui::InvisibleButton(id.c_str(), {size * s, size * s});
	const float over = soften(ImGui::GetItemID(), ImGui::IsItemHovered());
	box(x, y, size, size, mix(colors::discord, colors::discord_over, over), 10);
	const float logo = size * .58f;
	picture("discord.png", x + (size - logo) / 2, y + (size - logo) / 2, logo, logo);
	return pressed;
}

float widgets::tag(float x, float middle, std::string_view text, const std::string & icon)
{
	constexpr float height = 22, size = 13;
	const float left = icon.empty() ? 9 : 24, width = left + std::ceil(measure(text, size, true)) + 9;
	box(x, middle - height / 2, width, height, colors::lilac_over, height / 2);
	if (not icon.empty())
		picture(icon, x + 3, middle - 8, 16, 16);
	write(x + left, middle - size * letters_middle, width, text, size, colors::deep, true);
	return width;
}

bool widgets::zone(const std::string & id, float x, float y, float width, float height)
{
	ImGui::SetCursorScreenPos(at(x, y));
	return ImGui::InvisibleButton(id.c_str(), {width * s, height * s});
}

float widgets::toggle(const std::string & id, float x, float y, float width, std::string_view title, std::string_view about, bool & value, bool & changed, const std::string & icon)
{
	const float left = icon.empty() ? 0 : 56;
	const float room = width - left - 52 - 16;
	const float title_height = text_height(title, 16, true, room);
	const float about_height = about.empty() ? 0 : text_height(about, 14, false, room) + 1;
	const float height = std::max(icon.empty() ? 48.f : 56.f, title_height + about_height + 18);

	ImGui::SetCursorScreenPos(at(x, y));
	if (ImGui::InvisibleButton(id.c_str(), {width * s, height * s}))
	{
		value = not value;
		changed = true;
	}
	const float on = soften(ImGui::GetItemID(), value);
	const bool over = ImGui::IsItemHovered();

	if (not icon.empty())
	{
		box(x, y + (height - 40) / 2, 40, 40, colors::night, 10);
		picture(icon, x + 5, y + (height - 40) / 2 + 5, 30, 30, .35f + .65f * on);
	}
	const float text_y = y + (height - title_height - about_height) / 2;
	write(x + left, text_y, room, title, 16, colors::ink, true);
	if (not about.empty())
		write(x + left, text_y + title_height + 1, room, about, 14, colors::soft);

	const float sx = x + width - 52, sy = y + (height - 30) / 2;
	box(sx, sy, 52, 30, mix(over ? mix(colors::off, colors::purple, .15f) : colors::off, over ? colors::deep : colors::purple, on), 15);
	list->AddCircleFilled(at(sx + 15 + 22 * on, sy + 15), 12 * s, colors::paper);
	return height;
}

float widgets::slider(const std::string & id, float x, float y, float width, std::string_view title, std::string_view about, std::string_view shown, float & value, float from, float to, float step, bool & changed, bool set)
{
	const float value_width = measure(shown, 16, true);
	const float title_height = write(x, y, width - value_width - 12, title, 16, colors::ink, true);
	write(x, y, width, shown, 16, colors::purple, true, 1);
	const float about_height = about.empty() ? 0 : write(x, y + title_height + 1, width, about, 14, colors::soft) + 1;
	const float bar = y + title_height + about_height + 4;

	ImGui::SetCursorScreenPos(at(x - 12, bar));
	ImGui::InvisibleButton(id.c_str(), {(width + 24) * s, 40 * s});
	const bool held = ImGui::IsItemActive();
	const float over = soften(ImGui::GetItemID(), held or ImGui::IsItemHovered());
	if (held)
	{
		const float part = std::clamp((ImGui::GetIO().MousePos.x - at(x + 14, 0).x) / ((width - 28) * s), 0.f, 1.f);
		const float next = std::clamp(from + std::round(part * (to - from) / step) * step, from, to);
		if (next != value or (not set and ImGui::IsItemActivated()))
		{
			value = next;
			changed = true;
		}
	}
	const float part = std::clamp((value - from) / (to - from), 0.f, 1.f);
	const float knob = x + 14 + (width - 28) * part, middle = bar + 20;
	box(x, middle - 5, width, 10, colors::line, 5);
	box(x, middle - 5, std::max(10.f, knob - x), 10, colors::purple, 5);
	list->AddCircleFilled(at(knob, middle), (14 + over) * s, mix(colors::purple, colors::deep, over));
	list->AddCircleFilled(at(knob, middle), 8 * s, colors::paper);
	return bar + 44 - y;
}

float widgets::choices(const std::string & id, float x, float y, float width, const std::vector<std::string> & names, int & chosen, bool & changed)
{
	const float height = 42;
	float left = 0, top = 0;
	for (size_t i = 0; i < names.size(); ++i)
	{
		const float w = std::ceil(measure(names[i], 16, true)) + 22;
		if (left > 0 and left + w > width)
		{
			left = 0;
			top += height + 8;
		}
		if (button(id + std::to_string(i), x + left, y + top, w, height, names[i], int(i) == chosen ? look::chosen : look::second) and int(i) != chosen)
		{
			chosen = int(i);
			changed = true;
		}
		left += w + 8;
	}
	return top + height;
}

bool widgets::card(const std::string & id, float x, float y, float width, float height, std::string_view title, const std::string & name, bool chosen)
{
	ImGui::SetCursorScreenPos(at(x, y));
	const bool pressed = ImGui::InvisibleButton(id.c_str(), {width * s, height * s});
	const float over = soften(ImGui::GetItemID(), ImGui::IsItemHovered());
	box(x, y, width, height, chosen ? colors::purple : mix(colors::lilac, colors::lilac_over, over), 12);
	picture(name, x + 6, y + 6, width - 12, height - 36);

	std::string text(title);
	const float room = width - 14;
	if (measure(text, 14.5f, true) > room)
	{
		while (not text.empty() and measure(text + "…", 14.5f, true) > room)
		{
			while (not text.empty() and (text.back() & 0xc0) == 0x80)
				text.pop_back();
			if (not text.empty())
				text.pop_back();
		}
		text += "…";
	}
	write(x + 7, y + height - 27, room, text, 14.5f, chosen ? colors::paper : colors::ink, true, .5f);
	return pressed;
}

void widgets::progress(float x, float y, float width, float part)
{
	box(x, y, width, 10, colors::line, 5);
	box(x, y, std::max(10.f, width * std::clamp(part, 0.f, 1.f)), 10, colors::purple, 5);
}

void widgets::end(float height)
{
	ImGui::SetCursorScreenPos(origin);
	ImGui::Dummy({1, height * s});
}
}
