#include "check.h"
#include "shauna/fbt/simulation/core/names.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/menu/update.h"
#include "shauna/fbt/simulation/setup/assistant.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <random>
#include <stdexcept>
#include <thread>

using namespace shauna::fbt::simulation;
using namespace shauna::fbt::simulation::setup;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
fs::path directory;
fs::path pictures;

std::string read(const fs::path & path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}
void write(const fs::path & path, const std::string & content)
{
	fs::create_directories(path.parent_path());
	std::ofstream(path, std::ios::binary) << content;
}
template <typename F>
bool fails(F && f)
{
	try
	{
		f();
		return false;
	}
	catch (const std::exception &)
	{
		return true;
	}
}

places in(const std::string & name)
{
	return {directory / name / "programs", directory / name / "openvrpaths.vrpath", std::getenv("CI") != nullptr};
}
json drivers(const places & where)
{
	return json::parse(read(where.paths))["external_drivers"];
}
std::string path_text(const places & where)
{
	const auto res = fs::path(where.driver()).make_preferred().u8string();
	return {res.begin(), res.end()};
}

void versions()
{
	using menu::is_newer;
	CHECK(is_newer("0.2.0", "0.1.0") and is_newer("0.10.0", "0.9.2") and is_newer("1.0.0", "0.99.99"));
	CHECK(not is_newer("0.1.0", "0.1.0") and not is_newer("0.1.0", "0.1.1"));
	CHECK(not is_newer("nightly", "0.1.0") and not is_newer("0.2", "0.1.0") and not is_newer("0.2.0-beta", "0.1.0") and not is_newer("", "0.1.0"));

	CHECK(menu::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	CHECK(menu::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK(menu::sha256(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

	const std::string page(menu::releases_page), digest(64, 'a');
	auto file = [&](const std::string & url) {
		return json{{"name", "FBT-Simulation-Setup.exe"}, {"browser_download_url", url}, {"digest", "sha256:" + digest}, {"size", 1234}};
	};
	const json list{
	        {{"tag_name", "v0.9.0"}, {"draft", true}},
	        {{"tag_name", "v0.2.0"}, {"assets", {file(page + "/download/v0.2.0/FBT-Simulation-Setup.exe")}}},
	        {{"tag_name", "v0.3.0"}, {"prerelease", true}, {"assets", {{{"name", "linux.tar.gz"}}, file(page + "/download/v0.3.0/FBT-Simulation-Setup.exe")}}},
	        {{"tag_name", "v0.1.0"}},
	        7,
	};
	const auto found = menu::newest_release(list.dump(), "0.1.0");
	CHECK(found and found->version == "0.3.0" and found->size == 1234 and found->digest == digest and found->url.ends_with("v0.3.0/FBT-Simulation-Setup.exe"));
	CHECK(not menu::newest_release(list.dump(), "0.3.0"));
	CHECK(not menu::newest_release(R"({"message": "Not Found"})", "0.1.0") and not menu::newest_release("<html>", "0.1.0"));

	json other{{{"tag_name", "v0.2.0"}, {"assets", {file("https://example.com/FBT-Simulation-Setup.exe")}}}};
	CHECK(menu::newest_release(other.dump(), "0.1.0") and menu::newest_release(other.dump(), "0.1.0")->url.empty());
	other[0]["assets"][0] = file(page + "/download/v0.2.0/FBT-Simulation-Setup.exe");
	other[0]["assets"][0].erase("digest");
	CHECK(menu::newest_release(other.dump(), "0.1.0")->url.empty());
}

void files()
{
	const std::string good(package());
	const auto content = unpack(good);
	const std::string folder = std::string(names::driver) + "/";
	CHECK(content.contains(folder + "driver.vrdrivermanifest") and content.contains(folder + "menu/icon.png") and content.contains(folder + "version.txt"));
	CHECK(content.size() > 100 and content.contains(folder + "menu/poses/floor-side-sit.png"));
	std::printf("El instalador lleva %zu archivos en %.1f MB\n", content.size(), double(good.size()) / 1e6);
	CHECK(fails([&] { unpack(std::string_view(good).substr(0, good.size() / 2)); }));
	CHECK(fails([&] { unpack(""); }));
	CHECK(fails([&] { unpack("<html>something that is not a file of this kind</html>"); }));
	auto changed = good;
	changed[changed.size() / 2] ^= 8;
	CHECK(fails([&] { unpack(changed); }));
}

void installing()
{
	const auto nothing = [](float) {};
	const auto program = directory / "downloads" / "FBT-Simulation-Setup (1).exe";
	write(program, "the installer");

	const auto without = in("without");
	CHECK(not has_steamvr(without) and fails([&] { install(without, package(), program, nothing); }) and not fs::exists(without.root));

	const auto where = in("José 太郎");

	const json before{{"config", {"a"}}, {"external_drivers", {"/opt/other_driver", "/old/place/shauna_fbt_simulation/"}}, {"runtime", {"b"}}, {"version", 1}};
	write(where.paths, before.dump(1, '\t'));
	CHECK(has_steamvr(where) and not installed_version(where));
	float last = 0;
	bool forward = true;
	install(where, package(), program, [&](float part) {
		forward = forward and part >= last;
		last = part;
	});
	CHECK(forward and last == 1);
	CHECK(installed_version(where) == SHAUNA_FBT_SIMULATION_VERSION);
	CHECK((drivers(where) == json{"/opt/other_driver", path_text(where)}));
	auto now = json::parse(read(where.paths));
	CHECK(now["config"] == before["config"] and now["runtime"] == before["runtime"] and now["version"] == 1);
	CHECK(read(where.installer()) == "the installer");
	size_t count = 0;
	for (const auto & i: fs::recursive_directory_iterator(where.driver()))
		count += i.is_regular_file();
	CHECK(count == unpack(package()).size());
	CHECK(not fs::exists(where.root / "new") and not fs::exists(where.root / "old"));

	write(where.driver() / "version.txt", "0.0.9\r\n");
	write(where.driver() / "from-before.txt", "old");
	CHECK(installed_version(where) == "0.0.9");
	install(where, package(), where.installer(), nothing);
	CHECK(installed_version(where) == SHAUNA_FBT_SIMULATION_VERSION and not fs::exists(where.driver() / "from-before.txt"));
	CHECK(drivers(where).size() == 2 and read(where.installer()) == "the installer");

	write(where.driver() / "version.txt", "0.0.9");
	auto changed = std::string(package());
	changed[changed.size() / 2] ^= 8;
	CHECK(fails([&] { install(where, changed, program, nothing); }));
	CHECK(installed_version(where) == "0.0.9");
#ifndef _WIN32
	fs::permissions(where.paths.parent_path(), fs::perms::owner_write, fs::perm_options::remove);
	write(where.driver() / "from-before.txt", "old");
	auto odd = json::parse(read(where.paths));
	CHECK(fails([&] { change_steamvr_paths(where.paths, where.driver(), false); }));
	CHECK(json::parse(read(where.paths)) == odd);
	fs::permissions(where.paths.parent_path(), fs::perms::owner_write, fs::perm_options::add);
#endif

	uninstall(where);
	CHECK(not installed_version(where) and not fs::exists(where.root));
	CHECK((drivers(where) == json{"/opt/other_driver"}));
	now = json::parse(read(where.paths));
	CHECK(now["config"] == before["config"] and now["runtime"] == before["runtime"]);
	uninstall(where);
	CHECK((drivers(where) == json{"/opt/other_driver"}));
}

struct screen
{
	std::map<std::string, std::string> files = unpack(package());
	menu::painter paint;
	assistant steps;
	double time = 0;

	screen(places where, assistant::mode how) :
	        paint(assistant::width, assistant::height, 1.5f, [this](const std::string & name) { return files[std::string(names::driver) + "/menu/" + name]; }),
	        steps(paint, std::move(where), how, directory / "downloads" / "FBT-Simulation-Setup (1).exe")
	{
		steps.minimize = [this] { ++minimized; };
		frames(10);
	}
	int minimized = 0;
	void frames(int count)
	{
		for (int i = 0; i < count; ++i)
			paint.frame(time += 1. / 60, [&] { steps.draw(time); });
	}
	void click(float x, float y)
	{
		paint.move(x * 1.5f, y * 1.5f);
		frames(2);
		paint.press(true);
		frames(2);
		paint.press(false);
		frames(10);
	}
	void wait(std::chrono::seconds most = 40s)
	{
		const auto end = std::chrono::steady_clock::now() + most;
		while (std::chrono::steady_clock::now() < end and steps.busy())
		{
			std::this_thread::sleep_for(20ms);
			frames(4);
		}
		frames(60);
	}
	void save(const std::string & name)
	{
		if (pictures.empty())
			return;
		std::ofstream file(pictures / (name + ".ppm"), std::ios::binary);
		file << "P6\n"
		     << paint.width() << " " << paint.height() << "\n255\n";
		for (uint32_t i: paint.pixels())
			file.write(reinterpret_cast<const char *>(&i), 3);
	}
};

void window()
{
	const auto where = in("window");
	const float yes = assistant::width - 60, bottom = assistant::height - 54;
	{
		screen s(where, assistant::first);
		s.save("1-bienvenida");
		s.click(yes, bottom);
		s.wait();
		s.save("2-sin-steamvr");
		CHECK(not s.steps.must_close() and not fs::exists(where.root));
		write(where.paths, "{}");
		s.click(yes, bottom);
		s.wait();
		s.save("3-listo");
		CHECK(installed_version(where) and drivers(where).size() == 1);
		s.click(yes, bottom);
		CHECK(s.steps.must_close() and s.steps.wants_menu());
	}
	write(where.driver() / "version.txt", "0.0.9");
	{
		screen s(where, assistant::first);
		s.save("4-actualizar");
		s.click(assistant::width - 20 - 51, 37);
		CHECK(s.minimized == 1 and not s.steps.must_close());
		s.click(assistant::width - 20 - 17, 37);
		CHECK(s.steps.must_close() and not s.steps.wants_menu() and installed_version(where) == "0.0.9");
		CHECK(assistant::is_grip(400, 30) and not assistant::is_grip(assistant::width - 40, 37) and not assistant::is_grip(yes, bottom));
	}
#ifndef _WIN32
	{
		const auto open = directory / "setup-test" / "in-use";
		write(open, "");
		screen s(where, assistant::update);
		s.wait(2s);
		s.save("5-cierra");
		CHECK(installed_version(where) == "0.0.9");
		fs::remove(open);
		s.wait();
		CHECK(installed_version(where) == SHAUNA_FBT_SIMULATION_VERSION and s.steps.must_close() and s.steps.wants_menu());
	}
#endif
	{
		screen s(where, assistant::uninstall);
		s.save("6-quitar");
		CHECK(installed_version(where));
		s.click(yes, bottom);
		s.wait();
		s.save("7-quitado");
		CHECK(not installed_version(where) and drivers(where).empty());
		s.click(yes, bottom);
		CHECK(s.steps.must_close() and not s.steps.wants_menu());
	}
}
}

int main(int argc, char ** argv)
{
	directory = fs::temp_directory_path() / ("fbt-setup-" + std::to_string(std::random_device{}()));
	fs::create_directories(directory);
#ifndef _WIN32
	setenv("SHAUNA_FBT_SIMULATION_DIR", directory.c_str(), 1);
#endif
	if (argc > 1)
		pictures = argv[1];
	set_language("es");
	versions();
	files();
	installing();
	window();
	std::error_code ec;
	fs::remove_all(directory, ec);
	return finish();
}
