#include "shauna/fbt/simulation/menu/window.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <spawn.h>
#include <stdexcept>
#include <thread>
#include <unistd.h>

using namespace std::chrono_literals;

namespace shauna::fbt::simulation::menu
{
struct window::data
{
	Display * display = nullptr;
	Window handle = 0;
	GC context = nullptr;
	Atom close_message = 0;
	std::vector<uint32_t> pixels;
	int width = 0, height = 0;
	grip holds;
	float scale = 1;
	std::string given;

	void give(const XSelectionRequestEvent & ask)
	{
		const Atom text = XInternAtom(display, "UTF8_STRING", False), targets = XInternAtom(display, "TARGETS", False);
		const Atom place = ask.property == None ? ask.target : ask.property;
		XEvent answer{};
		answer.xselection.type = SelectionNotify;
		answer.xselection.requestor = ask.requestor;
		answer.xselection.selection = ask.selection;
		answer.xselection.target = ask.target;
		answer.xselection.time = ask.time;
		answer.xselection.property = place;
		if (ask.target == targets)
		{
			const Atom list[]{targets, text, XA_STRING};
			XChangeProperty(display, ask.requestor, place, XA_ATOM, 32, PropModeReplace, reinterpret_cast<const unsigned char *>(list), 3);
		}
		else if (ask.target == text or ask.target == XA_STRING)
			XChangeProperty(display, ask.requestor, place, ask.target, 8, PropModeReplace, reinterpret_cast<const unsigned char *>(given.data()), int(given.size()));
		else
			answer.xselection.property = None;
		XSendEvent(display, ask.requestor, False, 0, &answer);
		XFlush(display);
	}

	void move(const XButtonEvent & press)
	{
		XUngrabPointer(display, press.time);
		XEvent ask{};
		ask.xclient.type = ClientMessage;
		ask.xclient.window = handle;
		ask.xclient.message_type = XInternAtom(display, "_NET_WM_MOVERESIZE", False);
		ask.xclient.format = 32;
		ask.xclient.data.l[0] = press.x_root;
		ask.xclient.data.l[1] = press.y_root;
		ask.xclient.data.l[2] = 8;
		ask.xclient.data.l[3] = Button1;
		ask.xclient.data.l[4] = 1;
		XSendEvent(display, DefaultRootWindow(display), False, SubstructureRedirectMask | SubstructureNotifyMask, &ask);
		XFlush(display);
	}

