#include "config.hpp"
#include "motion.hpp"
#include <cmath>
#include <gtest/gtest.h>

namespace winpointer4linux
{
namespace
{
const DisplayLayout pair{{{0, 0, 2048, 1152, 1.25}, {2048, 0, 1536, 960, 5. / 3}}};

TEST(Scale, MatchesGnomeProfiles)
{
	EXPECT_EQ(windows_pointer::displayDpiFromScale(1.25), 120);
	EXPECT_EQ(windows_pointer::displayDpiFromScale(1.6666666269302368), 160);
	EXPECT_EQ(pair.at({2048, 1}), &pair.screens[1]);
	EXPECT_EQ(pair.at({2048, 960}), nullptr);
}

TEST(Scale, CrossBothDirectionsAndAtSeam)
{
	auto a = pair.translate({2040, 100}, {20, 10}, pair.screens[0]);
	EXPECT_DOUBLE_EQ(a.x, 14);
	EXPECT_DOUBLE_EQ(a.y, 7);
	auto b = pair.translate({2054, 107}, {-20, -10}, pair.screens[1]);
	EXPECT_DOUBLE_EQ(b.x, -14);
	EXPECT_DOUBLE_EQ(b.y, -7);
	EXPECT_DOUBLE_EQ(pair.translate({2048, 1}, {-10, 0}, pair.screens[1]).x, -8);
}

TEST(Scale, NegativeOriginAndThreeDisplays)
{
	DisplayLayout l{{{-100, 0, 100, 100, 1}, {0, 0, 100, 100, 2}, {100, 0, 100, 100, 1.5}}};
	EXPECT_DOUBLE_EQ(l.translate({-10, 10}, {240, 0}, l.screens[0]).x, 130);
	EXPECT_DOUBLE_EQ(l.translate({120, 10}, {-240, 0}, l.screens[2]).x, -130);
}

TEST(Scale, VerticalAndGap)
{
	DisplayLayout l{{{0, -100, 100, 100, 1}, {20, 0, 100, 100, 2}}};
	EXPECT_DOUBLE_EQ(l.translate({30, -2}, {0, 6}, l.screens[0]).y, 4);
	EXPECT_DOUBLE_EQ(l.translate({15, -2}, {0, 6}, l.screens[0]).y, 6);
}

TEST(Motion, MatchesEverySpeedAndKeepsStateOnDisplaySwitch)
{
	for (uint8_t speed = 1; speed <= 20; ++speed)
		for (bool epp : {false, true})
		{
			MotionProcessor motion({speed, epp});
			windows_pointer::Engine engine({speed, epp});
			for (int i = 0; i < 2000; ++i)
			{
				const auto& s = pair.screens[(i / 3) % 2];
				windows_pointer::Motion m{i % 31 - 15, i % 17 - 8};
				const auto ref = engine.apply(m, windows_pointer::displayDpiFromScale(s.scale));
				const auto d = motion.process(pair, {s.x + 500, 500}, {double(m.x), double(m.y)});
				ASSERT_TRUE(d);
				EXPECT_NEAR(d->x * s.scale, ref.x, 1e-8);
				EXPECT_NEAR(d->y * s.scale, ref.y, 1e-8);
			}
		}
}

TEST(Motion, DeclinesMalformedInputAndUnsupportedPosition)
{
	MotionProcessor motion;
	EXPECT_FALSE(motion.process(pair, {0, 0}, {0.1, 0}));
	EXPECT_FALSE(motion.process(pair, {0, 0}, {NAN, 0}));
	EXPECT_FALSE(motion.process(pair, {0, 0}, {0, INFINITY}));
	EXPECT_FALSE(motion.process(pair, {-100, -100}, {2, 3}));
	EXPECT_FALSE(motion.process({}, {0, 0}, {2, 3}));
}

TEST(Motion, SlowMoveDoesNotLoseFraction)
{
	MotionProcessor m({6, false});
	EXPECT_DOUBLE_EQ(m.process(pair, {1, 1}, {1, 0})->x, 0);
	EXPECT_DOUBLE_EQ(m.process(pair, {1, 1}, {0, 0})->x, 0);
	EXPECT_DOUBLE_EQ(m.process(pair, {1, 1}, {1, 0})->x, 0.8);
}

TEST(Motion, NativeFallbackPreservesPendingFraction)
{
	MotionProcessor motion({6, false});
	const Point start{100, 100};
	const RawCounts raw{1, 0};
	const auto first = motion.process(pair, start, raw);
	ASSERT_TRUE(first);
	EXPECT_DOUBLE_EQ(first->x, 0);
	EXPECT_FALSE(motion.process(pair, start, {0.5, 0}));
	EXPECT_FALSE(motion.process(pair, {-1, -1}, raw));
	const auto second = motion.process(pair, start, raw);
	ASSERT_TRUE(second);
	EXPECT_DOUBLE_EQ(second->x, 0.8);
}

TEST(Devices, IncludeCannotOverrideDeviceClassOrBus)
{
	Config config;
	config.include = {"1234:abcd"};
	EXPECT_FALSE(DeviceFilter::accepts(config, {"1234:abcd", "usb", "Pad", true, true}));
	EXPECT_FALSE(DeviceFilter::accepts(config, {"1234:abcd", "usb", "Pen", false, false}));
	EXPECT_FALSE(DeviceFilter::accepts(config, {"1234:abcd", "i2c", "Mouse", true, false}));
}

TEST(Devices, AutomaticRulesAndOverrides)
{
	DeviceInfo mouse{"1234:abcd", "usb", "USB Mouse", true, false};
	EXPECT_TRUE(DeviceFilter::accepts({}, mouse));
	mouse.bus = "bluetooth";
	EXPECT_TRUE(DeviceFilter::accepts({}, mouse));
	Config c;
	c.exclude = {mouse.id};
	EXPECT_FALSE(DeviceFilter::accepts(c, mouse));
	mouse.bus = "i2c";
	EXPECT_FALSE(DeviceFilter::accepts({}, mouse));
	mouse.bus = "usb";
	mouse.other = true;
	EXPECT_FALSE(DeviceFilter::accepts({}, mouse));
	DeviceInfo keyboard{"373b:1220", "usb", "ATK RS7 Air Mouse", true, false};
	EXPECT_FALSE(DeviceFilter::accepts({}, keyboard));
	c.include = {keyboard.id};
	EXPECT_TRUE(DeviceFilter::accepts(c, keyboard));
	c.exclude = {keyboard.id};
	EXPECT_FALSE(DeviceFilter::accepts(c, keyboard));
}
} // namespace
} // namespace winpointer4linux
