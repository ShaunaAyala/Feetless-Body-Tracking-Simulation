#include "shauna/fbt/simulation/menu/panel.h"

#include "shauna/fbt/simulation/menu/donations.h"

#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace shauna::fbt::simulation::menu
{
namespace
{
constexpr float left_width = 370;
constexpr float margin = 30;
constexpr float inside = panel::width - left_width - 2 * margin;
constexpr float power_size = 40, power_x = left_width - 24 - power_size, power_y = 22;
constexpr float sign_size = 34;

constexpr std::array<std::array<float, 4>, button_names.size()> button_places{{{.185f, .457f, .06f, .06f}, {.503f, .525f, .089f, .087f}, {.429f, .117f, .063f, .051f}, {.416f, .212f, .047f, .03f}, {.273f, .203f, .047f, .03f}}};

constexpr std::array postures{body_posture::chair, body_posture::floor, body_posture::lying_back, body_posture::lying_front, body_posture::lying_side, body_posture::all_fours};

std::string name_of(body_posture posture)
{
	return std::string(magic_enum::enum_name(posture));
}

constexpr std::string_view discord_invite = names::discord_invite;

std::string picture_of(painter & paint, body_posture posture, const std::string & title, bool bed = false)
{
	bed = bed and (posture == body_posture::lying_back or posture == body_posture::lying_front or posture == body_posture::lying_side);
	const std::string end = bed ? "-bed.png" : ".png";
	if (posture == body_posture::standing or posture == body_posture::automatic)
		return "poses/standing.png";
	std::string slug;
	for (unsigned char c: title.starts_with("SP - ") ? title.substr(5) : title)
	{
		if (c < 128 and std::isalnum(c))
			slug += char(std::tolower(c));
		else if (slug.empty() or slug.back() != '-')
			slug += '-';
	}
	const auto own = "poses/" + name_of(posture) + "-" + slug + end;
	if (title.starts_with("SP - ") and paint.find(own).id != ImTextureID_Invalid)
		return own;
	return "poses/" + name_of(posture) + (posture == body_posture::all_fours ? "-puppy" : "-classic") + end;
}

std::string first_letter(std::string text)
{
	if (not text.empty())
		text[0] = char(std::toupper(static_cast<unsigned char>(text[0])));
	return text;
}

std::string number(const char * format, float value)
{
	char res[32];
	std::snprintf(res, sizeof(res), format, value);
	std::string out = res;
	if (text("menu.decimal") == ",")
		std::ranges::replace(out, '.', ',');
	return out;
}
}

bool panel::is_grip(float x, float y)
{
	return y >= 0 and y < 74 and (x < left_width ? x < power_x - 6 : y < 14 and x < width - margin - 2 * sign_size);
}

void panel::left(const snapshot & now, double time)
{
	widgets w(paint);
	w.box(0, 0, left_width, height, colors::ground);
	w.picture("icon.png", 24, 22, 40, 40);
	w.write(76, 21, 270, names::display, 17, colors::ink, true);
	w.write(76, 43, 270, "Feetless Body Tracking Simulation", 13, colors::ink);

	const bool on = now.current.enabled;
	if (w.button("power", power_x, power_y, power_size, sign::power, on))
		act.change(json{{"enabled", not on}}.dump());
	const bool live = now.connected and now.status.tracked and on;
	auto posture = live ? now.status.posture : body_posture::standing;
	std::string title;
	if (current == poses)
		posture = chosen_posture;
	if (const auto it = now.poses.find(posture); it != now.poses.end())
		title = it->second.chosen;
	w.picture(picture_of(paint, posture, title, live and now.current.bed_raise() > 0), 0, 74, left_width, 300, on and not (live and now.status.simple) ? 1.f : .4f);

	std::string big, small;
	if (current == poses)
	{
		big = title;
		small = text("menu.poses.now");
	}
	else if (not now.connected)
	{
		big = text("menu.steamvr_closed");
		small = text("menu.steamvr_closed.about");
	}
	else if (not on)
	{
		big = text("menu.body_off");
		small = text("menu.body_off.about");
	}
	else if (not now.status.tracked)
	{
		big = text("connection.no_headset");
		small = text("menu.no_headset.about");
	}
	else if (now.status.simple)
	{
		big = text("menu.simple");
		small = text("menu.simple.now");
	}
	else
	{
		big = first_letter(posture_name(posture));
		if (now.status.legs)
			small = text(now.status.legs == 3 ? "menu.moving_legs" : now.status.legs == 1 ? "menu.moving_left" : "menu.moving_right");
		else if (now.current.bed_raise() > 0)
			small = format_text("menu.bed.now", number("%.0f", now.current.bed_raise() * 100));
		else
			small = now.current.user_height > 0 ? format_text("menu.height_now", number("%.2f", now.status.height)) : text("menu.no_height");
	}
	const float room = left_width - 60;
	const float big_height = w.text_height(big, 22, true, room);
	w.write(30, 382, room, big, 22, colors::ink, true, big_height < 32 ? .5f : 0);
	const bool one_line = w.measure(small, 15, false) <= room;
	w.write(30, 382 + big_height + 4, room, small, 15, colors::soft, false, one_line ? .5f : 0);
	device(w, now);

	constexpr float square = 48;
	const float button_y = height - 72, beside_discord = room - square - 10;
	if (w.discord("discord", 30 + room - square, button_y, square))
	{
		if (act.open_page)
			act.open_page("https://" + std::string(discord_invite));
		else
		{
			note = format_text("menu.discord.where", discord_invite);
			message_until = time + 10;
		}
	}
	const float donate_width = std::ceil(w.measure(text("menu.donate"), 17, true)) + 54;
	auto below = [&](const char * id, const std::string & label, look style, bool enabled) {
		const float beside = beside_discord - donate_width - 10;
		const bool fits = w.measure(label, 16, true) + 20 <= beside;
		if (fits and w.heart("donate", 30 + beside + 10, button_y, donate_width, 48, text("menu.donate")))
			donating = true;
		return w.button(id, 30, button_y, fits ? beside : beside_discord, 48, label, style, enabled);
	};
	if (countdown > 0)
	{
		const int left = int(std::ceil(countdown - time));
		if (left <= 0)
		{
			countdown = 0;
			calibrations = now.status.calibrations;
			calibrated = -(time + 3);
			act.calibrate();
		}
		below("calibrate", format_text("menu.calibrate.count", std::max(left, 1)), look::main, false);
		return;
	}
	if (calibrated < 0)
	{
		if (now.status.calibrations != calibrations)
			calibrated = time + 2;
		else if (time > -calibrated)
			calibrated = 0;
	}
	if (calibrated > 0 and time > calibrated)
		calibrated = 0;
	if (calibrated > 0)
		below("calibrate", text("menu.calibrate.done"), look::chosen, true);
	else if (now.current.user_height <= 0)
	{
		if (below("height", text("menu.set_height"), look::main, true))
			current = body;
	}
	else if (below("calibrate", text("menu.calibrate"), look::main, live))
		countdown = time + 3;
}

void panel::device(widgets & w, const snapshot & now)
{
	constexpr float x = 24, y = 470, tall = 124, room = left_width - 48, picture = 136;
	const auto & found = now.status.headset;
	const bool there = now.connected and not found.empty();
	w.picture("headsets/" + headset_picture(found) + ".png", x, y, picture, tall, there ? 1.f : .3f);

	std::string about;
	if (not now.connected)
		about = text("menu.device.closed.about");
	else if (not there)
		about = text("menu.device.none.about");
	else
	{
		const auto & [left_hand, right_hand] = now.status.controllers;
		const char * hands = left_hand.empty() ? (right_hand.empty() ? "no_hands" : "no_left") : (right_hand.empty() ? "no_right" : "both");
		about = text(std::string("menu.device.") + hands);
	}
	const auto name = there ? found : text("menu.device.none");
	const float left = x + picture + 14, width = room - picture - 14;
	const float name_height = w.text_height(name, 16, true, width), about_height = w.text_height(about, 13, false, width);
	const float top = y + (tall - name_height - about_height - 3) / 2;
	w.write(left, top, width, name, 16, colors::ink, true);
	w.write(left, top + name_height + 3, width, about, 13, there ? colors::deep : colors::soft);
}

float panel::home_page(widgets & w, const snapshot & now)
{
	float y = 26;
	if (now.vrchat == vrchat_options::state::missing)
	{
		constexpr float space = 18;
		const float width = inside - 2 * space;
		const auto label = text(now.vrchat_waiting ? "menu.vrchat.cancel" : "menu.vrchat.prepare");
		const auto about = text(now.vrchat_waiting ? "menu.vrchat.waiting" : "menu.vrchat.about");
		const float title_height = w.text_height(text("menu.vrchat"), 17, true, width), about_height = w.text_height(about, 14, false, width);
		const float tall = space + title_height + 4 + about_height + 12 + 42 + space;
		w.box(margin, y, inside, tall, colors::lilac, 14);
		float inner = y + space;
		inner += w.write(margin + space, inner, width, text("menu.vrchat"), 17, colors::ink, true) + 4;
		inner += w.write(margin + space, inner, width, about, 14, colors::soft) + 12;
		if (w.button("vrchat", margin + space, inner, std::ceil(w.measure(label, 16, true)) + 36, 42, label, now.vrchat_waiting ? look::quiet : look::main))
			act.prepare_vrchat(not now.vrchat_waiting);
		y += tall + 26;
	}
	y += w.write(margin, y, inside, text("menu.parts"), 28, colors::ink, true) + 8;
	y += w.write(margin, y, inside, text("menu.parts.about"), 15, colors::soft) + 14;

	const struct
	{
		const char * key;
		const char * icon;
		uint8_t bit;
	} parts[]{{"hip", "waist", settings::hip}, {"chest", "chest", settings::chest}, {"knees", "right_knee", settings::knees}, {"feet", "right_foot", settings::feet}, {"elbows", "right_elbow", settings::elbows}};
	for (const auto & i: parts)
	{
		bool value = now.current.trackers & i.bit, changed = false;
		y += w.toggle(i.key, margin, y, inside, text(std::string("menu.part.") + i.key), {}, value, changed, std::string("icons/") + i.icon + ".png");
		w.rule(margin, y, inside);
		y += 1;
		if (changed)
			act.change(json{{"trackers", {{i.key, value}}}}.dump());
	}

	const auto & bed = now.current.bed;
	bool value = bed.enabled, changed = false;
	y += w.toggle("bed", margin, y, inside, text("menu.bed"), text("menu.bed.about"), value, changed, "icons/bed.png");
	if (changed)
		act.change(json{{"bed", {{"enabled", value}}}}.dump());
	if (bed.enabled)
	{
		float tall = std::round(bed.height * 100);
		bool other = false;
		y += w.slider("bed_height", margin, y, inside, text("menu.bed.height"), text("menu.bed.height.about"), format_text("menu.bed.cm", number("%.0f", tall)), tall, 5, 150, 1, other) - 4;
		if (other)
			act.change(json{{"bed", {{"height_cm", tall}}}}.dump());
	}
	w.rule(margin, y, inside);

	const auto & simple = now.current.simple_mode;
	value = simple.enabled;
	changed = false;
	y += 1;
	y += w.toggle("simple_mode", margin, y, inside, text("menu.simple"), text("menu.simple.about"), value, changed) + 4;
	if (changed)
		act.change(json{{"simple_mode", {{"enabled", value}}}}.dump());
	if (simple.enabled)
	{
		int games = int(simple.games);
		bool other = false;
		y += w.choices("simple_games", margin, y, inside, {"Roblox", "Minecraft", text("menu.simple.both")}, games, other);
		if (other)
			act.change(json{{"simple_mode", {{"games", magic_enum::enum_name(simple_games(games))}}}}.dump());
	}
	return y;
}

float panel::poses_page(widgets & w, const snapshot & now)
{
	float y = 26;
	y += w.write(margin, y, inside, text("menu.poses"), 28, colors::ink, true) + 14;
	std::vector<std::string> names;
	int chosen = 0;
	for (size_t i = 0; i < postures.size(); ++i)
	{
		names.push_back(text("menu.posture." + name_of(postures[i])));
		if (postures[i] == chosen_posture)
			chosen = int(i);
	}
	bool changed = false;
	y += w.choices("posture", margin, y, inside, names, chosen, changed) + 16;
	chosen_posture = postures[size_t(chosen)];

	constexpr int columns = 4;
	constexpr float gap = 10, card_width = (inside - gap * (columns - 1)) / columns, card_height = 128;
	int count = 0;
	if (const auto it = now.poses.find(chosen_posture); it != now.poses.end())
	{
		for (const auto & title: it->second.titles)
		{
			const float x = margin + float(count % columns) * (card_width + gap), top = y + float(count / columns) * (card_height + gap);
			if (w.card(name_of(chosen_posture) + std::to_string(count), x, top, card_width, card_height, title, picture_of(paint, chosen_posture, title), title == it->second.chosen))
				act.change(json{{"poses", {{name_of(chosen_posture), title}}}}.dump(-1, ' ', false, json::error_handler_t::replace));
			++count;
		}
	}
	y += float((count + columns - 1) / columns) * (card_height + gap) + 8;
	if (act.paste_pose)
	{
		if (w.button("paste", margin, y, std::ceil(w.measure(text("menu.poses.paste"), 16, true)) + 36, 46, text("menu.poses.paste"), look::second))
			act.paste_pose();
		y += 46 + 10;
		y += w.write(margin, y, inside, text("menu.poses.paste.about"), 14, colors::soft);
	}
	return y;
}

float panel::body_page(widgets & w, const snapshot & now)
{
	const auto & c = now.current;
	float y = 26;
	y += w.write(margin, y, inside, text("menu.body"), 28, colors::ink, true) + 14;

	auto slide = [&](const char * id, std::string shown, float value, float from, float to, float step, bool set = true) -> std::optional<float> {
		bool changed = false;
		const auto key = std::string("menu.") + id;
		y += w.slider(id, margin, y, inside, text(key), text(key + ".about"), shown, value, from, to, step, changed, set) + 12;
		return changed ? std::optional(value) : std::nullopt;
	};
	auto turn = [&](const char * id, bool value) -> std::optional<bool> {
		bool changed = false;
		const auto key = std::string("menu.") + id;
		y += w.toggle(id, margin, y, inside, text(key), text(key + ".about"), value, changed) + 4;
		return changed ? std::optional(value) : std::nullopt;
	};

	const float tall = c.user_height > 0 ? std::round(c.user_height * 100) : 165;
	if (auto v = slide("height", c.user_height > 0 ? format_text("menu.meters", number("%.2f", c.user_height)) : text("menu.not_set"), tall, 120, 220, 1, c.user_height > 0))
		act.change(json{{"height_cm", *v}}.dump());
	if (auto v = slide("hip_motion", number("%.0f %%", c.hip_motion * 100), c.hip_motion * 100, 0, 300, 5))
		act.change(json{{"hip_motion", *v}}.dump());
	if (auto v = slide("body_smoothing", number("%.0f %%", c.body_smoothing * 100), c.body_smoothing * 100, 0, 100, 5))
		act.change(json{{"body_smoothing", *v}}.dump());
	if (auto v = slide("leg_stretch", number("%.0f %%", c.leg_stretch * 100), c.leg_stretch * 100, 0, 100, 5))
		act.change(json{{"leg_stretch", *v}}.dump());

	y += w.write(margin, y, inside, text("menu.hand_moves"), 16, colors::ink, true) + 8;
	int hand = int(c.legs);
	bool changed = false;
	y += w.choices("hand", margin, y, inside, {text("menu.hand.knee"), text("menu.hand.foot"), text("menu.hand.mixed")}, hand, changed) + 8;
	if (changed)
		act.change(json{{"hand_moves", magic_enum::enum_name(leg_control(hand))}}.dump());
	y += w.write(margin, y, inside, text("menu.hand." + std::string(magic_enum::enum_name(leg_control(hand))) + ".about"), 14, colors::soft) + 16;

	if (auto v = slide("feet_reach", number("× %.1f", c.feet_reach), c.feet_reach * 100, 50, 300, 10))
		act.change(json{{"advanced", {{"feet_reach", *v}}}}.dump());
	if (auto v = slide("leg_smoothing", number("%.0f %%", c.leg_smoothing * 100), c.leg_smoothing * 100, 0, 100, 5))
		act.change(json{{"leg_smoothing", *v}}.dump());
	for (auto [key, value]: {std::pair{"push_body", c.push_body}, std::pair{"detect_all_fours", c.detect_all_fours}, std::pair{"detect_lying_front", c.detect_lying_front}, std::pair{"vrchat_calibration", c.vrchat_calibration}, std::pair{"tpose_calibration", c.tpose_calibration}, std::pair{"calibration_sound", c.calibration_sound}, std::pair{"twerk", c.twerk}})
	{
		if (auto v = turn(key, value))
			act.change(json{{key, *v}}.dump());
	}
	return y;
}

namespace
{
struct live_text
{
	std::string text;
	ImU32 color;
};

live_text how_it_goes(const buttons_status & s, const combination & wanted)
{
	if (not s.connected)
	{
		if (s.error.empty())
			return {text("menu.buttons.live.waiting"), colors::soft};
		return {format_text("menu.buttons.live.failed", s.error), colors::bad};
	}
	if (not s.given[0] and not s.given[1])
		return {text(s.paused ? "menu.buttons.live.paused" : "menu.buttons.live.none"), s.paused ? colors::soft : colors::bad};
	for (int side = 0; side < 2; ++side)
	{
		if (wanted.hand and *wanted.hand != side)
			continue;
		if (not s.given[side])
			return {text(side ? "menu.buttons.live.no_right" : "menu.buttons.live.no_left"), colors::bad};
		for (size_t i = 0; i < button_names.size(); ++i)
		{
			if (wanted.held & ~s.given[side] & (1 << i))
				return {format_text("menu.buttons.live.missing", text(std::string("button.") + button_names[i])), colors::bad};
		}
	}
	if (s.paused)
		return {text("menu.buttons.live.paused"), colors::soft};
	return {text("menu.buttons.live.ok"), colors::good};
}
}

float panel::controllers_page(widgets & w, const snapshot & now)
{
	const auto & c = now.current;
	float y = 26;
	y += w.write(margin, y, inside, text("menu.controllers"), 28, colors::ink, true) + 12;

	struct action
	{
		const char * key;
		const combination & now;
		combination usual;
		bool on;
		std::optional<press_mode> mode = {}, usual_mode = {};
	};
	const settings::button_choices usual;
	const std::array actions{
	        action{"legs", c.buttons.legs, usual.legs, c.legs_by_hand, c.buttons.legs_mode, usual.legs_mode},
	        action{"drag", c.buttons.drag, usual.drag, c.space_drag.enabled, c.buttons.drag_mode, usual.drag_mode},
	        action{"drag_back", c.buttons.drag_back, usual.drag_back, c.space_drag.enabled},
	};
	bool changed = false;
	std::vector<std::string> names;
	for (const auto & i: actions)
		names.push_back(text(std::string("menu.buttons.") + i.key));
	y += w.choices("action", margin, y, inside, names, chosen_action, changed) + 14;
	const auto & chosen = actions[size_t(chosen_action)];

	auto turn = [&](const char * key, const char * about, bool value, json (*patch)(bool)) {
		bool pressed = false;
		y += w.toggle(key, margin, y, inside, text(key), about ? std::string_view(text(about)) : std::string_view(), value, pressed) + 4;
		if (pressed)
			act.change(patch(value).dump());
	};
	y -= 6;
	if (chosen_action == 0)
		turn("menu.legs_by_hand", "menu.legs_by_hand.about", c.legs_by_hand, [](bool v) { return json{{"legs_by_hand", v}}; });
	else
		turn("menu.drag.on", "menu.drag.about", c.space_drag.enabled, [](bool v) { return json{{"space_drag", {{"enabled", v}}}}; });
	const float before = y;
	if (chosen_action == 0 and c.legs_by_hand)
		turn("menu.hands_with_legs", "menu.hands_with_legs.about", c.hands_with_legs, [](bool v) { return json{{"hands_with_legs", v}}; });
	const float less = y - before;
	y += 4;
	auto next = chosen.now;
	const bool right = next.hand.value_or(1);
	const bool hold = chosen.mode == press_mode::hold;
	auto put = [&](const combination & buttons, std::optional<press_mode> mode) {
		json changes = json::object();
		if (buttons != chosen.now)
			changes[chosen.key] = buttons.to_text();
		if (mode != chosen.mode)
			changes[std::string(chosen.key) + "_mode"] = magic_enum::enum_name(*mode);
		if (not changes.empty())
			act.change(json{{"buttons", changes}}.dump());
	};

	const float tall = 292 - less, picture = 280 - less;
	w.box(margin, y, inside, tall, colors::ground, 18);
	const float px = margin + 10, py = y + (tall - picture) / 2;
	const std::string file = std::string("controllers/") + (right ? "right" : "left");
	w.picture(file + ".png", px, py, picture, picture);
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		if (next.held & (1 << i))
			w.picture(file + "-" + button_names[i] + ".png", px, py, picture, picture);
	}
	auto label = [&](size_t i) {
		const auto key = std::string("button.") + button_names[i];
		return button_names[i][1] ? text(key) : not next.hand ? text(key) : text(key + (right ? ".right" : ".left"));
	};
	auto press = [&](size_t i) {
		if (next.held != (1 << i))
			next.held ^= uint8_t(1 << i);
	};
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		auto [x, up, half_width, half_height] = button_places[i];
		if (not right)
			x = 1 - x;
		if (w.zone(std::string("part-") + button_names[i], px + (x - half_width) * picture, py + (up - half_height) * picture, 2 * half_width * picture, 2 * half_height * picture))
			press(i);
	}
	const auto & live = now.status.buttons;
	const uint8_t down = live.connected and not live.paused ? next.hand ? live.pressed[right] : live.pressed[0] | live.pressed[1] : 0;
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		if (not(down & (1 << i)))
			continue;
		const float x = px + (right ? button_places[i][0] : 1 - button_places[i][0]) * picture, middle = py + button_places[i][1] * picture;
		w.box(x - 11, middle - 11, 22, 22, colors::paper, 11);
		w.box(x - 8, middle - 8, 16, 16, colors::good, 8);
	}

	const float side = margin + 10 + picture + 14, room = inside - picture - 24 - 20;
	float line = y + 24;
	line += w.write(side, line, room, text(next.held & (next.held - 1) ? hold ? "menu.buttons.hold" : "menu.buttons.press" : hold ? "menu.buttons.hold_one" : "menu.buttons.press_one"), 14, colors::soft) + 8;
	bool first = true;
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		if (not(next.held & (1 << i)))
			continue;
		if (not first)
			line += w.write(side + 12, line - 4, room, "+", 17, colors::purple, true) - 6;
		first = false;
		const float width = w.measure(label(i), 17, true) + 28;
		w.box(side, line, width, 36, colors::purple, 18);
		w.write(side + 14, line + 7, room, label(i), 17, colors::paper, true);
		line += 36 + 4;
	}
	line += 8;
	if (line + 38 < y + tall)
		w.write(side, line, room, text(std::string("menu.buttons.") + chosen.key + (not chosen.mode ? ".about" : hold ? ".hold" : ".toggle")), 14, colors::ink);
	y += tall + 12;
	if (now.connected and c.enabled and chosen.on)
	{
		const auto how = how_it_goes(live, chosen.now);
		w.box(margin + 2, y + 4, 10, 10, how.color, 5);
		y += w.write(margin + 20, y, inside - 20, how.text, 14, how.color) + 12;
	}

	if (next.hand)
	{
		int hand = *next.hand;
		bool other = false;
		y += w.choices("which", margin, y, inside, {text("menu.buttons.left"), text("menu.buttons.right")}, hand, other) + 8;
		if (other)
			next.hand = hand;
	}
	float x = margin;
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		const float width = w.measure(label(i), 15, true) + 32;
		if (w.button(std::string("button-") + button_names[i], x, y, width, 40, label(i), next.held & (1 << i) ? look::main : look::second))
			press(i);
		x += width + 8;
	}
	if (next == chosen.now and (next != chosen.usual or chosen.mode != chosen.usual_mode) and w.button("usual", x, y, w.measure(text("menu.buttons.usual"), 15, true) + 24, 40, text("menu.buttons.usual"), look::quiet))
		put(chosen.usual, chosen.usual_mode);
	else
		put(next, chosen.mode);
	y += 40 + 12;
	if (chosen.mode)
	{
		int mode = int(*chosen.mode);
		bool other = false;
		y += w.choices("mode", margin, y, inside, {text("menu.buttons.mode.toggle"), text("menu.buttons.mode.hold")}, mode, other) + 10;
		if (other)
			put(chosen.now, press_mode(mode));
	}

	for (const auto & i: actions)
	{
		if (&i != &chosen and i.on and chosen.on and i.now.held == chosen.now.held and (not i.now.hand or not chosen.now.hand or i.now.hand == chosen.now.hand))
			y += w.write(margin, y, inside, format_text("menu.buttons.same", text(std::string("menu.buttons.") + i.key)), 14, colors::bad) + 8;
	}

	if (chosen_action != 0 and c.space_drag.enabled)
	{
		float speed = c.space_drag.speed * 100;
		bool moved = false;
		y += 8;
		y += w.slider("speed", margin, y, inside, text("menu.drag.speed"), {}, number("%.0f %%", speed), speed, 10, 500, 10, moved) + 4;
		if (moved)
			act.change(json{{"space_drag", {{"speed", speed}}}}.dump());
		turn("menu.drag.vertical", nullptr, c.space_drag.vertical, [](bool v) { return json{{"space_drag", {{"vertical", v}}}}; });
		turn("menu.drag.invert", nullptr, c.space_drag.invert, [](bool v) { return json{{"space_drag", {{"invert", v}}}}; });
	}
	return y;
}

