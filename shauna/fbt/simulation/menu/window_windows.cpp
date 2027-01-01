#include "shauna/fbt/simulation/menu/window.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

namespace shauna::fbt::simulation::menu
{
namespace
{
constexpr wchar_t class_name[] = L"shauna.fbt.simulation";
constexpr DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;

std::wstring wide(const std::string & text)
{
	std::wstring res(size_t(MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0)), 0);
	MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), res.data(), int(res.size()));
	return res;
}

void round_corners(HWND window)
{
	const HMODULE library = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (not library)
		return;
	using function = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
	if (const auto set = reinterpret_cast<function>(reinterpret_cast<void *>(GetProcAddress(library, "DwmSetWindowAttribute"))))
	{
		constexpr DWORD corner_preference = 33;
		const int round = 2;
		set(window, corner_preference, &round, sizeof(round));
	}
	FreeLibrary(library);
}
}

struct window::data
{
	HWND handle = nullptr;
	painter * paint = nullptr;
	std::vector<uint32_t> pixels;
	int width = 0, height = 0;
	bool closed = false, inside = false;
	grip holds;
	float scale = 1;

	static LRESULT CALLBACK answer(HWND handle, UINT message, WPARAM w, LPARAM l)
	{
		auto * own = reinterpret_cast<data *>(GetWindowLongPtrW(handle, GWLP_USERDATA));
		if (message == WM_NCCREATE)
			SetWindowLongPtrW(handle, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams));
		return own ? own->answer(message, w, l) : DefWindowProcW(handle, message, w, l);
	}

	LRESULT answer(UINT message, WPARAM w, LPARAM l)
	{
		switch (message)
		{
			case WM_CLOSE:
				closed = true;
				return 0;
			case WM_NCHITTEST: {
				POINT place{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
				ScreenToClient(handle, &place);
				return holds and holds(float(place.x) / scale, float(place.y) / scale) ? HTCAPTION : HTCLIENT;
			}
			case WM_ERASEBKGND:
				return 1;
			case WM_PAINT: {
				PAINTSTRUCT area;
				const HDC to = BeginPaint(handle, &area);
				BITMAPINFO info{};
				info.bmiHeader.biSize = sizeof(info.bmiHeader);
				info.bmiHeader.biWidth = width;
				info.bmiHeader.biHeight = -height;
				info.bmiHeader.biPlanes = 1;
				info.bmiHeader.biBitCount = 32;
				info.bmiHeader.biCompression = BI_RGB;
				if (not pixels.empty())
					SetDIBitsToDevice(to, 0, 0, DWORD(width), DWORD(height), 0, 0, 0, UINT(height), pixels.data(), &info, DIB_RGB_COLORS);
				EndPaint(handle, &area);
				return 0;
			}
			case WM_MOUSEMOVE:
				if (not inside)
				{
					inside = true;
					TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, handle, 0};
					TrackMouseEvent(&track);
				}
				if (paint)
					paint->move(float(GET_X_LPARAM(l)), float(GET_Y_LPARAM(l)));
				return 0;
			case WM_MOUSELEAVE:
				inside = false;
				if (paint)
					paint->leave();
				return 0;
			case WM_LBUTTONDOWN:
			case WM_LBUTTONUP:
				if (message == WM_LBUTTONDOWN)
					SetCapture(handle);
				else
					ReleaseCapture();
				if (paint)
				{
					paint->move(float(GET_X_LPARAM(l)), float(GET_Y_LPARAM(l)));
					paint->press(message == WM_LBUTTONDOWN);
				}
				return 0;
			case WM_MOUSEWHEEL:
				if (paint)
					paint->wheel(float(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA);
				return 0;
		}
		return DefWindowProcW(handle, message, w, l);
	}
};

float window::scale(int width, int height)
{
	SetProcessDPIAware();
	const HDC screen = GetDC(nullptr);
	const float res = float(GetDeviceCaps(screen, LOGPIXELSX)) / 96;
	ReleaseDC(nullptr, screen);
	RECT room{};
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &room, 0);
	RECT border{};
	AdjustWindowRect(&border, style, false);
	const float fits = std::min(float(room.right - room.left - (border.right - border.left)) / float(width), float(room.bottom - room.top - (border.bottom - border.top)) / float(height));
	return std::clamp(std::min(res, fits), .6f, 4.f);
}

