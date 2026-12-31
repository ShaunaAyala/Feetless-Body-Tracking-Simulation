#include "shauna/fbt/simulation/core/text.h"

#include "shauna/fbt/simulation/core/platform.h"

#include <atomic>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <utility>

namespace shauna::fbt::simulation
{
extern const std::pair<const char *, const unsigned char *> embedded_locales[];
extern const int embedded_locales_count;
}

namespace
{
using catalog = std::map<std::string, std::string, std::less<>>;
using catalogs = std::map<std::string, catalog, std::less<>>;

const catalogs & all()
{
	static const catalogs res = [] {
		catalogs res;
		for (int i = 0; i < shauna::fbt::simulation::embedded_locales_count; ++i)
		{
			const auto & [code, json] = shauna::fbt::simulation::embedded_locales[i];
			res[code] = nlohmann::json::parse(json).get<catalog>();
		}
		return res;
	}();
	return res;
}

const catalogs::value_type & find(std::string_view code)
{
	auto it = all().find(code);
	if (it == all().end())
		it = all().find(code.substr(0, code.find_first_of("_-.@")));
	return it == all().end() ? *all().find("en") : *it;
}

std::atomic<const catalogs::value_type *> chosen = nullptr;

const catalogs::value_type & current()
{
	const auto * res = chosen.load();
	return res ? *res : *all().find("en");
}
}

namespace shauna::fbt::simulation
{
void set_language(std::string_view code)
{
	chosen = &(code == "auto" ? find(platform::system_language()) : find(code));
}

std::string_view language()
{
	return current().first;
}

std::vector<std::string_view> languages()
{
	std::vector<std::string_view> res;
	for (const auto & [code, _]: all())
		res.push_back(code);
	return res;
}

const std::string & text(std::string_view key, std::string_view language)
{
	const auto & [code, texts] = find(language);
	if (const auto it = texts.find(key); it != texts.end())
		return it->second;
	if (code != "en")
		return text(key, "en");
	static const std::string missing = "?";
	return missing;
}

const std::string & text(std::string_view key)
{
	return text(key, language());
}
}