float panel::more_page(widgets & w, const snapshot & now)
{
	const auto & c = now.current;
	float y = 26;
	y += w.write(margin, y, inside, text("menu.more"), 28, colors::ink, true) + 14;
	auto turn = [&](const char * key, const char * about, bool value, const char * group, const char * name) {
		bool changed = false;
		y += w.toggle(key, margin, y, inside, text(key), about ? std::string_view(text(about)) : std::string_view(), value, changed) + 4;
		if (changed)
			act.change(json{{group, {{name, value}}}}.dump());
	};
	y += w.write(margin, y, inside, text("menu.language"), 16, colors::ink, true) + 8;
	std::vector<std::string> names{text("menu.language.auto")};
	const auto codes = languages();
	int chosen = 0;
	for (size_t i = 0; i < codes.size(); ++i)
	{
		names.push_back(text("language.name", codes[i]));
		if (codes[i] == c.language)
			chosen = int(i) + 1;
	}
	bool changed = false;
	y += w.choices("language", margin, y, inside, names, chosen, changed) + 16;
	if (changed)
		act.change(json{{"language", chosen ? std::string(codes[size_t(chosen) - 1]) : "auto"}}.dump());

	if (now.status.headset_unsure or c.headset != headset_choice::automatic)
	{
		y += w.write(margin, y, inside, text("menu.device.which"), 16, colors::ink, true) + 4;
		y += w.write(margin, y, inside, text("menu.device.which.about"), 14, colors::soft) + 8;
		int which = int(c.headset);
		bool chosen_now = false;
		y += w.choices("headset", margin, y, inside, {text("menu.device.auto"), "Quest 3", "Quest 3S"}, which, chosen_now) + 16;
		if (chosen_now)
			act.change(json{{"headset", magic_enum::enum_name(headset_choice(which))}}.dump());
	}

	turn("menu.updates", "menu.updates.about", c.check_updates, "advanced", "check_updates");
	turn("menu.steamvr_menu", "menu.steamvr_menu.about", c.steamvr_menu, "advanced", "steamvr_menu");
	turn("menu.show_in_discord", "menu.show_in_discord.about", c.show_in_discord, "advanced", "show_in_discord");
	y += 18;
	y += w.write(margin, y, inside, text("menu.report"), 16, colors::ink, true) + 4;
	y += w.write(margin, y, inside, text("menu.report.about"), 14, colors::soft) + 10;
	if (w.button("report", margin, y, 240, 42, text("menu.report.save"), look::second))
		act.save_report();
	y += 62;
	y += w.write(margin, y, inside, std::string(names::display) + " " + SHAUNA_FBT_SIMULATION_VERSION, 14, colors::soft);
	return y;
}

