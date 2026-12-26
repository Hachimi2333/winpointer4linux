#pragma once
#include <libudev.h>
#include <string>
#include <string_view>
#include <vector>
#include <windows_pointer/engine.hpp>

namespace winpointer4linux {
struct Config {
    windows_pointer::Settings settings{};
    std::vector<std::string> include, exclude;
    static Config load();
};
struct DeviceInfo {
    std::string id, bus, name;
    bool mouse, other;
    static DeviceInfo read(udev_device* dev, unsigned vendor, unsigned product, const char* name);
};
struct DeviceFilter {
    static bool accepts(const Config& config, const DeviceInfo& device);
};
} // namespace winpointer4linux
