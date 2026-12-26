// Isolated SDL client: compare native and adapted relative-motion delivery.
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 2;
    }
    auto* w = SDL_CreateWindow("Relative input test", 900, 650, SDL_WINDOW_BORDERLESS);
    if (!w) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 2;
    }
    auto* surface = SDL_GetWindowSurface(w);
    if (!surface || !SDL_UpdateWindowSurface(w)) {
        std::fprintf(stderr, "surface %s\n", SDL_GetError());
        return 2;
    }
    SDL_RaiseWindow(w);
    if (std::string(SDL_GetCurrentVideoDriver()) == "x11") {
        SDL_SetWindowPosition(w, 840, 400);
        SDL_Delay(300);
        SDL_PumpEvents();
        std::ofstream(std::string(getenv("HOME")) + "/relative-center") << "center";
        SDL_Delay(450);
        SDL_PumpEvents();
    }
    if (!SDL_SetWindowRelativeMouseMode(w, true))
        return 2;

    std::vector<std::pair<float, float>> received;
    const auto start = SDL_GetTicks();
    bool requested = false;
    while (SDL_GetTicks() - start < 4000 && received.size() < 6) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (requested && e.type == SDL_EVENT_MOUSE_MOTION &&
                (e.motion.xrel != 0 || e.motion.yrel != 0))
                received.emplace_back(e.motion.xrel, e.motion.yrel);
        }
        if (!requested && SDL_GetTicks() - start > 650 &&
            (SDL_GetWindowFlags(w) & SDL_WINDOW_INPUT_FOCUS)) {
            std::ofstream(std::string(getenv("HOME")) + "/relative-request") << "test";
            requested = true;
        }
        SDL_Delay(4);
    }
    std::fprintf(stderr, "requested=%d focus=%d\n", requested, SDL_GetKeyboardFocus() == w);
    std::printf("%s relative motion:", SDL_GetCurrentVideoDriver());
    for (auto [x, y] : received)
        std::printf(" (%g, %g)", x, y);
    std::puts("");
    SDL_SetWindowRelativeMouseMode(w, false);
    SDL_PumpEvents();
    SDL_Delay(100);
    SDL_DestroyWindow(w);
    SDL_Quit();
    auto close = [&](size_t a, size_t b) {
        return std::abs(received[a].first - received[b].first) < 0.02 &&
               std::abs(received[a].second - received[b].second) < 0.02;
    };
    return !(received.size() == 6 && close(2, 4) && close(3, 5) && received[2].first > 0 &&
             std::abs(received[2].second) < 0.02 && received[3].second > 0);
}
