#include "shauna/fbt/simulation/core/device_names.h"

#include <array>
#include <utility>

namespace shauna::fbt::simulation
{
namespace
{
std::string simple(std::string_view text)
{
	std::string res;
	for (char c: text)
	{
		if (c >= 'A' and c <= 'Z')
			res += char(c - 'A' + 'a');
		else if ((c >= 'a' and c <= 'z') or (c >= '0' and c <= '9'))
			res += c;
	}
	return res;
}
struct rule
{
	std::array<std::string_view, 2> words;
	std::string_view name;
};
constexpr std::string_view quest_3_or_3s = "Meta Quest 3 / 3S";
constexpr rule headsets[] = {
        {{"quest3s"}, "Meta Quest 3S"},
        {{"panther"}, "Meta Quest 3S"},
        {{"ventura"}, "Meta Quest 3S"},
        {{"quest3"}, quest_3_or_3s},
        {{"eureka"}, quest_3_or_3s},
        {{"questpro"}, "Meta Quest Pro"},
        {{"seacliff"}, "Meta Quest Pro"},
        {{"quest2"}, "Meta Quest 2"},
        {{"miramar"}, "Meta Quest 2"},
        {{"hollywood"}, "Meta Quest 2"},
        {{"quest"}, "Meta Quest"},
        {{"rifts"}, "Oculus Rift S"},
        {{"rift"}, "Oculus Rift"},
        {{"steamframe"}, "Steam Frame"},
        {{"framehmd"}, "Steam Frame"},
        {{"valveindex"}, "Valve Index"},
        {{"indexhmd"}, "Valve Index"},
        {{"pico4ultra"}, "PICO 4 Ultra"},
        {{"pico", "neo3"}, "PICO Neo 3"},
        {{"pico", "4"}, "PICO 4"},
        {{"pico"}, "PICO"},
        {{"vivepro2"}, "HTC Vive Pro 2"},
        {{"vivepro"}, "HTC Vive Pro"},
        {{"vivecosmos"}, "HTC Vive Cosmos"},
        {{"focusvision"}, "HTC Vive Focus Vision"},
        {{"focus3"}, "HTC Vive Focus 3"},
        {{"xrelite"}, "HTC Vive XR Elite"},
        {{"viveelite"}, "HTC Vive XR Elite"},
        {{"vive"}, "HTC Vive"},
        {{"beyond2"}, "Bigscreen Beyond 2"},
        {{"beyond"}, "Bigscreen Beyond"},
        {{"playstationvr2"}, "PlayStation VR2"},
        {{"psvr2"}, "PlayStation VR2"},
        {{"galaxyxr"}, "Samsung Galaxy XR"},
        {{"reverb", "g2"}, "HP Reverb G2"},
        {{"reverb"}, "HP Reverb"},
        {{"samsungwindows"}, "Samsung Odyssey"},
        {{"lenovoexplorer"}, "Lenovo Explorer"},
        {{"dellvisor"}, "Dell Visor"},
};

std::string_view find(std::string_view text)
{
	const auto name = simple(text);
	if (name == "index")
		return "Valve Index";
	for (const auto & [words, res]: headsets)
	{
		if (name.contains(words[0]) and name.contains(words[1]))
			return res;
	}
	return {};
}

std::string_view find(const device_info & headset)
{
	if (const auto res = find(headset.model); not res.empty())
		return res;
	return find(headset.type);
}

bool by_steam_link(const device_info & headset)
{
	return simple(headset.system).contains("vrlink");
}
}

std::string headset_name(const device_info & headset, headset_choice choice)
{
	const auto found = find(headset);
	if (is_unsure_headset(headset) or found.starts_with("Meta Quest 3"))
	{
		if (choice == headset_choice::quest_3)
			return "Meta Quest 3";
		if (choice == headset_choice::quest_3s)
			return "Meta Quest 3S";
		if (found == quest_3_or_3s and by_steam_link(headset))
			return "Meta Quest 3";
	}
	if (not found.empty())
		return std::string(found);

	const auto maker = simple(headset.manufacturer);
	if (headset.model.empty() or maker.empty() or maker == "windowsmr" or simple(headset.model).contains(maker))
		return headset.model.empty() ? headset.manufacturer : headset.model;
	return headset.manufacturer + " " + headset.model;
}

bool is_known_headset(const device_info & headset)
{
	const auto name = simple(headset.manufacturer + headset.model);
	return not find(headset).empty() or name.contains("pimax") or name.contains("varjo") or simple(headset.type) == "holographichmd" or name.contains("windowsmr");
}

bool is_unsure_headset(const device_info & headset)
{
	return (find(headset) == quest_3_or_3s and not by_steam_link(headset)) or simple(headset.model).contains("miramar");
}

std::string controller_name(const device_info & controller)
{
	constexpr std::pair<std::string_view, std::string_view> types[] = {
	        {"oculus_touch", "Touch"},
	        {"knuckles", "Index"},
	        {"vive_controller", "Vive"},
	        {"vive_cosmos_controller", "Vive Cosmos"},
	        {"pico_controller", "PICO"},
	        {"frame_controller", "Steam Frame"},
	        {"hpmotioncontroller", "HP Reverb G2"},
	        {"holographic_controller", "Windows Mixed Reality"},
	        {"playstation_vr2_sense", "PlayStation VR2 Sense"},
	};
	for (const auto & [type, name]: types)
	{
		if (controller.type == type)
			return std::string(name);
	}
	return controller.model.empty() ? controller.type : controller.model;
}

std::string headset_picture(std::string_view text)
{
	const auto name = simple(text);
	if (name.contains("quest3s"))
		return "quest-3s";
	if (name.contains("quest3"))
		return "quest-3";
	if (name.contains("quest2"))
		return "quest-2";
	return "headset";
}
}
