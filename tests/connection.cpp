#include "check.h"
#include "http_client.h"
#include "shauna/fbt/simulation/core/control.h"
#include "shauna/fbt/simulation/core/custom_pose.h"
#include "shauna/fbt/simulation/core/text.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <random>
#include <thread>

using namespace shauna::fbt::simulation;
namespace fs = std::filesystem;
using nlohmann::json;

static std::string read(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

int main()
{
	set_language("es");
	const auto directory = fs::temp_directory_path() / ("fbt-conexion-ñ-" + std::to_string(std::random_device{}()));
	const auto file = directory / "settings.json";
	fs::create_directories(directory);
	auto menu = std::make_unique<control>(file, directory / "poses", directory);

	const auto connection = json::parse(read(directory / "connection.json"));
	const std::string url = connection["url"], key = connection["key"];
	CHECK(url.starts_with("http://127.0.0.1:") and url.ends_with("/v1/"));
	CHECK(key.size() == 32);
	const uint16_t port = uint16_t(std::stoi(url.substr(17)));
#ifndef _WIN32
	CHECK((fs::status(directory / "connection.json").permissions() & fs::perms::all) == (fs::perms::owner_read | fs::perms::owner_write));
#endif

	CHECK(ask(port, "", "GET", "/v1/state").status == 401);
	CHECK(ask(port, std::string(32, '0'), "GET", "/v1/state").status == 401);
	CHECK(ask(port, key + "0", "PATCH", "/v1/settings", "{}").status == 401);
	CHECK(ask(port, key, "GET", "/v1/state", "", "example.com").status == 403);
	CHECK(ask(port, key, "GET", "/v1/state", "", "localhost:" + std::to_string(port)).status == 200);
	const auto before = ask(port, "", "OPTIONS", "/v1/settings");
	CHECK(before.status == 204 and before.head.find("Access-Control-Allow-Origin: *") != std::string::npos);
	CHECK(ask(port, key, "GET", "/v1/other").status == 404);
	CHECK(ask(port, key, "DELETE", "/v1/settings").status == 405);
	CHECK(send_text(port, "hello\r\n\r\n").starts_with("HTTP/1.1 400"));
	CHECK(send_text(port, "GET /" + std::string(20'000, 'a')).starts_with("HTTP/1.1 413"));
	CHECK(send_text(port, "POST / HTTP/1.1\r\nContent-Length: 99999999999\r\n\r\n").starts_with("HTTP/1.1 413"));
	CHECK(send_text(port, "POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n").starts_with("HTTP/1.1 400"));

	auto state = [&] { return json::parse(ask(port, key, "GET", "/v1/state").body); };
	CHECK(state()["tracked"] == false and state()["posture"].is_null());
	CHECK(ask(port, key, "POST", "/v1/calibrate").status == 409);
	CHECK(not menu->take_calibration());
	menu->set_status({.tracked = true, .posture = body_posture::lying_side, .height = 1.655f, .floor = -1.25f, .calibrating = true, .calibrations = 2, .headset = "Quest 3", .controllers = {"L", "R"}});
	const auto now = state();
	CHECK(now["name"] == "shauna.fbt.simulation" and now["tracked"] == true and now["posture"] == "lying_side");
	CHECK(now["height_cm"] == 165.5 and now["floor_cm"] == -125.0 and now["calibrating"] == true and now["calibrations"] == 2);
	CHECK(now["headset"] == "Quest 3" and now["controllers"]["right"] == "R");
	CHECK(ask(port, key, "POST", "/v1/calibrate").status == 200);
	CHECK(menu->take_calibration() and not menu->take_calibration());

	auto change = [&](const std::string & patch, size_t each = 1 << 20) { return ask(port, key, "PATCH", "/v1/settings", patch, "", each); };
	auto saved = [&] { return settings::parse(read(file)); };
	CHECK(not menu->take_changed());
	CHECK(change(R"({"height_cm": 165.5, "trackers": {"chest": false}, "poses": {"chair": "SP - Lotus"}})").status == 200);
	CHECK(menu->take_changed() and not menu->take_changed());
	CHECK(std::abs(saved().user_height - 1.655f) < 1e-5 and saved().trackers == (settings::hip | settings::knees | settings::feet | settings::elbows));
	CHECK(saved().poses.at(body_posture::chair) == "SP - Lotus");
	CHECK(read(file).find("// ") != std::string::npos);
	const auto answer = change(R"({"twerk": true, "advanced": {"grip": {"left": {"position": [0.01, 0.02, 0.03], "rotation": [1, 2.5, 3]}}}})", 7);
	CHECK(answer.status == 200 and json::parse(answer.body)["height_cm"] == 165.5 and json::parse(answer.body)["twerk"] == true);
	CHECK(saved().twerk and saved().grip[0] and saved().grip[0]->rotation[1] == 2.5f and not saved().grip[1]);
	CHECK(change(R"({"advanced": {"grip": {"left": null}}, "floor_cm": -12})").status == 200);
	CHECK(not saved().grip[0] and std::abs(*saved().floor + 0.12f) < 1e-5);
	CHECK(change(R"({"floor_cm": null})").status == 200 and not saved().floor);

	const auto good = read(file);
	for (const char * wrong: {"", "[]", "{", R"({"twerk": "yes"})", R"({"twek": true})", R"({"trackers": {"tail": true}})", R"({"posture": "flying"})"})
		CHECK(change(wrong).status == 400);
	CHECK(change(R"({"twek": true})").body.find("«twek»") != std::string::npos);
	CHECK(read(file) == good);
	std::ofstream(file, std::ios::binary) << "{ \"height_cm\": ";
	CHECK(change(R"({"twerk": false})").status == 409);
	CHECK(read(file) == "{ \"height_cm\": ");
	std::ofstream(file, std::ios::binary) << good;

	menu->set_poses({{body_posture::floor, {{"A", "B"}, "B"}}});
	const auto list = json::parse(ask(port, key, "GET", "/v1/poses").body);
	CHECK(list["floor"]["titles"].size() == 2 and list["floor"]["chosen"] == "B");
	body_poses poses;
	poses.load({}, {});
	const custom_pose mine{.title = "Piernas / ../cruzadas", .author = {}, .posture = body_posture::chair, .frames = {{.duration = 0, .pose = poses.get(body_posture::chair)}}};
	const auto code = mine.code();
	const auto added = ask(port, key, "POST", "/v1/poses", code);
	CHECK(added.status == 200 and json::parse(added.body)["added"][0]["posture"] == "chair");
	CHECK(read(directory / "poses" / "pose-piernas-cruzadas.txt") == code);
	CHECK(ask(port, key, "POST", "/v1/poses", code).status == 200);
	CHECK(ask(port, key, "POST", "/v1/poses", code + "\n").status == 200);
	CHECK(std::distance(fs::directory_iterator(directory / "poses"), {}) == 2);
	CHECK(ask(port, key, "POST", "/v1/poses", "hello").status == 400);

	std::vector<std::jthread> many;
	std::atomic<int> answered = 0;
	for (int i = 0; i < 8; ++i)
		many.emplace_back([&] {
			for (int j = 0; j < 25; ++j)
				answered += ask(port, key, "GET", "/v1/state").status == 200;
		});
	many.clear();
	CHECK(answered == 200);

	for (const auto language: languages())
	{
		set_language(language);
		CHECK(settings::parse(saved().to_text()) == [&] {
			auto s = saved();
			return s;
		}());
	}

	menu.reset();
	CHECK(not fs::exists(directory / "connection.json"));
	CHECK(ask(port, key, "GET", "/v1/state").status == 0);
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}
