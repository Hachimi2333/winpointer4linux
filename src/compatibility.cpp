#include "compatibility.hpp"
#include <glib.h>
#include <map>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace winpointer4linux
{
namespace
{
constexpr auto servicePath = "/usr/lib/systemd/user/org.gnome.Shell@.service";
constexpr std::string_view header = "winpointer4linux-runtime-v2\n";

std::string packageVersions()
{
	constexpr auto command =
		"/usr/bin/dpkg-query -W -f='${Package} ${Version} ${db:Status-Status}\\n' "
		"gnome-shell:amd64 libmutter-51-0:amd64 libinput10:amd64";
	g_autofree char* output = nullptr;
	int status{};
	if (!g_spawn_command_line_sync(command, &output, nullptr, &status, nullptr) || !output)
		throw std::runtime_error("Cannot query installed GNOME packages");
	// dpkg may return partial results, e.g. after the old Mutter ABI was removed.
	validatePackages(output);
	if (!g_spawn_check_wait_status(status, nullptr))
		throw std::runtime_error("Incomplete GNOME package query");
	return output;
}

void recordFile(std::ostringstream& out, const fs::path& path)
{
	struct stat info{};
	if (stat(path.c_str(), &info) || !S_ISREG(info.st_mode))
		throw std::runtime_error("Missing runtime file: " + path.string());
	g_autofree char* contents = nullptr;
	gsize size{};
	if (!g_file_get_contents(path.c_str(), &contents, &size, nullptr))
		throw std::runtime_error("Cannot read runtime file: " + path.string());
	if (path == servicePath)
		validateShellService({contents, size});
	g_autofree char* digest = g_compute_checksum_for_data(
		G_CHECKSUM_SHA256, reinterpret_cast<const guchar*>(contents), size);
	out << path.string() << ' ' << info.st_ino << ' ' << info.st_size << ' ' << info.st_mtim.tv_sec
		<< ' ' << info.st_mtim.tv_nsec << ' ' << digest << '\n';
}
} // namespace

void validatePackages(std::string_view packages)
{
	std::istringstream lines{std::string(packages)};
	std::map<std::string, std::string> installed;
	std::string name, version, status;
	while (lines >> name >> version >> status)
		if (status == "installed")
			installed[name] = version;

	for (const std::string package : {"gnome-shell", "libmutter-51-0", "libinput10"})
	{
		const auto it = installed.find(package);
		if (it == installed.end())
			throw std::runtime_error("Required amd64 package is missing: " + package);
		if (package == "libinput10")
			continue; // Check the libinput SONAME and actual bindings in the isolated Shell.
		std::string_view upstream = it->second;
		if (const auto epoch = upstream.find(':'); epoch != std::string_view::npos)
			upstream.remove_prefix(epoch + 1);
		if (!upstream.starts_with("51.") || upstream.size() < 4 || !g_ascii_isdigit(upstream[3]))
			throw std::runtime_error(
				"Unsupported " + package + " " + it->second + " (expected GNOME 51.x)");
	}
}

void validateShellService(std::string_view unit)
{
	std::istringstream lines{std::string(unit)};
	bool service = false;
	bool found = false;
	for (std::string line; std::getline(lines, line);)
	{
		const std::string_view text = g_strstrip(line.data());
		if (text.starts_with('['))
			service = text == "[Service]";
		const auto key = text.substr(0, text.find_first_of(" \t="));
		if (!service || key != "ExecStart")
			continue;
		if (found || text != "ExecStart=/usr/bin/gnome-shell --mode=%i")
			throw std::runtime_error("Unexpected GNOME Shell service command");
		found = true;
	}
	if (!found)
		throw std::runtime_error("GNOME Shell service command missing");
}

std::string runtimeChange(std::string_view previous, const Runtime& current)
{
	if (previous == current.fingerprint)
		return {};
	if (!previous.starts_with(header))
		return "Missing or outdated tested-runtime record";
	std::istringstream saved{std::string(previous)};
	std::istringstream now{current.fingerprint};
	std::string old;
	for (std::string line; std::getline(now, line);)
	{
		if (!std::getline(saved, old) || old != line)
			return "Runtime changed: " + line.substr(0, line.find(' '));
	}
	return "Unexpected data in tested-runtime";
}

Runtime inspectRuntime(const fs::path& library)
{
	const auto packages = packageVersions();
	const fs::path files[] = {
		servicePath,
		"/usr/share/gnome-shell/modes/ubuntu.json",
		"/usr/bin/gnome-shell",
		"/usr/lib/gnome-shell/libshell-51.so",
		"/usr/lib/x86_64-linux-gnu/libmutter-51.so.0",
		"/usr/lib/x86_64-linux-gnu/mutter-51/libmutter-clutter-51.so.0",
		"/usr/lib/x86_64-linux-gnu/libinput.so.10",
		library,
	};
	std::ostringstream out;
	out << header << packages;
	for (const auto& file : files)
		recordFile(out, file);
	return {packages, out.str()};
}

Runtime probeRuntime(const fs::path& library)
{
	const auto before = inspectRuntime(library);
	const auto script = library.parent_path() / "check-gnome.sh";
	g_autofree char* quotedScript = g_shell_quote(script.c_str());
	g_autofree char* quotedLibrary = g_shell_quote(library.c_str());
	const auto command = std::string("/bin/bash ") + quotedScript + " " + quotedLibrary;
	g_autofree char* report = nullptr;
	int status{};
	if (!g_spawn_command_line_sync(command.c_str(), &report, nullptr, &status, nullptr) ||
		!g_spawn_check_wait_status(status, nullptr) || g_strcmp0(report, "GNOME-51-OK\n") != 0)
		throw std::runtime_error("Isolated GNOME compatibility check failed");
	const auto after = inspectRuntime(library);
	if (before.fingerprint != after.fingerprint)
		throw std::runtime_error("Runtime changed during the check. Retry after the upgrade");
	return after;
}
} // namespace winpointer4linux
