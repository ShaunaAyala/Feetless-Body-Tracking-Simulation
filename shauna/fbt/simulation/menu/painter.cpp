#include "shauna/fbt/simulation/menu/painter.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>

namespace shauna::fbt::simulation::menu
{
namespace
{
constexpr uint32_t pack(uint32_t r, uint32_t g, uint32_t b, uint32_t a)
{
	return r | g << 8 | b << 16 | a << 24;
}
constexpr uint32_t channel(uint32_t color, int i)
{
	return color >> (8 * i) & 255;
}
constexpr uint32_t times(uint32_t a, uint32_t b)
{
	const uint32_t t = a * b + 128;
	return (t + (t >> 8)) >> 8;
}
constexpr uint32_t multiplied(uint32_t color)
{
	const uint32_t a = color >> 24;
	return a == 255 ? color : pack(times(channel(color, 0), a), times(channel(color, 1), a), times(channel(color, 2), a), a);
}
constexpr uint32_t over(uint32_t top, uint32_t bottom)
{
	const uint32_t rest = 255 - (top >> 24);
	if (rest == 0)
		return top;
	return pack(channel(top, 0) + times(channel(bottom, 0), rest), channel(top, 1) + times(channel(bottom, 1), rest), channel(top, 2) + times(channel(bottom, 2), rest), (top >> 24) + times(bottom >> 24, rest));
}
constexpr uint32_t tinted(uint32_t color, uint32_t tint)
{
	const uint32_t a = tint >> 24;
	return pack(times(channel(color, 0), times(channel(tint, 0), a)), times(channel(color, 1), times(channel(tint, 1), a)), times(channel(color, 2), times(channel(tint, 2), a)), times(color >> 24, a));
}

uint32_t between(const picture::level & l, float x, float y)
{
	x = std::clamp(x - .5f, 0.f, float(l.width - 1));
	y = std::clamp(y - .5f, 0.f, float(l.height - 1));
	const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, l.width - 1), y1 = std::min(y0 + 1, l.height - 1);
	const uint32_t fx = uint32_t((x - x0) * 256), fy = uint32_t((y - y0) * 256);
	const uint32_t c[4]{l.pixels[y0 * l.width + x0], l.pixels[y0 * l.width + x1], l.pixels[y1 * l.width + x0], l.pixels[y1 * l.width + x1]};
	const uint32_t w[4]{(256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy};
	uint32_t res = 0;
	for (int i = 0; i < 4; ++i)
		res |= (channel(c[0], i) * w[0] + channel(c[1], i) * w[1] + channel(c[2], i) * w[2] + channel(c[3], i) * w[3] + 32768) >> 16 << (8 * i);
	return res;
}

uint32_t letter(const ImTextureData & l, float u, float v)
{
	const float x = std::clamp(u * float(l.Width) - .5f, 0.f, float(l.Width - 1)), y = std::clamp(v * float(l.Height) - .5f, 0.f, float(l.Height - 1));
	const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, l.Width - 1), y1 = std::min(y0 + 1, l.Height - 1);
	const float fx = x - float(x0), fy = y - float(y0);
	auto cover = [&](int px, int py) {
		const auto * from = l.Pixels + (px + py * l.Width) * l.BytesPerPixel;
		return float(l.BytesPerPixel == 1 ? *from : from[3]);
	};
	return uint32_t((cover(x0, y0) * (1 - fx) + cover(x1, y0) * fx) * (1 - fy) + (cover(x0, y1) * (1 - fx) + cover(x1, y1) * fx) * fy + .5f);
}
}

