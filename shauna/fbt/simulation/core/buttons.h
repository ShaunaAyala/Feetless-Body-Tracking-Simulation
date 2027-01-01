#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace shauna::fbt::simulation
{
inline constexpr std::array button_names{"trigger", "grip", "stick", "a", "b"};
enum buttons : uint8_t
{
	trigger = 1 << 0,
	grip = 1 << 1,
	stick = 1 << 2,
	button_a = 1 << 3,
	button_b = 1 << 4,
};

struct combination
{
	uint8_t held = 0;
	std::optional<int> hand;

	bool in(uint8_t pressed) const
	{
		return held and (pressed & held) == held;
	}
	static std::optional<combination> parse(std::string_view);
	std::string to_text() const;
	bool operator==(const combination &) const = default;
};

struct buttons_status
{
	bool connected = false;
	bool paused = false;
	std::string error;
	uint8_t legs = 0;
	std::array<uint8_t, 2> given{};
	std::array<uint8_t, 2> pressed{};
	std::string game;

	static buttons_status parse(const std::string &);
	std::string to_text() const;
	bool operator==(const buttons_status &) const = default;
};

enum class press_mode
{
	toggle,
	hold,
};

class leg_buttons
{
	struct side
	{
		bool released = false;
		bool used = false;
	};
	std::array<side, 2> sides;
	uint8_t active_ = 0;

public:
	uint8_t update(const std::array<bool, 2> & held, const std::array<bool, 2> & free, bool allowed, press_mode mode = press_mode::toggle, const std::array<bool, 2> & some = {})
	{
		const uint8_t before = active_;
		if (not allowed)
			active_ = 0;
		for (int i = 0; i < 2; ++i)
		{
			if (not held[i])
			{
				if (mode == press_mode::hold and some[i] and active_ & (1 << i))
					continue;
				sides[i] = {.released = true};
				if (mode == press_mode::hold)
					active_ &= uint8_t(~(1 << i));
				continue;
			}
			if (not sides[i].released)
				continue;
			sides[i].released = false;
			if (not allowed or not free[i])
				continue;
			sides[i].used = true;
			if (mode == press_mode::hold)
				active_ |= uint8_t(1 << i);
			else
				active_ ^= uint8_t(1 << i);
		}
		return before ^ active_;
	}

	void stop()
	{
		*this = {};
	}
	uint8_t active() const
	{
		return active_;
	}
	bool used(int hand) const
	{
		return sides[hand].used;
	}
};
}
