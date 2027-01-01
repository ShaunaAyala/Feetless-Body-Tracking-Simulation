#include "shauna/fbt/simulation/core/buttons.h"

#include <cctype>
#include <nlohmann/json.hpp>
#include <stdexcept>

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

buttons_status buttons_status::parse(const std::string & text)
{
	try
	{
		const auto json = nlohmann::json::parse(text);
		auto read = [](const nlohmann::json & from) -> uint8_t {
			const auto names = from.get<std::string>();
			if (names.empty())
				return 0;
			const auto found = combination::parse(names);
			if (not found or found->hand)
				throw std::runtime_error(names);
			return found->held;
		};
		buttons_status res{
		        .connected = json.at("connected"),
		        .paused = json.at("paused"),
		        .error = json.at("error"),
		        .legs = 0,
		        .given = {},
		        .pressed = {},
		        .game = json.value("game", ""),
		};
		for (int side = 0; side < 2; ++side)
		{
			const auto & hand = json.at(side == 0 ? "left" : "right");
			res.given[side] = read(hand.at("given"));
			res.pressed[side] = read(hand.at("pressed"));
			if (hand.at("leg").get<bool>())
				res.legs |= uint8_t(1 << side);
		}
		return res;
	}
	catch (const nlohmann::json::exception & e)
	{
		throw std::runtime_error(e.what());
	}
}

std::string buttons_status::to_text() const
{
	nlohmann::json res{{"connected", connected}, {"paused", paused}, {"error", error}, {"game", game}};
	for (int side = 0; side < 2; ++side)
	{
		res[side == 0 ? "left" : "right"] = {
		        {"given", combination{.held = given[side], .hand = {}}.to_text()},
		        {"pressed", combination{.held = pressed[side], .hand = {}}.to_text()},
		        {"leg", bool(legs & (1 << side))},
		};
	}
	return res.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}
}