picture picture::decode(const std::string & png)
{
	level first;
	int channels = 0;
	std::unique_ptr<stbi_uc, void (*)(void *)> data(stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(png.data()), int(png.size()), &first.width, &first.height, &channels, 4), stbi_image_free);
	if (not data)
		throw std::runtime_error("png");
	first.pixels.resize(size_t(first.width) * first.height);
	for (size_t i = 0; i < first.pixels.size(); ++i)
		first.pixels[i] = multiplied(pack(data.get()[i * 4], data.get()[i * 4 + 1], data.get()[i * 4 + 2], data.get()[i * 4 + 3]));

	picture res;
	res.levels.push_back(std::move(first));
	while (std::min(res.levels.back().width, res.levels.back().height) > 8)
	{
		const auto & big = res.levels.back();
		level small{big.width / 2, big.height / 2, {}};
		small.pixels.resize(size_t(small.width) * small.height);
		for (int y = 0; y < small.height; ++y)
			for (int x = 0; x < small.width; ++x)
			{
				const uint32_t * p = &big.pixels[size_t(y) * 2 * big.width + x * 2];
				uint32_t color = 0;
				for (int i = 0; i < 4; ++i)
					color |= (channel(p[0], i) + channel(p[1], i) + channel(p[big.width], i) + channel(p[big.width + 1], i) + 2) / 4 << (8 * i);
				small.pixels[size_t(y) * small.width + x] = color;
			}
		res.levels.push_back(std::move(small));
	}
	return res;
}

struct painter::texture
{
	const ImTextureData * letters = nullptr;
	const picture * image = nullptr;
};

painter::painter(int width, int height, float scale, reader read) :
        width_(int(std::lround(width * scale))), height_(int(std::lround(height * scale))), scale_(scale), context(ImGui::CreateContext()), read(std::move(read))
{
	ImGui::SetCurrentContext(context);
	auto & io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.LogFilename = nullptr;
	io.DisplaySize = ImVec2(float(width_), float(height_));
	io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
	io.ConfigInputTrickleEventQueue = true;

	ImFontConfig config;
	config.FontDataOwnedByAtlas = false;
	regular = this->read("fonts/regular.ttf");
	bold = this->read("fonts/bold.ttf");
	if (not regular.empty() and not bold.empty())
	{
		regular_font = io.Fonts->AddFontFromMemoryTTF(regular.data(), int(regular.size()), 16, &config);
		bold_font = io.Fonts->AddFontFromMemoryTTF(bold.data(), int(bold.size()), 16, &config);
	}
	if (not regular_font or not bold_font)
	{
		ImGui::DestroyContext(context);
		throw std::runtime_error("fonts");
	}

	auto & style = ImGui::GetStyle();
	style.AntiAliasedLinesUseTex = false;
	style.CircleTessellationMaxError = .1f;
	style.CurveTessellationTol = .3f;
	style.WindowPadding = ImVec2(0, 0);
	style.WindowBorderSize = 0;
	style.WindowRounding = 0;
	style.ItemSpacing = ImVec2(0, 0);
	picture_.resize(size_t(width_) * height_);
}

painter::~painter()
{
	ImGui::SetCurrentContext(context);
	for (auto * i: ImGui::GetPlatformIO().Textures)
	{
		i->SetTexID(ImTextureID_Invalid);
		i->SetStatus(ImTextureStatus_Destroyed);
	}
	ImGui::DestroyContext(context);
}

void painter::move(float x, float y)
{
	ImGui::SetCurrentContext(context);
	ImGui::GetIO().AddMousePosEvent(x, y);
}
void painter::leave()
{
	move(-FLT_MAX, -FLT_MAX);
}
void painter::press(bool down)
{
	ImGui::SetCurrentContext(context);
	ImGui::GetIO().AddMouseButtonEvent(0, down);
}
void painter::wheel(float lines)
{
	ImGui::SetCurrentContext(context);
	ImGui::GetIO().AddMouseWheelEvent(0, lines);
}

