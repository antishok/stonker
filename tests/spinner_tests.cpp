#include "ui/spinner.hpp"
#include <cassert>
#include <map>
#include "config/preferences.hpp"
#include <iostream>
int main() {
    assert(stepped("100", false, false, 1, 1) == "101");
    assert(stepped("100", false, false, -1, 10) == "90");
    assert(stepped("100.50", false, true, 1, 10) == "110.50");
    assert(stepped("", false, false, 1, 10) == "10");
    assert(stepped("1", false, false, -1, 1) == "1");
    assert(stepped("1000000", false, false, 1, 1) == "1000000");
    assert(stepped("9.99", true, false, 1, 1) == "10.00");
    assert(stepped("10", true, false, -1, 10) == "9.90");
    assert(stepped(".6255", true, false, -1, 1) == "0.6155");
    assert(stepped("0.01", true, false, -1, 1) == "0.01");
    for (std::string bad : {"12.3.4", "-1", "abc", "9.12345", "9999999999999999999999"})
        assert(stepped(bad, true, false, 1, 10) == bad);
    std::string px = "100.01";
    for (int i = 0; i < 10000; i++)
        px = stepped(px, true, false, 1, 1);
    assert(px == "200.01");
    for (int i = 0; i < 1000; i++)
        px = stepped(px, true, false, -1, 10);
    assert(px == "100.01");
    Advanced a;
    assert(a.modifier(false, false) == 0 && a.modifier(true, false) == 1 &&
           a.modifier(false, true) == 2 && a.modifier(true, true) == 2);
    for (int mod = 0; mod < 3; mod++) {
        int step = mod == 0 ? 1 : mod == 1 ? 10 : 100;
        assert(a.step(true, mod) == step && a.step(false, mod) == step);
    }
    assert(stepped("50", false, false, 1, a.step(false, 2)) == "150");
    assert(stepped("4.32", true, false, -1, a.step(true, 2)) == "3.32");
    assert(a.parse(".01", true) == 1 && a.parse("1.5", true) == 150 && a.parse("12", true) == 1200);
    for (auto bad : {"", "0", "1.2.3", "0.001", "1.", "-1", "10000.01"})
        assert(!a.parse(bad, true));
    assert(!a.parse("1.5", false) && !a.parse("1000001", false));
    for (bool mouse : {true, false}) {
        SpinHold hold;
        hold.begin(7, -1, mouse, 100, a);
        assert(!hold.due(499, a) && hold.due(500, a) && hold.next == 642);
        assert(!hold.due(641, a) && hold.due(642, a));
        assert(hold.due(1100, a) && hold.next < 1242);
        assert(hold.due(4000, a) && hold.next == 4040);
        assert(hold.due(9000, a) && !hold.due(9001, a));
        hold = {};
        assert(!hold.due(10000, a));
    }
    for (int delay = 0; delay < Advanced::limits[Advanced::Delay]; delay++) {
        a.options[Advanced::Delay] = delay;
        int prev = a.interval(0);
        for (int t = 0; t <= 10000; t += 10) {
            int current = a.interval(t);
            assert(current <= prev && current >= 40);
            prev = current;
        }
        assert(a.interval(a.delay()) == 142 && a.interval(a.delay() + 3500) == 40);
    }
    a.steps = {2, 5, 25, 3, 12, 75};
    a.options = {4, 1, 0, 1, 0, 2, 0, 1};
    Preferences original, loaded;
    original.advanced = a;
    std::map<std::string, std::string> ini;
    original.save([&](auto key, auto val) { ini[key] = val; });
    auto read = [&](std::string k, std::string d) { return ini.count(k) ? ini.at(k) : d; };
    ini["holdRepeat"] = "0";
    ini["holdRamp"] = "0";
    ini["holdPeak"] = "4";
    loaded.load(read);
    assert(loaded.advanced.interval(5000) == 40);
    assert(loaded.advanced.options == a.options && loaded.advanced.steps == a.steps);
    assert(stepped("10", true, false, 1, loaded.advanced.step(true, 2)) == "10.75");
    ini["priceCtrl"] = "0.001";
    ini["holdDelay"] = "999";
    loaded.load(read);
    assert(loaded.advanced.delay() == 400 && loaded.advanced.step(true, 2) == 100);
    std::cout
        << "Spinner modifiers, acceleration, precision, custom steps and settings checks passed.\n";
}
