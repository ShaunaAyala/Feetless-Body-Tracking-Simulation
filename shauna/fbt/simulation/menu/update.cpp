#include "shauna/fbt/simulation/menu/update.h"

#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"
#include "shauna/fbt/simulation/menu/window.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

using nlohmann::json;

namespace shauna::fbt::simulation::menu
{
namespace
{
std::optional<std::array<int, 3>> numbers(std::string_view version)
{
	std::array<int, 3> res{};
	size_t at = 0;
	for (int i = 0; i < 3; ++i)
	{
		size_t end = at;
		while (end < version.size() and end - at < 6 and version[end] >= '0' and version[end] <= '9')
			res[size_t(i)] = res[size_t(i)] * 10 + (version[end++] - '0');
		if (end == at or (i < 2 ? end >= version.size() or version[end] != '.' : end != version.size()))
			return std::nullopt;
		at = end + 1;
	}
	return res;
}
}

bool is_newer(std::string_view version, std::string_view than)
{
	const auto a = numbers(version), b = numbers(than);
	return a and b and *a > *b;
}

std::optional<release> newest_release(const std::string & text, std::string_view own_version)
{
	const auto list = json::parse(text, nullptr, false);
	std::optional<release> res;
	if (not list.is_array())
		return res;
	auto string = [](const json & from, const char * key) {
		const auto it = from.find(key);
		return it != from.end() and it->is_string() ? it->get<std::string>() : std::string();
	};
	for (const auto & i: list)
	{
		if (not i.is_object() or i.value("draft", json(false)) == json(true))
			continue;
		release one;
		one.version = string(i, "tag_name");
		if (one.version.starts_with("v"))
			one.version.erase(0, 1);
		if (not is_newer(one.version, res ? std::string_view(res->version) : own_version))
			continue;
		if (const auto files = i.find("assets"); files != i.end() and files->is_array())
		{
			for (const auto & file: *files)
			{
				if (not file.is_object() or string(file, "name") != setup_name)
					continue;
				const auto url = string(file, "browser_download_url"), digest = string(file, "digest");
				const auto size = file.find("size");
				if (not url.starts_with(std::string(releases_page) + "/download/") or not digest.starts_with("sha256:") or digest.size() != 71 or size == file.end() or not size->is_number_unsigned())
					continue;
				one.url = url;
				one.digest = digest.substr(7);
				one.size = size->get<uint64_t>();
			}
		}
		res = one;
	}
	return res;
}

std::string sha256(std::string_view content)
{
	static constexpr std::array<uint32_t, 64> k{
	        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
	std::array<uint32_t, 8> h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
	auto block = [&](const unsigned char * p) {
		std::array<uint32_t, 64> w;
		for (size_t i = 0; i < 16; ++i)
			w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
		for (size_t i = 16; i < 64; ++i)
			w[i] = w[i - 16] + w[i - 7] + (std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ w[i - 15] >> 3) + (std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ w[i - 2] >> 10);
		auto s = h;
		for (size_t i = 0; i < 64; ++i)
		{
			const uint32_t a = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
			const uint32_t b = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
			s = {a + b, s[0], s[1], s[2], s[3] + a, s[4], s[5], s[6]};
		}
		for (size_t i = 0; i < 8; ++i)
			h[i] += s[i];
	};
	const auto * data = reinterpret_cast<const unsigned char *>(content.data());
	size_t at = 0;
	for (; at + 64 <= content.size(); at += 64)
		block(data + at);
	std::array<unsigned char, 128> last{};
	const size_t rest = content.size() - at, size = rest < 56 ? 64 : 128;
	std::copy_n(data + at, rest, last.begin());
	last[rest] = 0x80;
	for (size_t i = 0; i < 8; ++i)
		last[size - 1 - i] = static_cast<unsigned char>(uint64_t(content.size()) * 8 >> (8 * i));
	for (size_t i = 0; i < size; i += 64)
		block(last.data() + i);
	std::string res;
	for (uint32_t i: h)
		for (int bit = 28; bit >= 0; bit -= 4)
			res += "0123456789abcdef"[i >> bit & 15];
	return res;
}

#ifdef _WIN32
std::string download(std::string_view url, uint64_t limit, const std::function<bool(float)> & progress)
{
	auto fail = [] { throw std::runtime_error("Internet (" + std::to_string(GetLastError()) + ")"); };
	struct closer
	{
		void operator()(void * h) const
		{
			WinHttpCloseHandle(h);
		}
	};
	using handle = std::unique_ptr<void, closer>;

	const std::wstring wide(url.begin(), url.end());
	URL_COMPONENTS parts{};
	parts.dwStructSize = sizeof(parts);
	parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
	if (not WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) or parts.nScheme != INTERNET_SCHEME_HTTPS)
		throw std::runtime_error("https");
	const std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath, parts.dwUrlPathLength + parts.dwExtraInfoLength);

