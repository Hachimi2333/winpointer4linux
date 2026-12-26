#include "config.hpp"
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace winpointer4linux;
namespace {
const fs::path home = g_get_home_dir();
const fs::path config = fs::path(g_get_user_config_dir()) / "winpointer4linux";
const fs::path prefix = home / ".local";
const fs::path executable = prefix / "bin/winpointer4linux";
const fs::path library = prefix / "lib/winpointer4linux/libwinpointer4linux-gnome.so";
const fs::path unit = fs::path(g_get_user_config_dir()) /
                      "systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf";
const fs::path pending = config / "startup-pending";
const fs::path stamp = config / "tested-runtime";
const char* dropin =
    R"unit(# Managed by WinPointer4Linux. Retain the stock Ubuntu command on any preflight failure.
[Service]
ExecStart=
ExecStart=/bin/sh -c 'if [ -x "$$1" ] && "$$1" --preflight; then export LD_PRELOAD="$$2" WINPOINTER4LINUX_SESSION=1; fi; exec /usr/bin/gnome-shell --mode=ubuntu' winpointer4linux "%h/.local/bin/winpointer4linux" "%h/.local/lib/winpointer4linux/libwinpointer4linux-gnome.so"
)unit";

std::string read(const fs::path& path) {
    std::ifstream f(path);
    std::ostringstream out;
    out << f.rdbuf();
    return out.str();
}

void write(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    if (!g_file_set_contents(path.c_str(), data.c_str(), -1, nullptr))
        throw std::runtime_error("Cannot write " + path.string());
}

std::string runtime() {
    std::ostringstream out;
    for (const fs::path& path :
         std::vector<fs::path>{"/usr/bin/gnome-shell", "/usr/lib/gnome-shell/libshell-51.so",
                               "/usr/lib/x86_64-linux-gnu/libmutter-51.so.0",
                               "/usr/lib/x86_64-linux-gnu/mutter-51/libmutter-clutter-51.so.0",
                               "/usr/lib/x86_64-linux-gnu/libinput.so.10", library}) {
        struct stat s{};
        if (stat(path.c_str(), &s))
            throw std::runtime_error("Missing runtime: " + path.string());
        out << path << ' ' << s.st_ino << ' ' << s.st_size << ' ' << s.st_mtim.tv_sec << ' '
            << s.st_mtim.tv_nsec << '\n';
    }
    return out.str();
}

