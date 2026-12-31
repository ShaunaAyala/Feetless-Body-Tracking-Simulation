#include "shauna/fbt/simulation/core/custom_pose.h"

#include "shauna/fbt/simulation/core/platform.h"
#include "shauna/fbt/simulation/core/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace
{
using shauna::fbt::simulation::body_pose;
using shauna::fbt::simulation::body_posture;
using shauna::fbt::simulation::custom_pose;
using Eigen::Vector3f;

constexpr std::array postures{body_posture::chair, body_posture::floor, body_posture::lying_back, body_posture::lying_front, body_posture::lying_side, body_posture::all_fours};
constexpr std::array motions{std::pair{"none", body_pose::motion::none}, std::pair{"swing", body_pose::motion::swing}, std::pair{"kick", body_pose::motion::kick}};

constexpr float shortest = 0.1, longest = 20;
constexpr size_t max_title = 96, max_author = 64;

[[noreturn]] void wrong(std::string_view key)
{
	throw std::runtime_error(shauna::fbt::simulation::text(key));
}

std::string shorten(std::string text, size_t size)
{
	if (text.size() <= size)
		return text;
	while (size > 0 and (static_cast<unsigned char>(text[size]) & 0xC0) == 0x80)
		--size;
	text.resize(size);
	return text;
}

std::string clean(std::string text, size_t size)
{
	std::erase_if(text, [](unsigned char c) { return c < 32 or c == 127; });
	const auto begin = text.find_first_not_of(' ');
	if (begin == std::string::npos)
		return {};
	text = shorten(text.substr(begin), size);
	text.erase(text.find_last_not_of(' ') + 1);
	return text;
}

void check(const Vector3f & v)
{
	if (not v.allFinite() or v.cwiseAbs().maxCoeff() > 3)
		wrong("pose.not_possible");
}

custom_pose finish(custom_pose pose)
{
	pose.title = clean(pose.title, max_title);
	pose.author = clean(pose.author, max_author);
	if (pose.title.empty())
		pose.title = "FBT";
	if (pose.frames.empty() or pose.frames.size() > custom_pose::max_frames)
		wrong("pose.not_pose");
	const bool with_height = pose.posture == body_posture::floor and std::ranges::any_of(pose.frames, [](const auto & i) { return i.pose.hip_height > 0; });
	for (auto & [duration, frame]: pose.frames)
	{
		duration = pose.frames.size() == 1 ? 0 : std::clamp(duration, shortest, longest);
		if (not std::isfinite(duration) or not std::isfinite(frame.hip_pitch) or not std::isfinite(frame.hip_height))
			wrong("pose.not_possible");
		frame.hip_pitch = std::clamp(frame.hip_pitch, -1.f, 1.f);
		if (pose.posture == body_posture::all_fours)
			frame.hip_height = std::clamp(frame.hip_height, 0.13f, 0.34f);
		else if (with_height)
			frame.hip_height = frame.hip_height > 0 ? std::clamp(frame.hip_height, 0.05f, 0.25f) : 0.066f;
		else
			frame.hip_height = 0;
		for (auto & foot: frame.feet)
		{
			check(foot.position);
			check(*foot.knee);
			if (not foot.orientation.coeffs().allFinite() or foot.orientation.norm() < 0.5f)
				wrong("pose.not_possible");
			foot.orientation.normalize();
		}
		frame.title = pose.title;
		if (pose.frames.size() > 1)
			frame.idle = body_pose::motion::none;
	}
	return pose;
}

template <int N>
Eigen::Vector<float, N> numbers(const nlohmann::json & json, const char * key)
{
	const auto & list = json.at(key);
	if (not list.is_array() or list.size() != N)
		wrong("pose.not_pose");
	Eigen::Vector<float, N> res;
	for (int i = 0; i < N; ++i)
		res[i] = list[i].get<float>();
	return res;
}

body_pose read_frame(const nlohmann::json & json)
{
	body_pose res;
	res.hip_pitch = json.value("cadera", 0.f);
	res.hip_height = json.value("altura_cadera", 0.f);
	const auto & feet = json.at("pies");
	if (not feet.is_array() or feet.size() != 2)
		wrong("pose.not_pose");
	for (int side = 0; side < 2; ++side)
	{
		const Eigen::Vector4f q = numbers<4>(feet[side], "rotacion");
		res.feet[side] = {
		        .position = numbers<3>(feet[side], "posicion"),
		        .orientation = Eigen::Quaternionf(q[3], q[0], q[1], q[2]),
		        .knee = numbers<3>(feet[side], "rodilla"),
		};
	}
	return res;
}

constexpr float unit = 8000, angle_unit = 10000, turn_unit = 32767;
constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

uint16_t checksum(const std::vector<uint8_t> & data, size_t size)
{
	uint16_t crc = 0xFFFF;
	for (size_t i = 0; i < size; ++i)
	{
		crc ^= data[i] << 8;
		for (int bit = 0; bit < 8; ++bit)
			crc = crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1;
	}
	return crc;
}

struct reader
{
	const std::vector<uint8_t> & data;
	size_t end;
	size_t position = 0;

	uint8_t byte()
	{
		if (position >= end)
			wrong("pose.broken_code");
		return data[position++];
	}
	int number()
	{
		const int low = byte();
		return low | byte() << 8;
	}
	float real(float scale)
	{
		return static_cast<int16_t>(number()) / scale;
	}
	Vector3f vector(float scale)
	{
		const float x = real(scale), y = real(scale), z = real(scale);
		return {x, y, z};
	}
	std::string string()
	{
		std::string res(byte(), 0);
		for (auto & c: res)
			c = static_cast<char>(byte());
		return res;
	}
};

struct writer
{
	std::vector<uint8_t> data;

	void number(int value)
	{
		data.push_back(value & 0xFF);
		data.push_back(value >> 8 & 0xFF);
	}
	void real(float value, float scale)
	{
		number(static_cast<int>(std::lround(std::clamp(value * scale, -32767.f, 32767.f))));
	}
	void vector(const Vector3f & v, float scale)
	{
		for (float i: v)
			real(i, scale);
	}
	void string(const std::string & text)
	{
		data.push_back(text.size());
		data.insert(data.end(), text.begin(), text.end());
	}
};
}

