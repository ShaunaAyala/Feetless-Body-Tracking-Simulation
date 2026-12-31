#pragma once

#include "shauna/fbt/simulation/core/body_solver.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace shauna::fbt::simulation
{
class movement_recorder
{
	struct closer
	{
		void operator()(std::FILE * f) const
		{
			std::fclose(f);
		}
	};
	std::unique_ptr<std::FILE, closer> file;
	int64_t start = 0;
	int64_t last = 0;

	void write(const body_solver::pose * p)
	{
		if (p)
			std::fprintf(file.get(), " %.4f %.4f %.4f %.4f %.4f %.4f %.4f", p->position.x(), p->position.y(), p->position.z(), p->orientation.x(), p->orientation.y(), p->orientation.z(), p->orientation.w());
		else
			std::fputs(" - - - - - - -", file.get());
	}

public:
	static constexpr int64_t longest = 10 * 60 * int64_t(1'000'000'000);
	static constexpr int64_t shortest = 9'000'000;
	static constexpr size_t kept_files = 5;

	bool active() const
	{
		return bool(file);
	}

	int seconds() const
	{
		return file ? int((last - start) / 1'000'000'000) : 0;
	}

	std::filesystem::path begin(const std::filesystem::path & directory, const std::string & settings)
	{
		end();
		std::error_code ec;
		std::filesystem::create_directories(directory, ec);

		std::vector<std::filesystem::path> old;
		for (auto it = std::filesystem::directory_iterator(directory, ec); not ec and it != std::filesystem::directory_iterator(); it.increment(ec))
		{
			const auto name = it->path().filename().string();
			if (name.starts_with("movimientos_") and name.ends_with(".txt"))
				old.push_back(it->path());
		}
		std::ranges::sort(old);
		for (size_t i = 0; i + kept_files <= old.size(); ++i)
			std::filesystem::remove(old[i], ec);

		char name[64];
		const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
		const std::tm local = platform::local_time(now);
		std::strftime(name, sizeof(name), "movimientos_%Y-%m-%dT%H-%M-%S.txt", &local);
		const auto path = directory / name;
		file.reset(platform::open_to_write(path));
		if (not file)
			return {};
		start = last = 0;
		std::fprintf(file.get(), "# 1 %s\n# time posture | head, left hand, right hand: x y z qx qy qz qw | feet: start and current | hip, knees, feet, chest, elbows\n", settings.c_str());
		return path;
	}

	void end()
	{
		file.reset();
	}

	bool add(const body_solver::input & in, const body_solver::result & out)
	{
		if (not file)
			return true;
		if (start == 0)
			start = in.time;
		else if (in.time - last < shortest and in.time > last - 1'000'000'000)
			return true;
		last = in.time;
		std::fprintf(file.get(), "%.4f %d", (in.time - start) * 1e-9, int(out.posture));
		write(&in.head);
		for (const auto & hand: in.hands)
			write(hand ? &*hand : nullptr);
		for (const auto & foot: in.feet)
		{
			write(foot ? &foot->start : nullptr);
			write(foot ? &foot->current : nullptr);
		}
		for (const auto & joint: out.joints)
			write(&joint);
		std::fputc('\n', file.get());
		if (last - start < longest and not std::ferror(file.get()))
			return true;
		end();
		return false;
	}
};
}