bool preflight() {
    if (getenv("LD_PRELOAD") || !fs::exists(stamp) || read(stamp) != runtime() ||
        library.string().find_first_of(" :\t\n") != std::string::npos)
        return false;
    Config::load();
    // An incomplete previous start must never trap the user in a login loop.
    int fd = open(pending.c_str(), O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
        return false;
    close(fd);
    return true;
}

void reload() {
    if (std::system("/usr/bin/systemctl --user daemon-reload") != 0)
        throw std::runtime_error("systemd user daemon-reload failed");
}

void setEnabled(bool enable) {
    if (fs::exists(unit) && read(unit) != dropin)
        throw std::runtime_error("Refusing to overwrite a modified drop-in");
    if (enable) {
        Config::load();
        if (!fs::exists(executable) || !fs::equivalent("/proc/self/exe", executable))
            throw std::runtime_error("Run the installed ~/.local/bin/winpointer4linux");
        if (library.string().find_first_of(" :\t\n") != std::string::npos)
            throw std::runtime_error("Unsupported preload path");
        const auto service = read("/usr/lib/systemd/user/org.gnome.Shell@.service");
        if (!service.contains("ExecStart=/usr/bin/gnome-shell --mode=%i\n"))
            throw std::runtime_error("Unknown Ubuntu Shell service command");
        const bool existing = fs::exists(unit);
        write(stamp, runtime());
        fs::remove(pending);
        write(unit, dropin);
        try {
            reload();
        } catch (...) {
            if (!existing)
                fs::remove(unit);
            throw;
        }
    } else {
        fs::remove(unit);
        fs::remove(stamp);
        fs::remove(pending);
        reload();
    }
    std::cout << (enable ? "Enabled" : "Disabled")
              << " for the next Ubuntu login. Current session unchanged.\n";
}

void devices(const Config& cfg) {
    auto* context = udev_new();
    if (!context)
        throw std::runtime_error("udev unavailable");
    auto* list = udev_enumerate_new(context);
    udev_enumerate_add_match_subsystem(list, "input");
    udev_enumerate_add_match_sysname(list, "event*");
    udev_enumerate_scan_devices(list);
    udev_list_entry* entry;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(list)) {
        auto* d = udev_device_new_from_syspath(context, udev_list_entry_get_name(entry));
        if (!d)
            continue;
        auto* p = udev_device_get_parent_with_subsystem_devtype(d, "input", nullptr);
        if (p && (udev_device_get_property_value(d, "ID_INPUT_MOUSE") ||
                  udev_device_get_property_value(d, "ID_INPUT_TOUCHPAD"))) {
            auto num = [&](const char* key) {
                const char* value = udev_device_get_sysattr_value(p, key);
                return value ? static_cast<unsigned>(std::strtoul(value, nullptr, 16)) : 0u;
            };
            auto info = DeviceInfo::read(d, num("id/vendor"), num("id/product"),
                                         udev_device_get_sysattr_value(p, "name"));
            std::cout << (DeviceFilter::accepts(cfg, info) ? "Windows " : "Native  ") << info.id << " "
                      << info.name << "\n";
        }
        udev_device_unref(d);
    }
    udev_enumerate_unref(list);
    udev_unref(context);
}

void status() {
    const bool enabled = fs::exists(unit) && read(unit) == dropin;
    bool loaded = false;
    auto* cmd = popen(
        "/usr/bin/systemctl --user show org.gnome.Shell@ubuntu.service --property=MainPID --value", "r");
    if (cmd) {
        long pid{};
        if (fscanf(cmd, "%ld", &pid) == 1 && pid > 0)
            loaded = read("/proc/" + std::to_string(pid) + "/maps").contains(library.string());
        pclose(cmd);
    }
    std::cout << "Ubuntu login: " << (enabled ? "configured" : "disabled")
              << "\nRunning Shell: " << (loaded ? "library loaded" : "not detected") << "\n";
    if (fs::exists(pending))
        std::cout << "Startup pending or failed. Next login defaults to native motion.\n";
    if (enabled && read(stamp) != runtime())
        std::cout << "Runtime changed. Native fallback until re-tested and enabled.\n";
}
} // namespace

int main(int argc, char** argv) try {
    const std::string_view command = argc == 2 ? argv[1] : "";
    if (command == "--preflight")
        return preflight() ? 0 : 1;
    if (command == "enable" || command == "disable")
        setEnabled(command == "enable");
    else if (command == "uninstall") {
        setEnabled(false);
        fs::remove(library);
        fs::remove(library.parent_path() / "LICENSE.windows-pointer-linux");
        fs::remove(executable);
        std::cout << "Removed installed files. User configuration retained.\n";
    } else if (command == "status")
        status();
    else if (command == "devices")
        devices(Config::load());
    else if (command == "doctor" || command == "config") {
        const auto cfg = Config::load();
        std::cout << "Config: " << config / "config.ini" << "\nSpeed: " << int(cfg.settings.pointerSpeed)
                  << "/20, EPP: " << (cfg.settings.enhancePointerPrecision ? "on" : "off")
                  << ", DPI: GNOME\n";
        if (command == "doctor") {
            status();
            devices(cfg);
            std::cout << runtime();
        }
    } else {
        std::cout << "winpointer4linux {status|doctor|devices|config|enable|disable|uninstall}\n";
        return command == "--help" ? 0 : 2;
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << "WinPointer4Linux: " << e.what() << "\n";
    return 1;
}