float panel::donations_list(widgets & w, double time)
{
	constexpr float photo = 96;
	float y = 26;
	w.picture("donate/photo.png", margin, y, photo, photo);
	{
		const float x = margin + photo + 20, room = inside - photo - 20 - 24;
		const float title = w.text_height(text("menu.donate.title"), 28, true, room), about = w.text_height(text("menu.donate.about"), 15, false, room);
		const float top = y + (photo - title - about - 4) / 2;
		w.write(x, top, room, text("menu.donate.title"), 28, colors::ink, true);
		w.write(x, top + title + 4, room, text("menu.donate.about"), 15, colors::soft);
	}
	y += photo + 20;

	struct way
	{
		const char * icon;
		std::string title, tag;
		const char * tag_icon;
		std::string shown;
		std::string_view value;
		bool page = false;
	};
	const way ways[]{
	        {"donate/paypal-card.png", text("menu.donate.card"), "Ko-fi", "", std::string(donations::page.substr(donations::page.find("//") + 2)), donations::page, true},
	        {"donate/transfer.png", "Mercado Pago", "Argentina", "", format_text("menu.donate.alias", donations::alias), donations::alias},
	        {"donate/usdt.png", "USDT", text("menu.donate.trc20"), "donate/tron.png", std::string(donations::usdt), donations::usdt},
	        {"donate/ltc.png", "LTC", text("menu.donate.litecoin"), "donate/ltc.png", std::string(donations::ltc), donations::ltc},
	};
	if (time > copied_until)
		copied.clear();
	for (const auto & i: ways)
	{
		constexpr float tall = 86, icon = 48, press = 100, title = 17, field = 32;
		w.box(margin, y, inside, tall, colors::lilac, 14);
		w.picture(i.icon, margin + 14, y + (tall - icon) / 2, icon, icon);
		const float x = margin + 14 + icon + 14;
		const bool pressable = bool(i.page ? act.open_page : act.copy);
		const float right = margin + inside - 14, room = (pressable ? right - press - 12 : right) - x;
		w.write(x, y + 13, room, i.title, title, colors::ink, true);
		w.tag(x + w.measure(i.title, title, true) + 10, y + 13 + title * letters_middle, i.tag, i.tag_icon);
		const float below = y + tall - 12 - field;
		const float size = std::min(15.f, 15 * (room - 24) / w.measure(i.shown, 15, false));
		w.box(x, below, room, field, colors::paper, 9);
		w.write(x + 12, below + field / 2 - size * letters_middle, 0, i.shown, size, colors::ink);
		if (not pressable)
			;
		else if (i.page)
		{
			if (w.button("open", right - press, y + (tall - 42) / 2, press, 42, text("menu.donate.open"), look::warm))
				act.open_page(std::string(i.value));
		}
		else
		{
			const bool done = copied == i.value;
			if (w.button(i.icon, right - press, y + (tall - 42) / 2, press, 42, text(done ? "menu.donate.copied" : "menu.donate.copy"), done ? look::chosen : look::main))
			{
				act.copy(std::string(i.value));
				copied = i.value;
				copied_until = time + 2;
			}
		}
		y += tall + 10;
	}
	y += 4;
	y += w.write(margin, y, inside, text("menu.donate.network"), 15, colors::bad, true) + 4;
	if (not act.copy)
		y += w.write(margin, y, inside, text("menu.donate.outside"), 15, colors::soft) + 4;
	return y;
}

