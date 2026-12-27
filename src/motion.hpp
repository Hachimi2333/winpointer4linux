#pragma once
#include <optional>
#include <vector>
#include <windows_pointer/engine.hpp>

namespace winpointer4linux
{
struct Point
{
	double x, y;
};

// libinput returns doubles. Validate them before converting to integer device counts.
struct RawCounts
{
	double x, y;
};

struct Screen
{
	double x, y, width, height, scale;
	bool contains(Point p) const;
};

struct DisplayLayout
{
	std::vector<Screen> screens;
	const Screen* at(Point p) const;
	Point translate(Point start, Point pixels, const Screen& first) const;
};

class MotionProcessor
{
	windows_pointer::Engine engine;

public:
	explicit MotionProcessor(windows_pointer::Settings settings = {}) : engine(settings)
	{
	}

	std::optional<Point> process(const DisplayLayout& layout, Point start, RawCounts raw);
};
} // namespace winpointer4linux
