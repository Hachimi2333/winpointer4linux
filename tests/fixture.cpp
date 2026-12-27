// Headless GNOME only. Replay synthetic libinput reports in Mutter's real input thread.
// The test device also supplies its own udev metadata on runners without input hardware.
#include "motion.hpp"
#include <atomic>
#include <cmath>
#include <dlfcn.h>
#include <glib-object.h>
#include <libinput.h>
#include <libudev.h>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

extern "C"
{
	void* shell_global_get();
	void* shell_global_get_backend(void*);
	void* meta_backend_get_default_seat(void*);
	void* meta_backend_get_monitor_manager(void*);
	void* clutter_seat_get_virtual_source_pointer(void*);
	void clutter_seat_warp_pointer(void*, int, int);
}

namespace
{
winpointer4linux::RawCounts raw{};
void* seat{};
void* source{};
std::atomic<int> phase{};
constexpr int firstX = 500;
constexpr int secondX = 2300;
int sentinel;
libinput_event_type kind = LIBINPUT_EVENT_POINTER_MOTION;
const char* mouseName = "test physical mouse";
auto* event = reinterpret_cast<libinput_event*>(&sentinel);
auto* pointer = reinterpret_cast<libinput_event_pointer*>(&sentinel);
auto* device = reinterpret_cast<libinput_device*>(&sentinel);
auto* mouse = reinterpret_cast<udev_device*>(&sentinel);
} // namespace