namespace shauna::fbt::simulation
{
float custom_pose::duration() const
{
	float res = 0;
	for (const auto & i: frames)
		res += i.duration;
	return res;
}

body_pose custom_pose::at(float seconds) const
{
	const int count = frames.size();
	const float total = duration();
	if (count == 1 or total <= 0)
		return frames[0].pose;

	float t = std::fmod(std::max(seconds, 0.f), total);
	int i = 0;
	while (i + 1 < count and t >= frames[i].duration)
		t -= frames[i++].duration;
	auto get = [&](int n) -> const frame & { return frames[(n + count) % count]; };
	const auto &before = get(i - 1), &from = get(i), &to = get(i + 1), &after = get(i + 2);
	const float length = from.duration, x = std::clamp(t / length, 0.f, 1.f), x2 = x * x, x3 = x2 * x;

	auto curve = [&](auto && value) {
		const auto a = value(before.pose), b = value(from.pose), c = value(to.pose), d = value(after.pose);
		const auto leaving = ((c - a) * (length / (before.duration + length))).eval();
		const auto arriving = ((d - b) * (length / (length + to.duration))).eval();
		return (b * (2 * x3 - 3 * x2 + 1) + leaving * (x3 - 2 * x2 + x) + c * (3 * x2 - 2 * x3) + arriving * (x3 - x2)).eval();
	};

	body_pose res = from.pose;
	const Eigen::Vector2f hip = curve([](const body_pose & p) { return Eigen::Vector2f(p.hip_pitch, p.hip_height); });
	res.hip_pitch = hip.x();
	res.hip_height = hip.y();
	for (int side = 0; side < 2; ++side)
	{
		auto & foot = res.feet[side];
		foot.position = curve([&](const body_pose & p) { return p.feet[side].position; });
		foot.knee = curve([&](const body_pose & p) { return *p.feet[side].knee; });
		const Eigen::Vector4f reference = from.pose.feet[side].orientation.coeffs();
		const Eigen::Vector4f turn = curve([&](const body_pose & p) -> Eigen::Vector4f {
			const Eigen::Vector4f q = p.feet[side].orientation.coeffs();
			return q.dot(reference) < 0 ? Eigen::Vector4f(-q) : q;
		});
		if (turn.norm() > 1e-3f)
			foot.orientation.coeffs() = turn.normalized();
	}
	return res;
}

custom_pose custom_pose::from_json(std::string_view text)
{
	custom_pose res;
	try
	{
		if (text.starts_with("\xEF\xBB\xBF"))
			text.remove_prefix(3);
		const auto json = nlohmann::json::parse(text);
		res.title = json.at("titulo").get<std::string>();
		res.author = json.value("autor", std::string{});
		const auto posture = magic_enum::enum_cast<body_posture>(json.at("postura").get<std::string>());
		if (not posture or std::ranges::find(postures, *posture) == postures.end())
			wrong("pose.not_pose");
		res.posture = *posture;

		if (const auto frames = json.find("fotogramas"); frames != json.end() and frames->is_array() and not frames->empty())
		{
			if (frames->size() > max_frames)
				wrong("pose.too_long");
			for (const auto & i: *frames)
				res.frames.push_back({i.value("duracion", 0.f), read_frame(i)});
		}
		else
			res.frames.push_back({0, read_frame(json)});

		const auto motion = json.value("movimiento", std::string("none"));
		for (const auto & [name, value]: motions)
		{
			if (motion == name)
				res.frames[0].pose.idle = value;
		}
	}
	catch (const nlohmann::json::exception &)
	{
		wrong("pose.not_pose");
	}
	return finish(std::move(res));
}

custom_pose custom_pose::from_code(std::string_view text)
{
	const auto start = text.find(prefix);
	if (start == std::string_view::npos)
		wrong("pose.not_pose");
	std::vector<uint8_t> data;
	uint32_t bits = 0;
	int count = 0;
	for (char c: text.substr(start + prefix.size()))
	{
		const auto digit = digits.find(c);
		if (digit == std::string_view::npos)
			break;
		bits = bits << 6 | uint32_t(digit);
		count += 6;
		if (count >= 8)
		{
			count -= 8;
			data.push_back(bits >> count & 0xFF);
		}
	}
	if (data.size() < 4 or checksum(data, data.size() - 2) != (data[data.size() - 2] | data[data.size() - 1] << 8))
		wrong("pose.broken_code");

	reader in{data, data.size() - 2};
	custom_pose res;
	if (in.byte() != 1)
		wrong("pose.new_version");
	const int kind = in.byte();
	if ((kind & 15) >= int(postures.size()) or kind >> 4 >= int(motions.size()))
		wrong("pose.new_version");
	res.posture = postures[kind & 15];
	const int frames = in.byte();
	res.title = in.string();
	res.author = in.string();
	for (int i = 0; i < frames; ++i)
	{
		frame f;
		f.duration = in.number() / 100.f;
		f.pose.hip_pitch = in.real(angle_unit);
		f.pose.hip_height = in.real(angle_unit);
		for (auto & foot: f.pose.feet)
		{
			foot.position = in.vector(unit);
			const Vector3f q = in.vector(turn_unit);
			foot.orientation = Eigen::Quaternionf(std::sqrt(std::max(0.f, 1 - q.squaredNorm())), q.x(), q.y(), q.z());
			foot.knee = in.vector(unit);
		}
		f.pose.idle = motions[kind >> 4].second;
		res.frames.push_back(std::move(f));
	}
	if (in.position != in.end)
		wrong("pose.broken_code");
	return finish(std::move(res));
}

std::string custom_pose::code() const
{
	writer out;
	int motion = 0;
	while (motions[motion].second != frames[0].pose.idle)
		++motion;
	out.data = {1, uint8_t(std::ranges::find(postures, posture) - postures.begin() + (motion << 4)), uint8_t(frames.size())};
	out.string(shorten(title, max_title));
	out.string(shorten(author, max_author));
	for (const auto & [duration, pose]: frames)
	{
		out.number(std::lround(duration * 100));
		out.real(pose.hip_pitch, angle_unit);
		out.real(pose.hip_height, angle_unit);
		for (const auto & foot: pose.feet)
		{
			out.vector(foot.position, unit);
			const float sign = foot.orientation.w() < 0 ? -1 : 1;
			out.vector(foot.orientation.vec() * sign, turn_unit);
			out.vector(foot.knee.value_or(Vector3f::Zero()), unit);
		}
	}
	out.number(checksum(out.data, out.data.size()));

	std::string res(prefix);
	uint32_t bits = 0;
	int count = 0;
	for (uint8_t i: out.data)
	{
		bits = bits << 8 | i;
		for (count += 8; count >= 6; count -= 6)
			res += digits[bits >> (count - 6) & 63];
	}
	if (count > 0)
		res += digits[bits << (6 - count) & 63];
	return res;
}

std::vector<custom_pose> custom_pose::read(std::string_view text)
{
	std::vector<custom_pose> res;
	if (not has_code(text))
		return {from_json(text)};
	std::vector<std::string> known;
	for (size_t i = text.find(prefix); i != std::string_view::npos; i = text.find(prefix, i + prefix.size()))
	{
		auto pose = from_code(text.substr(i));
		if (auto code = pose.code(); std::ranges::find(known, code) == known.end())
		{
			known.push_back(std::move(code));
			res.push_back(std::move(pose));
		}
	}
	return res;
}

namespace
{
std::string file_name(const std::string & title)
{
	std::string res;
	for (unsigned char c: title)
	{
		if (std::isalnum(c) and c < 128)
			res += char(std::tolower(c));
		else if (not res.empty() and res.back() != '-')
			res += '-';
	}
	while (not res.empty() and res.back() == '-')
		res.pop_back();
	return "pose-" + (res.empty() ? "1" : res.substr(0, 40));
}
}

std::vector<custom_pose> custom_pose::save(std::string_view content, const std::filesystem::path & directory)
{
	auto found = read(content);
	std::error_code ec;
	std::filesystem::create_directories(directory, ec);
	const auto first = content.find_first_not_of(" \t\r\n");
	const std::string extension = first != std::string_view::npos and (content[first] == '{' or content[first] == '[') ? ".json" : ".txt";
	const auto name = file_name(found.at(0).title);
	for (int i = 1; i < 1000; ++i)
	{
		const auto path = directory / (name + (i > 1 ? "-" + std::to_string(i) : "") + extension);
		if (std::filesystem::exists(path, ec))
		{
			std::ifstream file(path, std::ios::binary);
			if (std::string{std::istreambuf_iterator<char>(file), {}} != content)
				continue;
		}
		else if (not platform::replace_file(path, content, false))
			throw std::runtime_error(format_text("settings.unwritable", platform::to_show(path)));
		return found;
	}
	throw std::runtime_error(name);
}
}
