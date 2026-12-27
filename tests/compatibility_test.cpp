#include "compatibility.hpp"
#include <gtest/gtest.h>
#include <stdexcept>

namespace winpointer4linux
{
namespace
{
constexpr auto packages =
	"gnome-shell 51.0-2ubuntu3 installed\n"
	"libinput10 1.31.3-1ubuntu1 installed\n"
	"libmutter-51-0 1:51.1-1ubuntu1 installed\n";
constexpr auto service = "[Service]\nExecStart=/usr/bin/gnome-shell --mode=%i\n";

TEST(Compatibility, AcceptsGnome51IncludingDebianEpochs)
{
	EXPECT_NO_THROW(validatePackages(packages));
	EXPECT_NO_THROW(validateShellService(service));
}

TEST(Compatibility, RejectsOtherMajorsEvenWhenOldLibrariesRemain)
{
	for (const char* version : {"50.9", "52.0", "510.0", "51.alpha"})
	{
		std::string changed = packages;
		changed.replace(changed.find("51.0"), 4, version);
		EXPECT_THROW(validatePackages(changed), std::runtime_error);
	}
	std::string mismatch = packages;
	mismatch.replace(mismatch.find("51.1"), 4, "52.0");
	EXPECT_THROW(validatePackages(mismatch), std::runtime_error);
}

TEST(Compatibility, RequiresFullyInstalledPackages)
{
	EXPECT_THROW(validatePackages("gnome-shell 51.0 installed\n"), std::runtime_error);
	std::string incomplete = packages;
	incomplete.replace(incomplete.find("installed"), 9, "unpacked");
	EXPECT_THROW(validatePackages(incomplete), std::runtime_error);
}

TEST(Compatibility, ChecksOnlyActiveServiceCommand)
{
	EXPECT_THROW(validateShellService("[Service]\n#ExecStart=/usr/bin/gnome-shell --mode=%i\n"),
		std::runtime_error);
	EXPECT_THROW(validateShellService("[Unit]\nExecStart=/usr/bin/gnome-shell --mode=%i\n"),
		std::runtime_error);
	EXPECT_THROW(validateShellService("[Service]\nExecStart=/usr/bin/gnome-shell --new\n"),
		std::runtime_error);
	EXPECT_THROW(
		validateShellService(std::string(service) + "ExecStart=/other\n"), std::runtime_error);
	EXPECT_THROW(validateShellService(std::string(service) + "ExecStart =\n"), std::runtime_error);
}

TEST(Compatibility, IdentifiesChangedComponentsAndRejectsOldRecords)
{
	const Runtime current{packages,
		std::string("winpointer4linux-runtime-v2\n") + packages +
			"/usr/bin/gnome-shell 1 2 3 4 digest\n"};
	EXPECT_TRUE(runtimeChange(current.fingerprint, current).empty());
	EXPECT_FALSE(runtimeChange("", current).empty());
	EXPECT_FALSE(runtimeChange("old record", current).empty());
	auto old = current.fingerprint;
	old.replace(old.find("51.0"), 4, "51.1");
	EXPECT_TRUE(runtimeChange(old, current).contains("gnome-shell"));
	old = current.fingerprint;
	old.replace(old.find("digest"), 6, "oldsum");
	EXPECT_TRUE(runtimeChange(old, current).contains("/usr/bin/gnome-shell"));
}
} // namespace
} // namespace winpointer4linux
