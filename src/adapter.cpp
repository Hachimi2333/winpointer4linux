#include "config.hpp"
#include "motion.hpp"
#include <atomic>
#include <cmath>
#include <dlfcn.h>
#include <glib-object.h>
#include <libinput.h>
#include <memory>
#include <unistd.h>
#include <unordered_map>

namespace winpointer4linux {
namespace {
// Bind only the GNOME 51 ABI, at run time. All display enumeration runs on the main context.
struct Rect {
    int x, y, width, height;
};
struct Coords {
    float x, y;
};
template <class T> T symbol(const char* name) {
    return reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
}
using Getter = void* (*)(void*);
struct GnomeAdapter {
    decltype(auto) global() const { return getGlobal(); }
    void* (*getGlobal)() = symbol<void* (*)()>("shell_global_get");
    Getter backend = symbol<Getter>("shell_global_get_backend");
    Getter display = symbol<Getter>("shell_global_get_display");
    Getter manager = symbol<Getter>("meta_backend_get_monitor_manager");
    Getter seat = symbol<Getter>("meta_backend_get_default_seat");
    Getter deviceSeat = symbol<Getter>("clutter_input_device_get_seat");
    int (*count)(void*) = symbol<int (*)(void*)>("meta_display_get_n_monitors");
    void (*geometry)(void*, int,
                     Rect*) = symbol<void (*)(void*, int, Rect*)>("meta_display_get_monitor_geometry");
    float (*scale)(void*, int) = symbol<float (*)(void*, int)>("meta_display_get_monitor_scale");
    int (*query)(void*, void*, Coords*,
                 void*) = symbol<int (*)(void*, void*, Coords*, void*)>("clutter_seat_query_state");
    bool valid() const {
        return getGlobal && backend && display && manager && seat && deviceSeat && count && geometry &&
               scale && query;
    }
};

struct Snapshot {
    DisplayLayout layout;
    void* seat{};
};
struct State {
    GnomeAdapter api;
    Config config;
    std::atomic<std::shared_ptr<const Snapshot>> snapshot;
};
// Process lifetime. Shell shutdown can race input-thread TLS destruction.
std::atomic<State*> active{};
struct Input {
    MotionProcessor processor;
    std::unordered_map<libinput_device*, bool> devices;
    libinput_event* current{};
    std::optional<Point> delta;
    explicit Input(const Config& cfg) : processor(cfg.settings) {}
};
thread_local Input* currentInput{};

void invalidate(void*, void* data) {
    static_cast<State*>(data)->snapshot.store(nullptr);
}

void refresh(void*, void* data) noexcept {
    auto& state = *static_cast<State*>(data);
    state.snapshot.store(nullptr);
    try {
        const auto& api = state.api;
        auto global = api.global();
        auto display = api.display(global);
        if (!display)
            return;
        auto next = std::make_shared<Snapshot>();
        next->seat = api.seat(api.backend(global));
        // Resolve any lazy sprite initialization on the main thread before querying the seat.
        Coords p{};
        if (!next->seat || !api.query(next->seat, nullptr, &p, nullptr))
            return;
        const int count = api.count(display);
        if (count <= 0 || count > 128)
            return;
        for (int i = 0; i < count; i++) {
            Rect r{};
            api.geometry(display, i, &r);
            const auto scale = api.scale(display, i);
            if (r.width <= 0 || r.height <= 0 || !std::isfinite(scale) || scale < 1 || scale > 5)
                return;
            next->layout.screens.push_back(
                {double(r.x), double(r.y), double(r.width), double(r.height), scale});
        }
        state.snapshot.store(next);
        g_message("WinPointer4Linux: ready (%d displays, speed %d/20, EPP %s)", count,
                  state.config.settings.pointerSpeed,
                  state.config.settings.enhancePointerPrecision ? "on" : "off");
    } catch (...) {
        g_warning("WinPointer4Linux: layout unavailable, using native motion");
    }
}

gboolean initialize(void*) noexcept {
    try {
        auto state = std::make_unique<State>();
        const auto& api = state->api;
        if (!api.valid())
            return G_SOURCE_REMOVE;
        auto global = api.global();
        if (!global || !api.display(global) || !api.backend(global))
            return G_SOURCE_CONTINUE;
        auto manager = api.manager(api.backend(global));
        if (!manager)
            return G_SOURCE_CONTINUE;
        state->config = Config::load();
        if (g_signal_lookup("monitors-changing", G_OBJECT_TYPE(manager)))
            g_signal_connect(manager, "monitors-changing", G_CALLBACK(invalidate), state.get());
        g_signal_connect_after(manager, "monitors-changed", G_CALLBACK(refresh), state.get());
        g_object_weak_ref(
            G_OBJECT(manager), [](gpointer s, GObject*) { invalidate(nullptr, s); }, state.get());
        refresh(manager, state.get());
        active.store(state.release());
        // Only mark a normal startup after Shell has survived initialization.
        g_timeout_add_seconds(
            10,
            [](gpointer) -> gboolean {
                if (active.load()->snapshot.load()) {
                    g_autofree char* marker = g_build_filename(
                        g_get_user_config_dir(), "winpointer4linux", "startup-pending", nullptr);
                    unlink(marker);
                }
                return G_SOURCE_REMOVE;
            },
            nullptr);
    } catch (const std::exception& e) {
        g_warning("WinPointer4Linux disabled: %s", e.what());
    }
    return G_SOURCE_REMOVE;
}

__attribute__((constructor)) void attach() {
    if (!getenv("WINPOINTER4LINUX_SESSION"))
        return;
    unsetenv("WINPOINTER4LINUX_SESSION");
    unsetenv("LD_PRELOAD");
    if (!dlopen("libmutter-51.so.0", RTLD_NOLOAD | RTLD_LAZY) ||
        !dlopen("libshell-51.so", RTLD_NOLOAD | RTLD_LAZY))
        return;
    g_timeout_add(250, initialize, nullptr);
}

bool eligible(libinput_device* device, const Config& cfg) {
    std::unique_ptr<udev_device, decltype(&udev_device_unref)> udev(
        libinput_device_get_udev_device(device), udev_device_unref);
    if (!udev)
        return false;
    return DeviceFilter::accepts(cfg, DeviceInfo::read(udev.get(), libinput_device_get_id_vendor(device),
                                                       libinput_device_get_id_product(device),
                                                       libinput_device_get_name(device)));
}

// Mutter 51 consumes and destroys each event before reading the next one. The engine is
// shared by mice driving one seat. X and Y lookups must never advance its state twice.
std::optional<Point> motion(libinput_event_pointer* pointer) noexcept {
    auto* state = active.load();
    if (!state)
        return {};
    try {
        auto* event = libinput_event_pointer_get_base_event(pointer);
        if (libinput_event_get_type(event) != LIBINPUT_EVENT_POINTER_MOTION)
            return {};
        thread_local Input input(state->config);
        currentInput = &input;
        if (input.current == event)
            return input.delta;
        input.current = event;
        input.delta.reset();
        auto snapshot = state->snapshot.load();
        if (!snapshot)
            return {};
        auto* dev = libinput_event_get_device(event);
        auto it = input.devices.find(dev);
        if (it == input.devices.end())
            it = input.devices.emplace(dev, eligible(dev, state->config)).first;
        if (!it->second)
            return {};
        auto* source = libinput_device_get_user_data(dev);
        if (!source || state->api.deviceSeat(source) != snapshot->seat)
            return {};
        const auto& screens = snapshot->layout.screens;
        Point pos{screens.front().x, screens.front().y};
        if (screens.size() > 1) {
            Coords coords{};
            if (!state->api.query(snapshot->seat, nullptr, &coords, nullptr))
                return {};
            pos = {coords.x, coords.y};
        }
        Point raw{libinput_event_pointer_get_dx_unaccelerated(pointer),
                  libinput_event_pointer_get_dy_unaccelerated(pointer)};
        input.delta = input.processor.process(snapshot->layout, pos, raw);
        return input.delta;
    } catch (...) {
        return {};
    }
}
} // namespace
} // namespace winpointer4linux

extern "C" double libinput_event_pointer_get_dx(libinput_event_pointer* p) {
    static auto next = reinterpret_cast<decltype(&libinput_event_pointer_get_dx)>(
        dlsym(RTLD_NEXT, "libinput_event_pointer_get_dx"));
    if (auto d = winpointer4linux::motion(p))
        return d->x;
    return next(p);
}
extern "C" double libinput_event_pointer_get_dy(libinput_event_pointer* p) {
    static auto next = reinterpret_cast<decltype(&libinput_event_pointer_get_dy)>(
        dlsym(RTLD_NEXT, "libinput_event_pointer_get_dy"));
    if (auto d = winpointer4linux::motion(p))
        return d->y;
    return next(p);
}
extern "C" void libinput_event_destroy(libinput_event* event) {
    static auto next =
        reinterpret_cast<decltype(&libinput_event_destroy)>(dlsym(RTLD_NEXT, "libinput_event_destroy"));
    if (auto* input = winpointer4linux::currentInput; input && event) {
        if (input->current == event)
            input->current = nullptr;
        if (libinput_event_get_type(event) == LIBINPUT_EVENT_DEVICE_REMOVED)
            input->devices.erase(libinput_event_get_device(event));
    }
    next(event);
}
