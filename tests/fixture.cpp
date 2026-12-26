// Headless GNOME only. Replay synthetic libinput reports in Mutter's real input thread.
// No physical device is opened. The only host data used is a mouse's udev classification.
#include "config.hpp"
#include "motion.hpp"
#include <atomic>
#include <cmath>
#include <dlfcn.h>
#include <glib-object.h>
#include <libinput.h>
#include <sys/syscall.h>
#include <unistd.h>

extern "C" {
void* shell_global_get();
void* shell_global_get_backend(void*);
void* meta_backend_get_default_seat(void*);
void* clutter_seat_get_virtual_source_pointer(void*);
void clutter_seat_warp_pointer(void*, int, int);
}
namespace {
winpointer4linux::Point raw{};
udev_device* mouse{};
void* seat{};
void* source{};
std::atomic<int> phase{};
int sentinel;
libinput_event_type kind = LIBINPUT_EVENT_POINTER_MOTION;
const char* mouseName = "test physical mouse";
auto* event = reinterpret_cast<libinput_event*>(&sentinel);
auto* pointer = reinterpret_cast<libinput_event_pointer*>(&sentinel);
auto* device = reinterpret_cast<libinput_device*>(&sentinel);
} // namespace

// Forward all unrelated calls to the real libraries.
#define MOCK(RET, NAME, ARG, EXPECTED, RESULT)                                                           \
    extern "C" RET NAME(ARG* arg) {                                                                      \
        if (arg == EXPECTED)                                                                             \
            return RESULT;                                                                               \
        static auto next = reinterpret_cast<decltype(&NAME)>(dlsym(RTLD_NEXT, #NAME));                   \
        return next(arg);                                                                                \
    }
MOCK(libinput_event*, libinput_event_pointer_get_base_event, libinput_event_pointer, pointer, event)
MOCK(libinput_event_type, libinput_event_get_type, libinput_event, event, kind)
MOCK(libinput_device*, libinput_event_get_device, libinput_event, event, device)
MOCK(void*, libinput_device_get_user_data, libinput_device, device, source)
MOCK(udev_device*, libinput_device_get_udev_device, libinput_device, device, udev_device_ref(mouse))
MOCK(unsigned, libinput_device_get_id_vendor, libinput_device, device, 0x1234)
MOCK(unsigned, libinput_device_get_id_product, libinput_device, device, 0xabcd)
MOCK(const char*, libinput_device_get_name, libinput_device, device, mouseName)
MOCK(double, libinput_event_pointer_get_dx_unaccelerated, libinput_event_pointer, pointer, raw.x)
MOCK(double, libinput_event_pointer_get_dy_unaccelerated, libinput_event_pointer, pointer, raw.y)
MOCK(double, libinput_event_pointer_get_dx, libinput_event_pointer, pointer, -9999.)
MOCK(double, libinput_event_pointer_get_dy, libinput_event_pointer, pointer, -9999.)
MOCK(void, libinput_event_destroy, libinput_event, event, void())

static gboolean replay(GSignalInvocationHint*, guint, const GValue* values, gpointer) {
    struct Point {
        float x, y;
    };
    auto* pos = static_cast<Point*>(g_value_get_boxed(&values[1]));
    const auto step = phase.load();
    if (!pos || (step != 1 && step != 3) || pos->x != (step == 1 ? 500 : 2300))
        return true;
    if (gettid() == getpid())
        g_error("Expected a separate input thread");
    if (getenv("WPL_BASELINE")) {
        g_message("WPL baseline position ready");
        phase.store(step + 1);
        return true;
    }
    static windows_pointer::Engine reference;
    const double scale = step == 1 ? 1.25 : double(float(5. / 3));
    for (int i = 0; i < 4096; i++) {
        const windows_pointer::Motion m{i == 0 ? 1 : i % 25 - 12, i == 0 ? 0 : i % 13 - 6};
        raw = {double(m.x), double(m.y)};
        const auto expected = reference.apply(m, windows_pointer::displayDpiFromScale(scale));
        auto x = libinput_event_pointer_get_dx(pointer);
        auto y = libinput_event_pointer_get_dy(pointer);
        if (std::abs(x - expected.x / scale) > 0.00001 || std::abs(y - expected.y / scale) > 0.00001 ||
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

// After two warm-up events, four spaced motions through the isolated Shell: native (1,0),(17,9) followed
// by the same raw inputs with accelerated deltas, including a zero desktop displacement.
extern "C" void* clutter_seat_create_virtual_device(void*, int);
extern "C" void clutter_virtual_input_device_notify_relative_motion(void*, uint64_t, double, double);
struct Vec {
    float x, y;
};
static std::atomic<int> packet{-1};
extern "C" void* clutter_event_motion_new(int flags, int64_t time, void* src, void* tool, int mods,
                                          Vec coords, Vec delta, Vec unaccel, Vec constrained,
                                          double* axes) {
    static auto next = reinterpret_cast<decltype(&clutter_event_motion_new)>(
        dlsym(RTLD_NEXT, "clutter_event_motion_new"));
    const int index = packet.load();
    if ((flags & 8) && index >= 0 && index <= 5) {
        raw = index % 2 ? winpointer4linux::Point{17, 9} : winpointer4linux::Point{1, 0};
        unaccel = {float(libinput_event_pointer_get_dx_unaccelerated(pointer)),
                   float(libinput_event_pointer_get_dy_unaccelerated(pointer))};
        if (index >= 4 && !getenv("WPL_BASELINE")) {
            delta = {float(libinput_event_pointer_get_dx(pointer)),
                     float(libinput_event_pointer_get_dy(pointer))};
            if (index == 4)
                delta = {}; // simulate the sub-pixel case independent of prior remainder
            libinput_event_destroy(event);
        } else
            delta = unaccel;
        g_message("WPL relative %d desktop %g,%g raw %g,%g", index, delta.x, delta.y, unaccel.x,
                  unaccel.y);
        packet.store(-1);
    }
    return next(flags, time, src, tool, mods, coords, delta, unaccel, constrained, axes);
}

extern "C" void clutter_virtual_input_device_notify_key(void*, uint64_t, unsigned, int);
static gboolean relativeTick() {
    static int ticks = 0;
    if (++ticks == 4) {
        auto* keyboard = clutter_seat_create_virtual_device(seat, 1);
        clutter_virtual_input_device_notify_key(keyboard, g_get_monotonic_time(), 1, 1);
        clutter_virtual_input_device_notify_key(keyboard, g_get_monotonic_time(), 1, 0);
        clutter_seat_warp_pointer(seat, 600, 400);
    }
    static void* v = nullptr;
    static int index = 6;
    auto base = std::string(g_get_home_dir()) + "/relative";
    if (!v) {
        v = clutter_seat_create_virtual_device(seat, 0);
        for (auto [suffix, key] :
             {std::pair{".wayland", "WAYLAND_DISPLAY"}, {".x11", "DISPLAY"}, {".xauth", "XAUTHORITY"}})
            if (getenv(key))
                g_file_set_contents((base + suffix).c_str(), getenv(key), -1, nullptr);
    }
    if (unlink((base + "-center").c_str()) == 0) {
        clutter_seat_warp_pointer(seat, 1280, 720);
        clutter_virtual_input_device_notify_relative_motion(v, g_get_monotonic_time(), 2, 1);
    }
    if (index == 6 && unlink((base + "-request").c_str()) == 0)
        index = 0;
    if (index < 6 && packet.load() == -1) {
        packet.store(index);
        clutter_virtual_input_device_notify_relative_motion(v, g_get_monotonic_time(), index % 2 ? 17 : 1,
                                                            index % 2 ? 9 : 0);
        ++index;
    }
    return true;
}

static gboolean tick(void*) {
    if (phase == 0) {
        if (!g_file_test((std::string(g_get_home_dir()) + "/start-replay").c_str(), G_FILE_TEST_EXISTS))
            return true;
        auto* context = udev_new();
        auto* list = udev_enumerate_new(context);
        udev_enumerate_add_match_subsystem(list, "input");
        udev_enumerate_add_match_sysname(list, "event*");
        udev_enumerate_add_match_property(list, "ID_INPUT_MOUSE", "1");
        udev_enumerate_scan_devices(list);
        udev_list_entry* entry;
        udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(list)) {
            auto* d = udev_device_new_from_syspath(context, udev_list_entry_get_name(entry));
            if (d && winpointer4linux::DeviceFilter::accepts(
                         {}, winpointer4linux::DeviceInfo::read(d, 0, 0, "mouse"))) {
                mouse = d;
                break;
            }
            if (d)
                udev_device_unref(d);
        }
        udev_enumerate_unref(list);
        udev_unref(context);
        if (!mouse)
            g_error("No USB/Bluetooth mouse metadata available");
        seat = meta_backend_get_default_seat(shell_global_get_backend(shell_global_get()));
        source = clutter_seat_get_virtual_source_pointer(seat);
        auto id = g_signal_lookup("pointer-position-changed-in-impl", g_type_from_name("MetaSeatImpl"));
        if (!id || !source)
            g_error("No seat signal/source");
        g_signal_add_emission_hook(id, 0, replay, nullptr, nullptr);
        phase = 1;
        clutter_seat_warp_pointer(seat, 500, 500);
    } else if (phase == 2) {
        phase = 3;
        clutter_seat_warp_pointer(seat, 2300, 500);
    } else if (phase == 4)
        return relativeTick();
    return true;
}
__attribute__((constructor)) static void initTest() {
    if (!getenv("WPL_HEADLESS_TEST"))
        return;
    unsetenv("LD_PRELOAD");
    unsetenv("WPL_HEADLESS_TEST");
    g_timeout_add(150, tick, nullptr);
}