painter::image painter::find(const std::string & name)
{
	auto it = pictures.find(name);
	if (it == pictures.end())
	{
		picture found;
		try
		{
			if (const auto content = read(name); not content.empty())
				found = picture::decode(content);
		}
		catch (const std::exception &)
		{
		}
		it = pictures.emplace(name, std::pair{std::move(found), std::make_unique<texture>()}).first;
		it->second.second->image = &it->second.first;
	}
	const auto & [picture, own] = it->second;
	if (picture.levels.empty())
		return {};
	return {ImTextureID(reinterpret_cast<uintptr_t>(own.get())), float(picture.width()), float(picture.height())};
}

bool painter::frame(double time, const std::function<void()> & contents)
{
	ImGui::SetCurrentContext(context);
	ImGui::GetIO().DeltaTime = float(std::clamp(time - std::exchange(last_time, time), .001, .1));
	ImGui::NewFrame();
	contents();
	ImGui::Render();
	auto & data = *ImGui::GetDrawData();
	update_textures(data);

	std::vector<uint32_t> next;
	auto remember = [&](const void * from, size_t bytes) {
		const size_t at = next.size();
		next.resize(at + (bytes + 3) / 4);
		std::memcpy(next.data() + at, from, bytes);
	};
	for (const auto * list: data.CmdLists)
	{
		remember(list->VtxBuffer.Data, size_t(list->VtxBuffer.size_in_bytes()));
		remember(list->IdxBuffer.Data, size_t(list->IdxBuffer.size_in_bytes()));
		for (const auto & command: list->CmdBuffer)
			remember(&command.ClipRect, sizeof(command.ClipRect));
	}
	if (next == last_draw)
		return false;
	last_draw = std::move(next);
	const bool first = before.empty();
	before = picture_;
	draw(data);
	return first or before != picture_;
}

void painter::update_textures(ImDrawData & data)
{
	if (not data.Textures)
		return;
	for (auto * i: *data.Textures)
	{
		if (i->Status == ImTextureStatus_WantCreate)
		{
			auto & own = textures[i] = std::make_unique<texture>(texture{.letters = i});
			i->SetTexID(ImTextureID(reinterpret_cast<uintptr_t>(own.get())));
			i->SetStatus(ImTextureStatus_OK);
		}
		else if (i->Status == ImTextureStatus_WantUpdates)
			i->SetStatus(ImTextureStatus_OK);
		else if (i->Status == ImTextureStatus_WantDestroy)
		{
			textures.erase(i);
			i->SetTexID(ImTextureID_Invalid);
			i->SetStatus(ImTextureStatus_Destroyed);
		}
	}
}

