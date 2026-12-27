#include "compatibility.hpp"
#include "config.hpp"
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace winpointer4linux;

namespace
{
struct Paths
{
	fs::path config = fs::path(g_get_user_config_dir()) / "winpointer4linux";
	fs::path prefix = fs::path(g_get_home_dir()) / ".local";
	fs::path executable = prefix / "bin/winpointer4linux";
	fs::path library = prefix / "lib/winpointer4linux/libwinpointer4linux-gnome.so";
	fs::path unit = fs::path(g_get_user_config_dir()) /
		"systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf";
	fs::path pending = config / "startup-pending";
	fs::path stamp = config / "tested-runtime";

	bool preloadable() const
	{
		return library.native().find_first_of(" :\t\n") == std::string::npos;
	}
};

constexpr char dropin[] =
	"# Managed by WinPointer4Linux. Retain the stock Ubuntu command on any preflight failure.\n"
	"[Service]\n"
	"ExecStart=\n"
	R"(ExecStart=/bin/sh -c 'if [ -x "$$1" ] && "$$1" --preflight; then )"
	R"(export LD_PRELOAD="$$2" WINPOINTER4LINUX_SESSION=1; fi; )"
	R"(exec /usr/bin/gnome-shell --mode=ubuntu' winpointer4linux )"
	R"("%h/.local/bin/winpointer4linux" )"
	R"("%h/.local/lib/winpointer4linux/libwinpointer4linux-gnome.so")"
	"\n";

std::string read(const fs::path& path)
{
	std::ifstream f(path);
	std::ostringstream out;
	out << f.rdbuf();
	return out.str();
}

void write(const fs::path& path, const std::string& data)
{
	fs::create_directories(path.parent_path());
	if (!g_file_set_contents(path.c_str(), data.c_str(), -1, nullptr))
		throw std::runtime_error("Cannot write " + path.string());
}

bool preflight(const Paths& paths)
{
	if (getenv("LD_PRELOAD") || !paths.preloadable())
		return false;
	const auto change = runtimeChange(read(paths.stamp), inspectRuntime(paths.library));
	if (!change.empty())
		throw std::runtime_error(change + ". Using native motion until re-tested and enabled");
	Config::load();
	// An incomplete previous start must never trap the user in a login loop.
	int fd = open(paths.pending.c_str(), O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL, 0600);
	if (fd < 0)
		return false;
	close(fd);
	return true;
}

bool runSystemctl(const char* args, char** output = nullptr)
{
	const auto command = std::string("/usr/bin/systemctl --user ") + args;
	int status{};
	return g_spawn_command_line_sync(command.c_str(), output, nullptr, &status, nullptr) &&
		g_spawn_check_wait_status(status, nullptr);
}

void reload()
{
	if (!runSystemctl("daemon-reload"))
		throw std::runtime_error("systemd user daemon-reload failed");
}

void setEnabled(const Paths& paths, bool enable)
{
	const bool existing = fs::exists(paths.unit);
	if (existing && read(paths.unit) != dropin)
		throw std::runtime_error("Refusing to overwrite a modified drop-in");
	if (enable)
	{
		Config::load();
		if (!fs::exists(paths.executable) || !fs::equivalent("/proc/self/exe", paths.executable))
			throw std::runtime_error("Run the installed ~/.local/bin/winpointer4linux");
		if (!paths.preloadable())
			throw std::runtime_error("Unsupported preload path");
		const auto verified = probeRuntime(paths.library);
		if (!existing)
			write(paths.unit, dropin);
		try
		{
			reload();
			// Keep the previous startup guards intact until systemd accepts the reload.
			write(paths.stamp, verified.fingerprint);
			fs::remove(paths.pending);
		}
		catch (...)
		{
			if (!existing)
				fs::remove(paths.unit);
			throw;
		}
	}
	else
	{
		fs::remove(paths.unit);
		fs::remove(paths.stamp);
		fs::remove(paths.pending);
		reload();
	}
	std::cout
		<< (enable ? "Enabled" : "Disabled")
		<< " for the next Ubuntu login. Current session unchanged.\n";
}

void devices(const Config& cfg)
{
	std::unique_ptr<udev, decltype(&udev_unref)> context(udev_new(), udev_unref);
	if (!context)
		throw std::runtime_error("udev unavailable");
	std::unique_ptr<udev_enumerate, decltype(&udev_enumerate_unref)> list(
		udev_enumerate_new(context.get()), udev_enumerate_unref);
	if (!list || udev_enumerate_add_match_subsystem(list.get(), "input") < 0 ||
		udev_enumerate_add_match_sysname(list.get(), "event*") < 0 ||
		udev_enumerate_scan_devices(list.get()) < 0)
		throw std::runtime_error("Cannot enumerate input devices");
	udev_list_entry* entry;
	udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(list.get()))
	{
		std::unique_ptr<udev_device, decltype(&udev_device_unref)> d(
			udev_device_new_from_syspath(context.get(), udev_list_entry_get_name(entry)),
			udev_device_unref);
		if (!d)
			continue;
		auto* p = udev_device_get_parent_with_subsystem_devtype(d.get(), "input", nullptr);
		if (p &&
			(udev_device_get_property_value(d.get(), "ID_INPUT_MOUSE") ||
				udev_device_get_property_value(d.get(), "ID_INPUT_TOUCHPAD")))
		{
			auto num = [&](const char* key)
			{
				const char* value = udev_device_get_sysattr_value(p, key);
				return value ? static_cast<unsigned>(std::strtoul(value, nullptr, 16)) : 0u;
			};
			auto info = DeviceInfo::read(d.get(), num("id/vendor"), num("id/product"),
				udev_device_get_sysattr_value(p, "name"));
			std::cout
				<< (DeviceFilter::accepts(cfg, info) ? "Windows " : "Native  ") << info.id << " "
				<< info.name << "\n";
		}
	}
}

