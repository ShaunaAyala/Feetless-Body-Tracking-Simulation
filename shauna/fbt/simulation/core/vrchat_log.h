#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace shauna::fbt::simulation
{
class vrchat_calibration
{
public:
	using clock = std::chrono::steady_clock;

	void read(std::string_view line, clock::time_point now);
	bool active(clock::time_point now);

	std::optional<std::string> take_wrong_feet();

	bool take_calibrated()
	{
		return std::exchange(calibrated, false);
	}

private:
	static constexpr std::chrono::seconds timeout{120};
	static constexpr std::chrono::milliseconds end_delay{700};

	std::optional<clock::time_point> end;
	std::string wrong_feet;
	bool calibrated = false;
};

class automatic_triggers
{
	using clock = std::chrono::steady_clock;
	using ms = std::chrono::milliseconds;
	static constexpr ms wait{1200};
	static constexpr ms pull{250};
	static constexpr ms period{1500};
	static constexpr int attempts = 3;

	std::atomic<clock::rep> start = 0;

public:
	void begin(clock::time_point now)
	{
		start = now.time_since_epoch().count();
	}
	void end()
	{
		start = 0;
	}

	std::optional<float> value(clock::time_point now) const
	{
		const auto begin = start.load();
		if (begin == 0)
			return std::nullopt;
		const auto elapsed = now - clock::time_point(clock::duration(begin));
		if (elapsed < wait)
			return 0;
		if (elapsed >= wait + attempts * period)
			return std::nullopt;
		return (elapsed - wait) % period < pull ? 1 : 0;
	}
};

class vrchat_log
{
public:
	enum class event
	{
		started,
		calibrated,
		finished,
	};

private:
	std::function<void(event)> callback;
	std::atomic<bool> calibrating_ = false;
	std::jthread thread;

	void run(std::stop_token);

public:
	explicit vrchat_log(std::function<void(event)> callback);

	bool calibrating() const
	{
		return calibrating_;
	}

	static std::filesystem::path find();
};

class log_follower
{
	std::filesystem::path path;
	std::ifstream file;
	std::string partial;

public:
	void open(const std::filesystem::path &, bool from_end);
	const std::filesystem::path & current() const
	{
		return path;
	}
	void read(const std::function<void(std::string_view)> & line);
};

}
