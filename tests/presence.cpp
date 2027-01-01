#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/presence.h"

#include "check.h"
#include "fake_discord.h"

#include <cstdlib>
#include <ctime>
#include <memory>

using namespace shauna::fbt::simulation;
using namespace std::chrono_literals;

int main()
{
	const auto directory = std::filesystem::temp_directory_path() / ("fbt-discord-" + std::to_string(std::time(nullptr) % 100000));
	std::filesystem::create_directories(directory);
#ifdef _WIN32
	_wputenv_s(L"SHAUNA_FBT_SIMULATION_DIR", directory.c_str());
#else
	setenv("SHAUNA_FBT_SIMULATION_DIR", directory.c_str(), 1);
#endif
	set_language("en");
	std::mutex mutex;
	std::vector<std::string> lines;
	set_log([&](log_level, std::string_view line) {
		std::lock_guard lock(mutex);
		lines.emplace_back(line);
	});
	auto logged = [&](std::string_view what) {
		std::lock_guard lock(mutex);
		int res = 0;
		for (const auto & i: lines)
			res += i.find(what) != std::string::npos;
		return res;
	};

	const presence::card card{
	        .title = "FBT Simulation",
	        .details = "Cuerpo completo sin trackers",
	        .state = "Quest 3",
	        .first = {"Get it", "https://example.com/"},
	        .second = {"Join", "https://example.com/discord"},
	        .picture = "https://example.com/logo.png",
	};
	const presence::times quick{.retry = 150ms, .between = 200ms, .look = 20ms};

	{
		fake_discord discord(directory);
		presence me("123", quick);
		std::this_thread::sleep_for(300ms);
		CHECK(discord.arrived() == 0);
		me.show(std::nullopt);
		std::this_thread::sleep_for(100ms);
		CHECK(discord.arrived() == 0);

		const auto before = std::time(nullptr);
		me.show(card);
		CHECK(soon([&] { return discord.cards().size() == 1; }));
		const auto heard = discord.heard();
		CHECK(heard.size() == 2 and heard[0].what == 0 and heard[0].content == nlohmann::json({{"v", 1}, {"client_id", "123"}}));
		if (heard.size() == 2)
		{
			const auto & args = heard[1].content["args"];
			const auto & a = args["activity"];
			CHECK(args["pid"].is_number_unsigned() and args["pid"] > 0);
			CHECK(a["type"] == 0 and a["details"] == card.details and a["state"] == card.state);
			CHECK(a["assets"]["large_image"] == card.picture and a["assets"]["large_text"] == card.title);
			CHECK(a["buttons"] == nlohmann::json::array({{{"label", "Get it"}, {"url", "https://example.com/"}}, {{"label", "Join"}, {"url", "https://example.com/discord"}}}));
			const auto start = a["timestamps"]["start"].get<std::time_t>();
			CHECK(start <= before and start > before - 10);
		}
		CHECK(soon([&] { return logged("Discord shows") == 1; }));

		me.show(card);
		std::this_thread::sleep_for(400ms);
		CHECK(discord.cards().size() == 1);
		auto other = card;
		for (const char * state: {"Quest 2", "Pico 4", "Quest 3S"})
		{
			other.state = state;
			me.show(other);
			std::this_thread::sleep_for(30ms);
		}
		CHECK(soon([&] { const auto c = discord.cards(); return c.back()["state"] == "Quest 3S"; }));
		CHECK(discord.cards().size() <= 3);
		CHECK(discord.cards().back()["timestamps"] == discord.cards().front()["timestamps"]);
		other.state.clear();
		me.show(other);
		CHECK(soon([&] { return not discord.cards().back().contains("state"); }));

		discord.ask();
		CHECK(soon([&] { const auto h = discord.heard(); return h.back().what == 4 and h.back().content == nlohmann::json({{"hello", 1}}); }));

		me.show(std::nullopt);
		CHECK(soon([&] { return discord.cards().back().is_null() and discord.left() == 1; }));
		std::this_thread::sleep_for(300ms);
		CHECK(discord.arrived() == 1);
		me.show(card);
		CHECK(soon([&] { return discord.arrived() == 2 and not discord.cards().back().is_null(); }));
	}

	{
		presence me("123", quick);
		me.show(card);
		std::this_thread::sleep_for(200ms);
		for (int i = 0; i < 2; ++i)
		{
			fake_discord discord(directory);
			CHECK(soon([&] { return discord.cards().size() == 1; }));
		}
	}

	{
		fake_discord discord(directory);
		{
			presence me("123", quick);
			me.show(card);
			CHECK(soon([&] { return discord.cards().size() == 1; }));
		}
		CHECK(soon([&] { return discord.cards().size() == 2 and discord.cards().back().is_null() and discord.left() == 1; }));
	}

	{
		fake_discord discord(directory, fake_discord::mood::silent);
		const auto start = std::chrono::steady_clock::now();
		{
			presence me("123", quick);
			me.show(card);
			CHECK(soon([&] { return discord.heard().size() == 1; }));
			std::this_thread::sleep_for(300ms);
			CHECK(discord.cards().empty());
		}
		CHECK(std::chrono::steady_clock::now() - start < 2s);
	}

	{
		fake_discord discord(directory, fake_discord::mood::rejects);
		presence me("123", quick);
		me.show(card);
		CHECK(soon([&] { return discord.arrived() >= 3; }));
		CHECK(logged("Invalid Client ID") == 1);
		CHECK(discord.cards().empty());
	}
	set_log({});
	std::error_code ec;
	std::filesystem::remove_all(directory, ec);
	return finish();
}
