#pragma once
#include <algorithm>

namespace download_progress {
constexpr int hidden = -1, starting = 0;
inline int value(bool busy, bool error, int percent) {
    return !busy || error ? hidden : std::clamp(percent, starting, 100);
}
template<class Window>
Window target(int progress, Window recorder, Window main) {
    return progress == hidden ? Window{} : recorder ? recorder : main;
}
}