void painter::draw(const ImDrawData & data)
{
	std::ranges::fill(picture_, 0xffffffff);

	struct area
	{
		int x0, y0, x1, y1;
	};
	auto put = [&](int x, int y, uint32_t color) {
		auto & to = picture_[size_t(y) * width_ + x];
		to = over(color, to);
	};

	auto triangle = [&](const area & clip, const texture & source, const ImDrawVert * const (&v)[3]) {
		struct point
		{
			int64_t x, y;
		} p[3];
		for (int i = 0; i < 3; ++i)
			p[i] = {std::llround(v[i]->pos.x * 16), std::llround(v[i]->pos.y * 16)};
		int64_t area2 = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
		if (area2 == 0)
			return;
		int order[3]{0, 1, 2};
		if (area2 < 0)
		{
			std::swap(order[1], order[2]);
			area2 = -area2;
		}
		const point a = p[order[0]], b = p[order[1]], c = p[order[2]];
		const ImDrawVert * va = v[order[0]], *vb = v[order[1]], *vc = v[order[2]];
		const int x0 = std::max(clip.x0, int(std::min({a.x, b.x, c.x}) >> 4)), x1 = std::min(clip.x1, int(std::max({a.x, b.x, c.x}) >> 4) + 1);
		const int y0 = std::max(clip.y0, int(std::min({a.y, b.y, c.y}) >> 4)), y1 = std::min(clip.y1, int(std::max({a.y, b.y, c.y}) >> 4) + 1);
		if (x0 >= x1 or y0 >= y1)
			return;

		struct edge
		{
			int64_t dx, dy, first;
		};
		auto make = [&](point from, point to) {
			const int64_t dx = to.x - from.x, dy = to.y - from.y;
			const bool owner = dy < 0 or (dy == 0 and dx > 0);
			return edge{-dy * 16, dx * 16, dx * ((int64_t(y0) << 4) + 8 - from.y) - dy * ((int64_t(x0) << 4) + 8 - from.x) - (owner ? 0 : 1)};
		};
		edge edges[3]{make(b, c), make(c, a), make(a, b)};
		const bool flat = va->col == vb->col and vb->col == vc->col;
		const bool plain = va->uv.x == vb->uv.x and va->uv.y == vb->uv.y and vb->uv.x == vc->uv.x and vb->uv.y == vc->uv.y;
		const uint32_t fixed = multiplied(va->col);
		const float unit = 1.f / float(area2);
		const picture::level * level = nullptr;
		if (source.image and not plain)
		{
			const float inside = std::abs((vb->uv.x - va->uv.x) * (vc->uv.y - va->uv.y) - (vc->uv.x - va->uv.x) * (vb->uv.y - va->uv.y)) * source.image->width() * source.image->height();
			const int half = int(std::lround(std::log2(std::max(1.f, std::sqrt(inside / (float(area2) / 256))) * .8f)));
			level = &source.image->levels[std::clamp<size_t>(size_t(std::max(half, 0)), 0, source.image->levels.size() - 1)];
		}

		for (int y = y0; y < y1; ++y)
		{
			int64_t w[3]{edges[0].first, edges[1].first, edges[2].first};
			for (int x = x0; x < x1; ++x)
			{
				if ((w[0] | w[1] | w[2]) >= 0)
				{
					if (flat and plain)
						put(x, y, fixed);
					else
					{
						const float wa = float(w[0]) * unit, wb = float(w[1]) * unit, wc = std::max(0.f, 1 - wa - wb);
						uint32_t color = va->col;
						if (not flat)
						{
							color = 0;
							for (int i = 0; i < 4; ++i)
								color |= std::min<uint32_t>(255, uint32_t(channel(va->col, i) * wa + channel(vb->col, i) * wb + channel(vc->col, i) * wc + .5f)) << (8 * i);
						}
						if (plain)
							put(x, y, multiplied(color));
						else
						{
							const float u = va->uv.x * wa + vb->uv.x * wb + vc->uv.x * wc, t = va->uv.y * wa + vb->uv.y * wb + vc->uv.y * wc;
							if (level)
								put(x, y, tinted(between(*level, u * level->width, t * level->height), color));
							else if (source.letters)
							{
								const uint32_t cover = letter(*source.letters, u, t);
								if (cover)
									put(x, y, multiplied((color & 0xffffff) | times(color >> 24, cover) << 24));
							}
						}
					}
				}
				for (int i = 0; i < 3; ++i)
					w[i] += edges[i].dx;
			}
			for (auto & e: edges)
				e.first += e.dy;
		}
	};

	for (const auto * list: data.CmdLists)
	{
		for (const auto & command: list->CmdBuffer)
		{
			if (command.UserCallback or not command.ElemCount)
				continue;
			const auto * source = reinterpret_cast<const texture *>(uintptr_t(command.GetTexID()));
			if (not source)
				continue;
			const area clip{std::max(0, int(command.ClipRect.x)), std::max(0, int(command.ClipRect.y)), std::min(width_, int(std::ceil(command.ClipRect.z))), std::min(height_, int(std::ceil(command.ClipRect.w)))};
			const auto * index = list->IdxBuffer.Data + command.IdxOffset;
			const auto * vertex = list->VtxBuffer.Data + command.VtxOffset;
			for (unsigned i = 0; i + 2 < command.ElemCount; i += 3)
				triangle(clip, *source, {vertex + index[i], vertex + index[i + 1], vertex + index[i + 2]});
		}
	}
}
}