window::window(const std::string & title, const painter & paint, grip holds) :
        own(std::make_unique<data>())
{
	own->holds = std::move(holds);
	own->scale = paint.scale();
	const HINSTANCE program = GetModuleHandleW(nullptr);
	WNDCLASSEXW type{};
	type.cbSize = sizeof(type);
	type.style = CS_DROPSHADOW;
	type.lpfnWndProc = &data::answer;
	type.hInstance = program;
	type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
	type.hIcon = LoadIconW(program, MAKEINTRESOURCEW(1));
	type.lpszClassName = class_name;
	RegisterClassExW(&type);

	own->width = paint.width();
	own->height = paint.height();
	RECT size{0, 0, own->width, own->height}, room{};
	AdjustWindowRect(&size, style, false);
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &room, 0);
	const int w = size.right - size.left, h = size.bottom - size.top;
	own->handle = CreateWindowExW(WS_EX_APPWINDOW, class_name, wide(title).c_str(), style, std::max(room.left, (room.left + room.right - w) / 2), std::max(room.top, (room.top + room.bottom - h) / 2), w, h, nullptr, nullptr, program, own.get());
	if (not own->handle)
		throw std::runtime_error("CreateWindowEx");
	round_corners(own->handle);
	ShowWindow(own->handle, SW_SHOWNORMAL);
	SetForegroundWindow(own->handle);
}

window::~window()
{
	close();
}

void window::close()
{
	if (own->handle)
		DestroyWindow(std::exchange(own->handle, nullptr));
}

void window::minimize()
{
	ShowWindow(own->handle, SW_MINIMIZE);
}

bool window::wait(painter & paint, int milliseconds)
{
	own->paint = &paint;
	MsgWaitForMultipleObjects(0, nullptr, false, DWORD(milliseconds), QS_ALLINPUT);
	MSG message;
	while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	own->paint = nullptr;
	return not own->closed;
}

void window::show(const painter & paint)
{
	own->pixels = paint.pixels();
	for (auto & i: own->pixels)
		i = (i & 0xff00ff00) | (i & 0xff) << 16 | (i >> 16 & 0xff);
	InvalidateRect(own->handle, nullptr, false);
}

std::string window::copied()
{
	std::string res;
	if (not OpenClipboard(own->handle))
		return res;
	if (const HANDLE data = GetClipboardData(CF_UNICODETEXT))
	{
		if (const auto * text = static_cast<const wchar_t *>(GlobalLock(data)))
		{
			const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
			res.resize(size_t(std::max(size, 1)));
			WideCharToMultiByte(CP_UTF8, 0, text, -1, res.data(), size, nullptr, nullptr);
			res.pop_back();
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return res;
}

void window::copy(const std::string & text)
{
	const auto content = wide(text);
	const size_t size = (content.size() + 1) * sizeof(wchar_t);
	bool open = false;
	for (int i = 0; i < 20 and not(open = OpenClipboard(own->handle)); ++i)
		Sleep(5);
	if (not open)
		return;
	if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size))
	{
		if (void * place = GlobalLock(memory))
		{
			std::memcpy(place, content.c_str(), size);
			GlobalUnlock(memory);
			EmptyClipboard();
			if (not SetClipboardData(CF_UNICODETEXT, memory))
				GlobalFree(memory);
		}
		else
			GlobalFree(memory);
	}
	CloseClipboard();
}

bool window::find(const std::string & title)
{
	const HWND other = FindWindowW(class_name, wide(title).c_str());
	if (not other)
		return false;
	if (IsIconic(other))
		ShowWindow(other, SW_RESTORE);
	SetForegroundWindow(other);
	return true;
}

void window::show_error(const std::string & title, const std::string & message)
{
	MessageBoxW(nullptr, wide(message).c_str(), wide(title).c_str(), MB_ICONERROR);
}

void window::open_page(const std::string & url)
{
	ShellExecuteW(nullptr, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool window::open_program(const std::filesystem::path & path, const std::string & arguments)
{
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION info{};
	std::wstring command = L"\"" + path.wstring() + L"\" " + wide(arguments);
	if (not CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, false, 0, nullptr, path.parent_path().c_str(), &startup, &info))
		return false;
	CloseHandle(info.hThread);
	CloseHandle(info.hProcess);
	return true;
}
}
