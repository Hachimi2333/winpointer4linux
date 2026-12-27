#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace winpointer4linux
{
struct Runtime
{
	std::string packages;
	std::string fingerprint;
};

void validatePackages(std::string_view packages);
void validateShellService(std::string_view unit);
std::string runtimeChange(std::string_view previous, const Runtime& current);
Runtime inspectRuntime(const std::filesystem::path& library);
Runtime probeRuntime(const std::filesystem::path& library);
} // namespace winpointer4linux
