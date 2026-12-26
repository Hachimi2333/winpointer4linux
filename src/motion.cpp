#include "motion.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace winpointer4linux {
bool Screen::contains(Point p) const {
    return x <= p.x && p.x < x + width && y <= p.y && p.y < y + height;
}
const Screen* DisplayLayout::at(Point p) const {
    for (const auto& s : screens)
        if (s.contains(p))
            return &s;
    return nullptr;
}

Point DisplayLayout::translate(Point start, Point pixels, const Screen& first) const {
    // Split the physical output, never the input report. Mutter still handles barriers and gaps.
    auto edge = [](double p, double delta, double lo, double size) {
        if (delta == 0)
            return std::numeric_limits<double>::infinity();
        return ((delta > 0 ? lo + size : lo) - p) / delta;
    };
    auto pos = start;
    const Screen* view = &first;
    for (size_t i = 0; i < screens.size(); ++i) {
        const double dx = pixels.x / view->scale, dy = pixels.y / view->scale;
        const double tx = edge(pos.x, dx, view->x, view->width);
        const double ty = edge(pos.y, dy, view->y, view->height);
        const double t = std::clamp(std::min(tx, ty), 0., 1.);
        if (t >= 1 || i + 1 == screens.size())
            return {pos.x - start.x + dx, pos.y - start.y + dy};
        Point end{pos.x + t * dx, pos.y + t * dy};
        if (tx <= ty)
            end.x = dx > 0 ? view->x + view->width : view->x;
        if (ty <= tx)
            end.y = dy > 0 ? view->y + view->height : view->y;
        const auto* next = at({std::nextafter(end.x, end.x + dx), std::nextafter(end.y, end.y + dy)});
        if (!next || next == view)
            return {pos.x - start.x + dx, pos.y - start.y + dy};
        pos = end;
        pixels = {pixels.x * (1 - t), pixels.y * (1 - t)};
        view = next;
    }
    return {};
}

std::optional<Point> MotionProcessor::process(const DisplayLayout& layout, Point start, Point raw) {
    const auto* view = layout.at(start);
    auto count = [](double d) { return std::abs(d) <= 2147483647. && std::trunc(d) == d; };
    if (!view || !count(raw.x) || !count(raw.y))
        return std::nullopt;
    const auto delta = engine.apply({static_cast<int>(raw.x), static_cast<int>(raw.y)},
                                    windows_pointer::displayDpiFromScale(view->scale));
    return layout.translate(start, {double(delta.x), double(delta.y)}, *view);
}
} // namespace winpointer4linux
