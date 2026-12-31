#include "shauna/fbt/simulation/core/buttons.h"

#include <cctype>

namespace shauna::fbt::simulation
{
std::optional<combination> combination::parse(std::string_view text)
{
	auto clean = [](std::string_view part) {
		std::string res;
		for (unsigned char c: part)
		{
			if (not std::isspace(c))
				res += char(std::tolower(c));
		}
		return res;
	};
	combination res;
	if (const auto colon = text.find(':'); colon != std::string_view::npos)
	{
		const auto side = clean(text.substr(0, colon));
		if (side != "left" and side != "right")
			return std::nullopt;
		res.hand = side == "right";
		text.remove_prefix(colon + 1);
	}
	while (true)
	{
		const auto plus = text.find('+');
		auto name = clean(text.substr(0, plus));
		if (name == "x")
			name = "a";
		else if (name == "y")
			name = "b";
		const uint8_t before = res.held;
		for (size_t i = 0; i < button_names.size(); ++i)
		{
			if (name == button_names[i])
				res.held |= uint8_t(1 << i);
		}
		if (res.held == before)
			return std::nullopt;
		if (plus == std::string_view::npos)
			return res;
		text.remove_prefix(plus + 1);
	}
}

std::string combination::to_text() const
{
	std::string res;
	for (size_t i = 0; i < button_names.size(); ++i)
	{
		if (held & (1 << i))
			res += (res.empty() ? "" : " + ") + std::string(button_names[i]);
	}
	return (hand ? *hand ? "right: " : "left: " : "") + res;
}
}
