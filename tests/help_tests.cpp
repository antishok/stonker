#include "ui/help.hpp"
#include <cassert>
#include <map>
#include <iostream>
int main() {
    Advanced prefs;
    assert(prefs.tooltipDelay() == 500);
    int ms[] = {100, 250, 500, 750, 1000, -1};
    for (int i = 0; i < Advanced::limits[Advanced::Tooltip]; ++i) {
        prefs.options[Advanced::Tooltip] = i;
        std::map<std::string, std::string> saved;
        prefs.save([&](auto key, auto value) { saved[key] = value; });
        Advanced loaded;
        loaded.load([&](auto key, auto def) { return saved.count(key) ? saved[key] : def; });
        assert(loaded.tooltipDelay() == ms[i]);
    }
    prefs.load([](auto, auto) { return std::string("999"); });
    assert(prefs.tooltipDelay() == 500);
    help::Hover h;
    assert(!h.update("A", 123, 500));
    assert(!h.update("A", 622, 500));
    assert(h.update("A", 623, 500));
    assert(!h.update("B", 624, 500));
    assert(!h.update("", 1200, 500));
    assert(!h.update("B", 1201, 500));
    assert(!h.update("B", 5000, -1));
    for (auto s : help::automation)
        assert(s && *s);
    for (auto s : help::advanced)
        assert(s && *s);
    std::cout << "Tooltip coverage, timing and saved preferences passed.\n";
}
