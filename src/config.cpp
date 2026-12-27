#include "config.hpp"
#include <algorithm>
#include <cstdio>
#include <glib.h>
#include <stdexcept>

namespace winpointer4linux
{
Config Config::load()
{
	Config cfg;
	const auto file = std::string(g_get_user_config_dir()) + "/winpointer4linux/config.ini";
	g_autoptr(GKeyFile) k = g_key_file_new();
	g_autoptr(GError) error = nullptr;
	if (!g_key_file_load_from_file(k, file.c_str(), G_KEY_FILE_NONE, &error))
	{
		if (g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
			return cfg;
		throw std::runtime_error("Cannot load config.ini: " + std::string(error->message));
	}
	if (g_key_file_has_key(k, "pointer", "speed", nullptr))
	{
		g_autofree char* text = g_key_file_get_value(k, "pointer", "speed", nullptr);
		guint64 speed{};
		if (!text || !g_ascii_string_to_unsigned(g_strstrip(text), 10, 1, 20, &speed, nullptr))
			throw std::runtime_error("speed must be an integer from 1 to 20");
		cfg.settings.pointerSpeed = static_cast<uint8_t>(speed);
	}
	if (g_key_file_has_key(k, "pointer", "epp", nullptr))
	{
		cfg.settings.enhancePointerPrecision = g_key_file_get_boolean(k, "pointer", "epp", &error);
		if (error)
			throw std::runtime_error("expected epp=true or false");
	}
	auto ids = [&](const char* field, auto& result)
	{
		if (!g_key_file_has_key(k, "devices", field, nullptr))
			return;
		g_auto(GStrv) list = g_key_file_get_string_list(k, "devices", field, nullptr, nullptr);
		if (!list)
			throw std::runtime_error("invalid devices list");
		for (auto p = list; *p; ++p)
		{
			const std::string id = g_strstrip(*p);
			if (id.size() != 9 || id[4] != ':' ||
				id.find_first_not_of("abcdef0123456789:") != std::string::npos ||
				std::count(id.begin(), id.end(), ':') != 1)
				throw std::runtime_error("device IDs should look like 1234:abcd");
			result.push_back(id);
		}
	};
	ids("include", cfg.include);
	ids("exclude", cfg.exclude);
	return cfg;
}

DeviceInfo DeviceInfo::read(udev_device* dev, unsigned vendor, unsigned product, const char* name)
{
	auto prop = [&](const char* key) -> std::string_view
	{
		const char* value = udev_device_get_property_value(dev, key);
		return value ? value : "";
	};
	char id[10];
	std::snprintf(id, sizeof(id), "%04x:%04x", vendor & 0xffff, product & 0xffff);
	auto bus = std::string(prop("ID_BUS"));
	auto* parent = udev_device_get_parent_with_subsystem_devtype(dev, "input", nullptr);
	const char* bustype = parent ? udev_device_get_sysattr_value(parent, "id/bustype") : nullptr;
	if (bustype && std::string_view(bustype) == "0005")
		bus = "bluetooth";
	constexpr const char* otherTypes[] = {
		"ID_INPUT_TOUCHPAD",
		"ID_INPUT_TOUCHSCREEN",
		"ID_INPUT_TABLET",
		"ID_INPUT_POINTINGSTICK",
		"ID_INPUT_JOYSTICK",
		"ID_INPUT_TABLET_PAD",
	};
	bool other = std::ranges::any_of(otherTypes,
		[&](const char* key)
		{
			return prop(key) == "1";
		});
	const char* path = udev_device_get_syspath(dev);
	// Bluetooth HID devices can also be located below /devices/virtual/misc/uhid.
	if (path && std::string_view(path).starts_with("/sys/devices/virtual/input/"))
		other = true;
	return {id, bus, name ? name : "", prop("ID_INPUT_MOUSE") == "1", other};
}

bool DeviceFilter::accepts(const Config& cfg, const DeviceInfo& d)
{
	if (!d.mouse || d.other || (d.bus != "usb" && d.bus != "bluetooth"))
		return false;
	if (std::ranges::contains(cfg.exclude, d.id))
		return false;
	if (std::ranges::contains(cfg.include, d.id))
		return true;
	// The RS7 Air keyboard exposes a separate mouse interface for macros.
	if (d.id == "373b:1220" && d.name.starts_with("ATK RS7 Air"))
		return false;
	g_autofree char* name = g_ascii_strdown(d.name.c_str(), -1);
	for (auto term : {"touchpad", "trackpad", "keyboard", "virtual", "tablet", "trackpoint"})
		if (std::string_view(name).contains(term))
			return false;
	return true;
}
} // namespace winpointer4linux