// Forward all unrelated calls to the real libraries.
#define MOCK(RET, NAME, ARG, EXPECTED, RESULT) \
	extern "C" RET NAME(ARG* arg) \
	{ \
		if (arg == EXPECTED) \
			return RESULT; \
		static auto next = reinterpret_cast<decltype(&NAME)>(dlsym(RTLD_NEXT, #NAME)); \
		return next(arg); \
	}
MOCK(libinput_event*, libinput_event_pointer_get_base_event, libinput_event_pointer, pointer, event)
MOCK(libinput_event_type, libinput_event_get_type, libinput_event, event, kind)
MOCK(libinput_device*, libinput_event_get_device, libinput_event, event, device)
MOCK(void*, libinput_device_get_user_data, libinput_device, device, source)
MOCK(udev_device*, libinput_device_get_udev_device, libinput_device, device, mouse)
MOCK(udev_device*, udev_device_unref, udev_device, mouse, nullptr)
MOCK(const char*, udev_device_get_syspath, udev_device, mouse, "/sys/devices/test-usb/input/event0")
MOCK(unsigned, libinput_device_get_id_vendor, libinput_device, device, 0x1234)
MOCK(unsigned, libinput_device_get_id_product, libinput_device, device, 0xabcd)
MOCK(const char*, libinput_device_get_name, libinput_device, device, mouseName)
MOCK(double, libinput_event_pointer_get_dx_unaccelerated, libinput_event_pointer, pointer, raw.x)
MOCK(double, libinput_event_pointer_get_dy_unaccelerated, libinput_event_pointer, pointer, raw.y)
MOCK(double, libinput_event_pointer_get_dx, libinput_event_pointer, pointer, -9999.)
MOCK(double, libinput_event_pointer_get_dy, libinput_event_pointer, pointer, -9999.)
MOCK(void, libinput_event_destroy, libinput_event, event, void())

extern "C" const char* udev_device_get_property_value(udev_device* dev, const char* key)
{
	if (dev == mouse)
	{
		if (g_strcmp0(key, "ID_INPUT_MOUSE") == 0)
			return "1";
		if (g_strcmp0(key, "ID_BUS") == 0)
			return "usb";
		return nullptr;
	}
	static auto next = reinterpret_cast<decltype(&udev_device_get_property_value)>(
		dlsym(RTLD_NEXT, "udev_device_get_property_value"));
	return next(dev, key);
}

extern "C" udev_device* udev_device_get_parent_with_subsystem_devtype(
	udev_device* dev, const char* subsystem, const char* type)
{
	if (dev == mouse)
		return nullptr;
	static auto next = reinterpret_cast<decltype(&udev_device_get_parent_with_subsystem_devtype)>(
		dlsym(RTLD_NEXT, "udev_device_get_parent_with_subsystem_devtype"));
	return next(dev, subsystem, type);
}

static gboolean replay(GSignalInvocationHint*, guint, const GValue* values, gpointer)
{
	struct Point
	{
		float x, y;
	};

	auto* pos = static_cast<Point*>(g_value_get_boxed(&values[1]));
	const auto step = phase.load();
	if (!pos || (step != 1 && step != 3))
		return true;
	const auto target = step == 1 ? firstX : secondX;
	if (pos->x != target)
	{
		g_message("WPL waiting for x=%d, got %.3f,%.3f", target, pos->x, pos->y);
		return true;
	}
	if (gettid() == getpid())
		g_error("Expected a separate input thread");
	if (getenv("WPL_BASELINE"))
	{
		g_message("WPL baseline position ready");
		phase.store(step + 1);
		return true;
	}
	static windows_pointer::Engine reference;
	const double scale = step == 1 ? 1.25 : double(float(5. / 3));
	for (int i = 0; i < 4096; i++)
	{
		const windows_pointer::Motion m{i == 0 ? 1 : i % 25 - 12, i == 0 ? 0 : i % 13 - 6};
		raw = {double(m.x), double(m.y)};
		const auto expected = reference.apply(m, windows_pointer::displayDpiFromScale(scale));
		auto x = libinput_event_pointer_get_dx(pointer);
		auto y = libinput_event_pointer_get_dy(pointer);
		if (std::abs(x - expected.x / scale) > 0.00001 ||
			std::abs(y - expected.y / scale) > 0.00001 ||
			libinput_event_pointer_get_dx(pointer) != x ||
			libinput_event_pointer_get_dx_unaccelerated(pointer) != raw.x ||
			libinput_event_pointer_get_dy_unaccelerated(pointer) != raw.y)
			g_error("fixture mismatch at %d: got %.4f %.4f expected %.4f %.4f", i, x, y,
				expected.x / scale, expected.y / scale);
		libinput_event_destroy(event);
	}
	// Reuse one device address across an unplug and a different device.
	kind = LIBINPUT_EVENT_DEVICE_REMOVED;
	libinput_event_destroy(event);
	kind = LIBINPUT_EVENT_POINTER_MOTION;
	mouseName = "virtual test mouse";
	if (libinput_event_pointer_get_dx(pointer) != -9999. ||
		libinput_event_pointer_get_dy(pointer) != -9999.)
		g_error("Native fallback after device removal failed");
	libinput_event_destroy(event);
	kind = LIBINPUT_EVENT_DEVICE_REMOVED;
	libinput_event_destroy(event);
	kind = LIBINPUT_EVENT_POINTER_MOTION;
	mouseName = "test physical mouse";
	g_message("WPL replay passed: 4096 reports on scale %.5f", scale);
	phase.store(step + 1);
	return true;
}

// After two warm-up events, four spaced motions through the isolated Shell: native (1,0),(17,9)
// followed by the same raw inputs with accelerated deltas, including a zero desktop displacement.
extern "C" void* clutter_seat_create_virtual_device(void*, int);
extern "C" void
clutter_virtual_input_device_notify_relative_motion(void*, uint64_t, double, double);

struct Vec
{
	float x, y;
};

static std::atomic<int> packet{-1};

extern "C" void* clutter_event_motion_new(int flags, int64_t time, void* src, void* tool, int mods,
	Vec coords, Vec delta, Vec unaccel, Vec constrained, double* axes)
{
	static auto next = reinterpret_cast<decltype(&clutter_event_motion_new)>(
		dlsym(RTLD_NEXT, "clutter_event_motion_new"));
	const int index = packet.load();
	if ((flags & 8) && index >= 0 && index <= 5)
	{
		raw = index % 2 ? winpointer4linux::RawCounts{17, 9} : winpointer4linux::RawCounts{1, 0};
		unaccel = {float(libinput_event_pointer_get_dx_unaccelerated(pointer)),
			float(libinput_event_pointer_get_dy_unaccelerated(pointer))};
		if (index >= 4 && !getenv("WPL_BASELINE"))
		{
			delta = {float(libinput_event_pointer_get_dx(pointer)),
				float(libinput_event_pointer_get_dy(pointer))};
			if (index == 4)
				delta = {}; // simulate the sub-pixel case independent of prior remainder
			libinput_event_destroy(event);
		}
		else
			delta = unaccel;
		g_message("WPL relative %d desktop %g,%g raw %g,%g", index, delta.x, delta.y, unaccel.x,
			unaccel.y);
		packet.store(-1);
	}
	return next(flags, time, src, tool, mods, coords, delta, unaccel, constrained, axes);
}

extern "C" void clutter_virtual_input_device_notify_key(void*, uint64_t, unsigned, int);

static gboolean relativeTick()
{
	static int ticks = 0;
	if (++ticks == 4)
	{
		auto* keyboard = clutter_seat_create_virtual_device(seat, 1);
		clutter_virtual_input_device_notify_key(keyboard, g_get_monotonic_time(), 1, 1);
		clutter_virtual_input_device_notify_key(keyboard, g_get_monotonic_time(), 1, 0);
		clutter_seat_warp_pointer(seat, 600, 400);
	}
	static void* v = nullptr;
	static int index = 6;
	auto base = std::string(g_get_home_dir()) + "/relative";
	if (!v)
	{
		v = clutter_seat_create_virtual_device(seat, 0);
		constexpr std::pair<const char*, const char*> endpoints[] = {
			{".wayland", "WAYLAND_DISPLAY"},
			{".x11", "DISPLAY"},
			{".xauth", "XAUTHORITY"},
		};
		for (auto [suffix, key] : endpoints)
			if (getenv(key))
				g_file_set_contents((base + suffix).c_str(), getenv(key), -1, nullptr);
	}
	if (unlink((base + "-center").c_str()) == 0)
	{
		clutter_seat_warp_pointer(seat, 1280, 720);
		clutter_virtual_input_device_notify_relative_motion(v, g_get_monotonic_time(), 2, 1);
	}
	if (index == 6 && unlink((base + "-request").c_str()) == 0)
		index = 0;
	if (index < 6 && packet.load() == -1)
	{
		packet.store(index);
		clutter_virtual_input_device_notify_relative_motion(
			v, g_get_monotonic_time(), index % 2 ? 17 : 1, index % 2 ? 9 : 0);
		++index;
	}
	return true;
}

static gboolean tick(void*)
{
	auto step = phase.load();
	if (step == 0)
	{
		// Hold the isolated Shell between the two monitor signals across the startup check.
		if (unlink((std::string(g_get_home_dir()) + "/begin-change").c_str()) == 0)
		{
			auto* backend = shell_global_get_backend(shell_global_get());
			g_signal_emit_by_name(meta_backend_get_monitor_manager(backend), "monitors-changing");
			g_message("WPL monitor change started");
		}
		if (!g_file_test(
				(std::string(g_get_home_dir()) + "/start-replay").c_str(), G_FILE_TEST_EXISTS))
			return true;
		seat = meta_backend_get_default_seat(shell_global_get_backend(shell_global_get()));
		source = clutter_seat_get_virtual_source_pointer(seat);
		auto id =
			g_signal_lookup("pointer-position-changed-in-impl", g_type_from_name("MetaSeatImpl"));
		if (!id || !source)
			g_error("No seat signal/source");
		if (!g_signal_add_emission_hook(id, 0, replay, nullptr, nullptr))
			g_error("Cannot observe pointer positions on the input thread");
	}
	if (step == 4)
		return relativeTick();
	// A layout change can supersede an asynchronous warp. Only the input thread
	// acknowledges a matching position and advances to the next display.
	if (step == 0 || step == 2)
	{
		++step;
		phase.store(step);
		g_message("WPL positioning pointer on display %d", (step + 1) / 2);
	}
	clutter_seat_warp_pointer(seat, step == 1 ? firstX : secondX, 500);
	return true;
}

__attribute__((constructor)) static void initTest()
{
	if (!getenv("WPL_HEADLESS_TEST"))
		return;
	unsetenv("LD_PRELOAD");
	unsetenv("WPL_HEADLESS_TEST");
	g_timeout_add(150, tick, nullptr);
}
