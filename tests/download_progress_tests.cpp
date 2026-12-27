#include "ui/download_progress.hpp"
#include "config/preferences.hpp"
#include <cassert>
#include <map>
#include <iostream>

int main() {
    Preferences prefs;
    std::map<std::string,std::string> ini;
    auto load = [&](std::string key, std::string fallback) {
        return ini.count(key) ? ini[key] : fallback;
    };
    prefs.load(load);
    assert(!prefs.skipSizeOnly);
    auto draft = prefs;
    draft.toggle(88);
    assert(draft.skipSizeOnly && !prefs.skipSizeOnly && !draft.stopAfterTrade);
    draft.save([&](std::string k, std::string v){ ini[k] = v; });
    prefs.load(load);
    assert(prefs.skipSizeOnly);
    prefs.toggle(88);
    assert(!prefs.skipSizeOnly);

    using namespace download_progress;
    assert(value(true, false, 0) == starting);
    assert(value(true, false, 42) == 42);
    assert(value(true, false, 103) == 100);
    assert(value(false, false, 100) == hidden);
    assert(value(false, false, 29) == hidden);
    assert(value(true, true, 43) == hidden);
    assert(target(hidden, 1, 2) == 0);
    assert(target(starting, 1, 2) == 1);
    assert(target(45, 0, 2) == 2);
    assert(target(45, 0, 0) == 0);
    std::cout << "Download progress and preferences passed\n";
}