	const handle session(WinHttpOpen(L"FBT-Simulation", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
	if (not session)
		fail();
	WinHttpSetTimeouts(session.get(), 10000, 10000, 20000, 20000);
	const handle server(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
	if (not server)
		fail();
	const handle request(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
	if (not request or not WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) or not WinHttpReceiveResponse(request.get(), nullptr))
		fail();
	DWORD status = 0, length = sizeof(status);
	WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX);
	if (status != 200)
		throw std::runtime_error("HTTP " + std::to_string(status));

	std::string res;
	std::array<char, 65536> buffer;
	while (true)
	{
		DWORD got = 0;
		if (not WinHttpReadData(request.get(), buffer.data(), DWORD(buffer.size()), &got))
			fail();
		if (got == 0)
			break;
		res.append(buffer.data(), got);
		if (res.size() > limit)
			throw std::runtime_error("size");
		if (not progress(float(res.size()) / float(limit)))
			throw std::runtime_error("stopped");
	}
	return res;
}
#else
std::string download(std::string_view url, uint64_t limit, const std::function<bool(float)> & progress)
{
	if (not url.starts_with("https://") or url.find_first_of("'\"\\ $`\n") != std::string_view::npos)
		throw std::runtime_error("https");
	const std::unique_ptr<std::FILE, int (*)(std::FILE *)> program(popen(("curl -fsSL --proto '=https' --max-time 60 -A FBT-Simulation '" + std::string(url) + "' 2>/dev/null").c_str(), "r"), pclose);
	if (not program)
		throw std::runtime_error("curl");
	std::string res;
	std::array<char, 65536> buffer;
	while (const size_t got = std::fread(buffer.data(), 1, buffer.size(), program.get()))
	{
		res.append(buffer.data(), got);
		if (res.size() > limit or not progress(float(res.size()) / float(limit)))
			throw std::runtime_error("size");
	}
	if (res.empty())
		throw std::runtime_error("curl");
	return res;
}
#endif

void updater::look()
{
	thread = std::jthread([this](std::stop_token stop) {
		try
		{
			const auto next = newest_release(download(releases_list, 4 << 20, [&](float) { return not stop.stop_requested(); }), SHAUNA_FBT_SIMULATION_VERSION);
			if (not next)
				return;
			std::lock_guard lock(mutex);
			found = next;
			now = {.step = update_state::available, .version = next->version, .part = 0, .reason = {}};
		}
		catch (const std::exception &)
		{
		}
	});
}

void updater::start()
{
	release chosen;
	{
		std::lock_guard lock(mutex);
		if (not found or now.step == update_state::downloading)
			return;
		chosen = *found;
	}
#ifdef _WIN32
	if (not chosen.url.empty())
	{
		{
			std::lock_guard lock(mutex);
			now.step = update_state::downloading;
			now.part = 0;
		}
		thread = std::jthread([this, chosen](std::stop_token stop) {
			try
			{
				const auto content = download(chosen.url, chosen.size, [&](float part) {
					std::lock_guard lock(mutex);
					now.part = part;
					return not stop.stop_requested();
				});
				if (content.size() != chosen.size or sha256(content) != chosen.digest)
					throw std::runtime_error(text("menu.update.changed"));
				const auto path = platform::data_directory() / "update" / setup_name;
				if (not platform::replace_file(path, content, true) or not window::open_program(path, "--update"))
					throw std::runtime_error(platform::to_show(path));
				finished = true;
			}
			catch (const std::exception & e)
			{
				std::lock_guard lock(mutex);
				now.step = update_state::failed;
				now.reason = e.what();
			}
		});
		return;
	}
#endif
	window::open_page(std::string(releases_page));
}
}
