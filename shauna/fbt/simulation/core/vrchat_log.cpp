#include "shauna/fbt/simulation/core/vrchat_log.h"
#include "shauna/fbt/simulation/core/log.h"
#include "shauna/fbt/simulation/core/platform.h"

#include <array>
#include <condition_variable>
#include <mutex>
#include <utility>

namespace shauna::fbt::simulation
{
void vrchat_calibration::read(std::string_view line, clock::time_point now)
{
	if (not line.contains("[IK Debug Log]"))
		return;

	if (line.contains("Preparing for calibration"))
	{
		end = now + timeout;
		calibrated = false;
	}
	else if (line.contains("Calibrating trackers") and end)
	{
		end = now + end_delay;
		wrong_feet.clear();
		calibrated = true;
	}
	else if (line.contains("Avatar calibration for tracker: shauna_fbt_simulation_") and not line.contains("_foot as") and
	         (line.contains(" as 11 (primary)") or line.contains(" as 12 (primary)")))
	{
		constexpr std::string_view prefix = "tracker: ";
		line.remove_prefix(line.find(prefix) + prefix.size());
		if (not wrong_feet.empty())
			wrong_feet += ", ";
		wrong_feet += line.substr(0, line.find(' '));
	}
}

bool vrchat_calibration::active(clock::time_point now)
{
	if (end and now >= *end)
		end.reset();
	return end.has_value();
}

std::optional<std::string> vrchat_calibration::take_wrong_feet()
{
	if (wrong_feet.empty())
		return std::nullopt;
	return std::exchange(wrong_feet, {});
}

void log_follower::open(const std::filesystem::path & new_path, bool from_end)
{
	path = new_path;
	partial.clear();
	file = std::ifstream(path, std::ios::binary);
	if (from_end)
		file.seekg(0, std::ios::end);
}

void log_follower::read(const std::function<void(std::string_view)> & line)
{
	if (not file.is_open())
		return;

	std::array<char, 16384> buffer;
	while (true)
	{
		file.clear();
		file.seekg(0, std::ios::cur);
		file.read(buffer.data(), buffer.size());
		const auto size = file.gcount();
		if (size <= 0)
			return;
		partial.append(buffer.data(), size);

		size_t begin = 0;
		for (size_t pos; (pos = partial.find('\n', begin)) != std::string::npos; begin = pos + 1)
			line(std::string_view(partial).substr(begin, pos - begin));
		partial.erase(0, begin);
		if (partial.size() > 1'000'000)
			partial.clear();
	}
}

std::filesystem::path vrchat_log::find()
{
	std::filesystem::path newest;
	for (const auto & dir: platform::vrchat_log_directories())
	{
		std::error_code ec;
		for (std::filesystem::directory_iterator it(dir, ec), end; not ec and it != end; it.increment(ec))
		{
			const auto name = it->path().filename().string();
			if (name.starts_with("output_log_") and name.ends_with(".txt") and name > newest.filename().string())
				newest = it->path();
		}
		if (not newest.empty())
			break;
	}
	return newest;
}

vrchat_log::vrchat_log(std::function<void(event)> callback) :
        callback(std::move(callback)),
        thread([this](std::stop_token stop) { run(stop); })
{
}

void vrchat_log::run(std::stop_token stop)
{
	using namespace std::chrono_literals;
	std::mutex mutex;
	std::condition_variable_any cv;
	vrchat_calibration calibration;
	log_follower log;
	auto next_search = vrchat_calibration::clock::now();
	bool first = true;
	std::string last_warning;

	while (not stop.stop_requested())
	{
		try
		{
			const auto now = vrchat_calibration::clock::now();
			if (now >= next_search)
			{
				next_search = now + 3s;
				if (auto path = find(); not path.empty() and path != log.current())
					log.open(path, first);
				first = false;
			}

			log.read([&](std::string_view line) { calibration.read(line, now); });

			if (const bool active = calibration.active(now); active != calibrating_)
			{
				calibrating_ = active;
				last_warning.clear();
				log_info(active ? "vrchat.started" : "vrchat.finished");
				callback(active ? event::started : event::finished);
			}
			if (calibration.take_calibrated())
			{
				log_info("vrchat.calibrated");
				callback(event::calibrated);
			}
			if (auto trackers = calibration.take_wrong_feet(); trackers and *trackers != last_warning)
			{
				log_warning("vrchat.wrong_feet", *trackers);
				last_warning = *trackers;
			}
		}
		catch (const std::exception & e)
		{
			log_warning("vrchat.unreadable", std::string(e.what()));
			next_search = vrchat_calibration::clock::now() + 30s;
		}

		std::unique_lock lock(mutex);
		cv.wait_for(lock, stop, calibrating_ ? 30ms : 100ms, [] { return false; });
	}
}

}