bool libraryLoaded(const Paths& paths)
{
	g_autofree char* output = nullptr;
	guint64 pid{};
	if (!runSystemctl("show org.gnome.Shell@ubuntu.service --property=MainPID --value", &output) ||
		!output || !g_ascii_string_to_unsigned(g_strstrip(output), 10, 1, G_MAXINT, &pid, nullptr))
		return false;
	std::ifstream maps("/proc/" + std::to_string(pid) + "/maps");
	const auto suffix = " " + paths.library.string();
	const auto deleted = suffix + " (deleted)";
	for (std::string line; std::getline(maps, line);)
		if (line.ends_with(suffix) || line.ends_with(deleted))
			return true;
	return false;
}

void status(const Paths& paths, bool verbose = false)
{
	const bool enabled = fs::exists(paths.unit) && read(paths.unit) == dropin;
	const bool loaded = libraryLoaded(paths);
	std::cout
		<< "Ubuntu login: " << (enabled ? "configured" : "disabled")
		<< "\nRunning Shell: " << (loaded ? "library loaded" : "not detected") << "\n";
	if (fs::exists(paths.pending))
		std::cout << "Startup pending or failed. Next login defaults to native motion.\n";
	if (!enabled && !verbose)
		return;
	try
	{
		const auto current = inspectRuntime(paths.library);
		if (verbose)
			std::cout << current.fingerprint;
		else
			std::cout << current.packages;
		if (enabled)
		{
			const auto change = runtimeChange(read(paths.stamp), current);
			if (!change.empty())
				std::cout << change << ". Native fallback until re-tested and enabled.\n";
			else
				std::cout << "Runtime matches the tested installation.\n";
		}
	}
	catch (const std::exception& e)
	{
		std::cout << "Runtime unavailable: " << e.what() << ". Next login: native motion.\n";
	}
}
} // namespace

int main(int argc, char** argv)
try
{
	const Paths paths;
	const std::string_view command = argc == 2 ? argv[1] : "";
	if (command == "--preflight")
		return preflight(paths) ? 0 : 1;
	if (command == "check")
	{
		// An uninstalled build tests its sibling library, never the live user's copy.
		const auto self = fs::read_symlink("/proc/self/exe");
		const auto library = fs::exists(paths.executable) && fs::equivalent(self, paths.executable)
			? paths.library
			: self.parent_path() / paths.library.filename();
		std::cout << "Checking " << library << std::endl;
		const auto verified = probeRuntime(library);
		std::cout
			<< verified.packages << "GNOME compatibility check passed. No settings changed.\n";
	}
	else if (command == "enable" || command == "disable")
		setEnabled(paths, command == "enable");
	else if (command == "uninstall")
	{
		setEnabled(paths, false);
		fs::remove(paths.library.parent_path() / "check-gnome.sh");
		fs::remove(paths.library);
		fs::remove(paths.library.parent_path() / "LICENSE.windows-pointer-linux");
		fs::remove(paths.executable);
		std::cout << "Removed installed files. User configuration retained.\n";
	}
	else if (command == "status")
		status(paths);
	else if (command == "devices")
		devices(Config::load());
	else if (command == "doctor" || command == "config")
	{
		const auto cfg = Config::load();
		std::cout
			<< "Config: " << paths.config / "config.ini"
			<< "\nSpeed: " << int(cfg.settings.pointerSpeed) << "/20, EPP: "
			<< (cfg.settings.enhancePointerPrecision ? "on" : "off") << ", DPI: GNOME\n";
		if (command == "doctor")
		{
			status(paths, true);
			devices(cfg);
		}
	}
	else
	{
		std::cout
			<< "winpointer4linux {check|status|doctor|devices|config|enable|disable|uninstall}\n";
		return command == "--help" ? 0 : 2;
	}
	return 0;
}
catch (const std::exception& e)
{
	std::cerr << "WinPointer4Linux: " << e.what() << "\n";
	return 1;
}