	void put()
	{
		if (pixels.empty())
			return;
		const int screen = DefaultScreen(display);
		XImage * image = XCreateImage(display, DefaultVisual(display, screen), unsigned(DefaultDepth(display, screen)), ZPixmap, 0, reinterpret_cast<char *>(pixels.data()), unsigned(width), unsigned(height), 32, 0);
		if (not image)
			return;
		XPutImage(display, handle, context, image, 0, 0, 0, 0, unsigned(width), unsigned(height));
		image->data = nullptr;
		XDestroyImage(image);
		XFlush(display);
	}
	~data()
	{
		if (context)
			XFreeGC(display, context);
		if (handle)
			XDestroyWindow(display, handle);
		if (display)
			XCloseDisplay(display);
	}
};

float window::scale(int width, int height)
{
	Display * display = XOpenDisplay(nullptr);
	if (not display)
		return 1;
	float res = 1;
	if (const char * dots = XGetDefault(display, "Xft", "dpi"))
		res = float(std::atof(dots)) / 96;
	const int screen = DefaultScreen(display);
	const float fits = std::min(float(DisplayWidth(display, screen)) / float(width), float(DisplayHeight(display, screen) - 80) / float(height));
	XCloseDisplay(display);
	return std::clamp(std::min(res, fits), .6f, 4.f);
}

window::window(const std::string & title, const painter & paint, grip holds) :
        own(std::make_unique<data>())
{
	own->holds = std::move(holds);
	own->scale = paint.scale();
	own->display = XOpenDisplay(nullptr);
	if (not own->display)
		throw std::runtime_error("X11");
	auto * d = own->display;
	const int screen = DefaultScreen(d);
	if (DefaultDepth(d, screen) < 24)
		throw std::runtime_error("X11 24 bits");
	own->width = paint.width();
	own->height = paint.height();
	own->handle = XCreateSimpleWindow(d, RootWindow(d, screen), 0, 0, unsigned(own->width), unsigned(own->height), 0, 0, 0xffffff);
	own->context = XCreateGC(d, own->handle, 0, nullptr);
	XStoreName(d, own->handle, title.c_str());
	XChangeProperty(d, own->handle, XInternAtom(d, "_NET_WM_NAME", False), XInternAtom(d, "UTF8_STRING", False), 8, PropModeReplace, reinterpret_cast<const unsigned char *>(title.data()), int(title.size()));
	char name[] = "shauna.fbt.simulation";
	XClassHint hint{name, name};
	XSetClassHint(d, own->handle, &hint);
	const long plain[]{2, 0, 0, 0, 0};
	const Atom hints = XInternAtom(d, "_MOTIF_WM_HINTS", False);
	XChangeProperty(d, own->handle, hints, hints, 32, PropModeReplace, reinterpret_cast<const unsigned char *>(plain), 5);
	XSizeHints size{};
	size.flags = PMinSize | PMaxSize;
	size.min_width = size.max_width = own->width;
	size.min_height = size.max_height = own->height;
	XSetWMNormalHints(d, own->handle, &size);
	own->close_message = XInternAtom(d, "WM_DELETE_WINDOW", False);
	XSetWMProtocols(d, own->handle, &own->close_message, 1);
	XSelectInput(d, own->handle, ExposureMask | PointerMotionMask | ButtonPressMask | ButtonReleaseMask | LeaveWindowMask);
	XMapRaised(d, own->handle);
	XFlush(d);
}

window::~window() = default;

void window::close()
{
	if (own->handle)
		XUnmapWindow(own->display, own->handle);
	XFlush(own->display);
}

void window::minimize()
{
	XIconifyWindow(own->display, own->handle, DefaultScreen(own->display));
	XFlush(own->display);
}

bool window::wait(painter & paint, int milliseconds)
{
	auto * d = own->display;
	if (not XPending(d))
	{
		pollfd wake{ConnectionNumber(d), POLLIN, 0};
		poll(&wake, 1, milliseconds);
	}
	bool open = true;
	while (XPending(d))
	{
		XEvent event;
		XNextEvent(d, &event);
		switch (event.type)
		{
			case ClientMessage:
				if (Atom(event.xclient.data.l[0]) == own->close_message)
					open = false;
				break;
			case SelectionRequest:
				own->give(event.xselectionrequest);
				break;
			case SelectionClear:
				own->given.clear();
				break;
			case Expose:
				if (event.xexpose.count == 0)
					own->put();
				break;
			case MotionNotify:
				paint.move(float(event.xmotion.x), float(event.xmotion.y));
				break;
			case LeaveNotify:
				if (event.xcrossing.mode == NotifyNormal and not(event.xcrossing.state & Button1Mask))
					paint.leave();
				break;
			case ButtonPress:
			case ButtonRelease:
				paint.move(float(event.xbutton.x), float(event.xbutton.y));
				if (event.type == ButtonPress and event.xbutton.button == Button1 and own->holds and own->holds(float(event.xbutton.x) / own->scale, float(event.xbutton.y) / own->scale))
					own->move(event.xbutton);
				else if (event.xbutton.button == Button1)
					paint.press(event.type == ButtonPress);
				else if (event.type == ButtonPress and (event.xbutton.button == Button4 or event.xbutton.button == Button5))
					paint.wheel(event.xbutton.button == Button4 ? 1.f : -1.f);
				break;
		}
	}
	return open;
}

void window::show(const painter & paint)
{
	own->pixels = paint.pixels();
	for (auto & i: own->pixels)
		i = (i & 0xff00ff00) | (i & 0xff) << 16 | (i >> 16 & 0xff);
	own->put();
}

std::string window::copied()
{
	auto * d = own->display;
	const Atom clipboard = XInternAtom(d, "CLIPBOARD", False), text = XInternAtom(d, "UTF8_STRING", False), place = XInternAtom(d, "SHAUNA_FBT_SIMULATION", False);
	if (XGetSelectionOwner(d, clipboard) == own->handle)
		return own->given;
	XConvertSelection(d, clipboard, text, place, own->handle, CurrentTime);
	XFlush(d);
	const auto limit = std::chrono::steady_clock::now() + 1s;
	XEvent event;
	while (not XCheckTypedWindowEvent(d, own->handle, SelectionNotify, &event))
	{
		if (std::chrono::steady_clock::now() > limit)
			return {};
		std::this_thread::sleep_for(5ms);
	}
	if (event.xselection.property == None)
		return {};
	Atom type = 0;
	int format = 0;
	unsigned long count = 0, rest = 0;
	unsigned char * content = nullptr;
	std::string res;
	if (XGetWindowProperty(d, own->handle, place, 0, 1 << 18, True, AnyPropertyType, &type, &format, &count, &rest, &content) == Success and content)
	{
		if (format == 8 and type == text)
			res.assign(reinterpret_cast<const char *>(content), count);
		XFree(content);
	}
	return res;
}

void window::copy(const std::string & text)
{
	own->given = text;
	XSetSelectionOwner(own->display, XInternAtom(own->display, "CLIPBOARD", False), own->handle, CurrentTime);
	XFlush(own->display);
}

bool window::find(const std::string &)
{
	return false;
}

void window::show_error(const std::string & title, const std::string & message)
{
	std::fprintf(stderr, "%s: %s\n", title.c_str(), message.c_str());
}

bool window::open_program(const std::filesystem::path & path, const std::string & arguments)
{
	std::string file = path.string(), argument = arguments;
	char * list[] = {file.data(), argument.empty() ? nullptr : argument.data(), nullptr};
	pid_t pid = 0;
	return posix_spawnp(&pid, file.c_str(), nullptr, nullptr, list, environ) == 0;
}

void window::open_page(const std::string & url)
{
	open_program("xdg-open", url);
}
}
