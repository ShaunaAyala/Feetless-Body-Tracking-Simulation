#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace shauna::fbt::simulation
{
class presence
{
public:
	struct card
	{
		std::string title, details, state;
		struct button
		{
			std::string label, url;
			bool operator==(const button &) const = default;
		} first, second;
		std::string picture;
		bool operator==(const card &) const = default;
	};
	struct times
	{
		std::chrono::milliseconds retry{15'000};
		std::chrono::milliseconds between{5'000};
		std::chrono::milliseconds look{1'000};
	};

	explicit presence(std::string application, times);
	explicit presence(std::string application) :
	        presence(std::move(application), times{}) {}
	~presence();

	void show(std::optional<card>);

private:
	const std::string application;
	const times wait;
	const int64_t start;

	std::mutex mutex;
	std::condition_variable_any wake;
	std::optional<card> wanted;
	bool changed = false;

	std::jthread thread;

	void run(std::stop_token);
	std::string activity(const std::optional<card> &, int number) const;
};
}