void panel::donate(double time)
{
	const float s = paint.scale();
	ImGui::SetNextWindowPos({0, 0});
	ImGui::SetNextWindowSize({float(paint.width()), float(paint.height())});
	ImGui::Begin("donations", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
	constexpr float wide = inside + 2 * margin, x = (width - wide) / 2;
	const float y = (height - donations_height) / 2;
	{
		widgets w(paint);
		w.box(0, 0, width, height, (colors::ink & 0xffffff) | 150u << 24);
		w.box(x, y, wide, donations_height, colors::paper, 20);
	}
	ImGui::SetCursorScreenPos({x * s, y * s});
	widgets w(paint);
	donations_height = donations_list(w, time) + 22;
	const bool closed = w.button("close-donations", wide - 14 - sign_size, 14, sign_size, sign::close);
	const auto mouse = ImGui::GetIO().MousePos;
	const bool outside = mouse.x < x * s or mouse.x > (x + wide) * s or mouse.y < y * s or mouse.y > (y + donations_height) * s;
	if (closed or (outside and ImGui::IsMouseClicked(ImGuiMouseButton_Left)))
		donating = false;
	ImGui::End();
}

void panel::draw(const snapshot & now, const update_state & update, double time)
{
	set_language(now.current.language);
	const float s = paint.scale();
	ImGui::SetNextWindowPos({0, 0});
	ImGui::SetNextWindowSize({float(paint.width()), float(paint.height())});
	ImGui::PushStyleColor(ImGuiCol_WindowBg, colors::paper);
	ImGui::Begin("menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
	left(now, time);

	ImGui::SetCursorScreenPos({left_width * s, 0});
	{
		widgets w(paint);
		const char * tabs[]{"menu.tab.home", "menu.tab.poses", "menu.tab.body", "menu.tab.controllers", "menu.tab.more"};
		float room = inside;
		if (act.close)
		{
			room -= 2 * sign_size + 8;
			if (w.button("minimize", margin + room + 8, 20, sign_size, sign::minimize))
				act.minimize();
			if (w.button("close", margin + room + 8 + sign_size, 20, sign_size, sign::close))
				act.close();
		}
		const float tab_width = room / 5;
		w.rule(margin, 61, inside);
		for (int i = 0; i < 5; ++i)
		{
			const float x = margin + tab_width * float(i);
			ImGui::SetCursorScreenPos(w.at(x, 14));
			if (ImGui::InvisibleButton(tabs[i], {tab_width * s, 48 * s}))
				current = page(i);
			const bool here = current == i;
			w.write(x, 28, tab_width, text(tabs[i]), 16, here ? colors::purple : ImGui::IsItemHovered() ? colors::ink : colors::soft, true, .5f);
			if (here)
				w.box(x, 60, tab_width, 3, colors::purple);
		}
	}

	if (now.messages != messages)
	{
		messages = now.messages;
		message_until = time + 6;
		note.clear();
	}
	const bool banner = update.step != update_state::none and not update_hidden;
	const float bottom = banner ? 76 : 0;

	ImGui::SetCursorScreenPos({left_width * s, 64 * s});
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, 0);
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, colors::off);
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, colors::purple);
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, colors::deep);
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 14 * s);
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 7 * s);
	const char * ids[]{"home", "poses", "body", "controllers", "more"};
	ImGui::BeginChild(ids[current], {(width - left_width) * s, (height - 64 - bottom) * s}, 0, ImGuiWindowFlags_NoBackground);
	{
		widgets w(paint);
		float y = 0;
		switch (current)
		{
			case home:
				y = home_page(w, now);
				break;
			case poses:
				y = poses_page(w, now);
				break;
			case body:
				y = body_page(w, now);
				break;
			case controllers:
				y = controllers_page(w, now);
				break;
			case more:
				y = more_page(w, now);
				break;
		}
		w.end(y + 24);
	}
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(4);

	ImGui::SetCursorScreenPos({left_width * s, 0});
	widgets w(paint);
	if (banner)
	{
		const float y = height - bottom;
		w.rule(0, y, width - left_width);
		std::string line = format_text("menu.update.available", update.version);
		if (update.step == update_state::downloading)
			line = format_text("menu.update.downloading", int(update.part * 100));
		else if (update.step == update_state::failed)
			line = format_text("menu.update.failed", update.reason);
		else if (not act.update)
			line += ". " + text("menu.update.outside");
		const float yes = std::ceil(w.measure(text("menu.update.yes"), 16, true)) + 36, no = std::ceil(w.measure(text("menu.update.no"), 16, true)) + 24;
		float right = width - left_width - margin;
		if (update.step == update_state::downloading)
			w.progress(margin, y + 48, inside, update.part);
		else
		{
			if (act.update)
			{
				right -= yes;
				if (w.button("update", right, y + 15, yes, 46, text("menu.update.yes")))
					act.update();
				right -= 6;
			}
			right -= no;
			if (w.button("no-update", right, y + 15, no, 46, text("menu.update.no"), look::quiet))
				update_hidden = true;
		}
		const float room = update.step == update_state::downloading ? inside : right - margin - 10;
		const float tall = w.text_height(line, 15, true, room);
		w.write(margin, update.step == update_state::downloading ? y + 18 : y + (bottom - tall) / 2, room, line, 15, colors::ink, true);
	}
	if (const auto & said = note.empty() ? now.message : note; time < message_until and not said.empty())
	{
		ImGui::SetNextWindowPos({left_width * s, 0});
		ImGui::SetNextWindowSize({(width - left_width) * s, height * s});
		ImGui::Begin("message", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
		widgets m(paint);
		const float room = inside - 40;
		const float w_text = std::min(room, std::ceil(m.measure(said, 15, true)) + 1);
		const float tall = m.text_height(said, 15, true, w_text);
		const float x = (width - left_width - w_text - 40) / 2, y = height - bottom - tall - 24 - 18;
		m.box(x, y, w_text + 40, tall + 24, note.empty() and now.failed ? colors::bad : colors::ink, 10);
		m.write(x + 20, y + 12, w_text, said, 15, colors::paper, true);
		ImGui::End();
	}
	ImGui::End();
	ImGui::PopStyleColor();
	if (donating)
		donate(time);
}
}
