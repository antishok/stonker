#include "ui/order_details.hpp"
#include "trading/presets.hpp"
#include "ui/layout.hpp"
#include "config/preferences.hpp"
#include "ui/ticket_tools.hpp"
#include <cassert>
#include <iostream>
int main() {
    {
        Row r;
        r.id = 7;
        r.client = Engine::client;
        r.route = "SMART";
        r.limit = 4.97;
        r.avg = 4.94;
        r.qty = r.filled = 200;
        r.left = 0;
        r.feeShares = 200; r.fees = 1.23;
        r.done = true;
        auto measure = [](const string &text) { return int(text.size()) * 7; };
        const string first = "Avg 4.94  Fee $1.23  Filled 200  Left 0  SMART";
        const string full = first + "  Limit 4.97";
        assert(orderDetails(r, measure(full), measure) == full);
        assert(orderDetails(r, measure(full) - 1, measure) == first);
        assert(orderDetails(r, measure(first), measure) == first);
        assert(orderDetails(r, measure(first) - 1, measure) == "Avg 4.94  Fee $1.23  Filled 200  Left 0");
        for (int w = MinW; w < 1600; ++w) {
            int width = Layout{w, MinH}.ordersW();
            if (width >= 720)
                continue;
            for (int scale : {5, 7, 9, 11}) {
                auto pixels = [=](const string &s) { return int(s.size()) * scale; };
                auto text = orderDetails(r, width, pixels);
                assert(text.find("Avg 4.94") == 0 && pixels(text) <= width);
                assert((text == full) == (pixels(full) <= width));
                assert((text.find("SMART") != string::npos) == (pixels(first) <= width));
            }
        }
        r.done = false;
        r.left = r.filled = 100;
        const string partial = "Avg 4.94  Fee $1.23  Filled 100  Left 100  Limit 4.97  SMART";
        assert(orderDetails(r, measure(partial) + 66, measure) == partial);
        assert(orderDetails(r, measure(partial) + 65, measure) == partial.substr(0, partial.size()-7));
        r.client = 99;
        assert(orderDetails(r, measure(partial), measure) == partial);
        r.avg = NAN;
        r.feeShares = 0;
        r.left = 200;
        r.filled = 0;
        assert(orderDetails(r, 330, measure) == "Limit 4.97  Filled 0  Left 200  SMART");
    }
    for (unsigned key = 0; key < 256; ++key) {
        bool letter = (key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z');
        assert(startsTicker(key, false, false, false) == letter);
        assert(!startsTicker(key, true, false, false));
        assert(!startsTicker(key, false, true, false));
        assert(!startsTicker(key, false, false, true));
    }
    assert(!startsTicker(0x05d0, false, false, false));
    Preferences pref;
    map<string, string> ini;
    auto read = [&](string key, string def) { return ini.count(key) ? ini.at(key) : def; };
    pref.load(read);
    assert(pref.connect && pref.restore && pref.tray && !pref.minimized && !pref.top && !pref.arm &&
           pref.deadline(500) == 3500);
    assert(!pref.stopAfterTrade);
    pref.toggle(84);
    pref.toggle(72);
    pref.toggle(73);
    pref.toggle(74);
    assert(pref.arm && pref.connect && pref.restore);
    pref.toggle(75);
    pref.toggle(76);
    pref.toggle(77);
    pref.timeout = 0;
    pref.save([&](string key, string v) { ini[key] = v; });
    Preferences loaded;
    loaded.load(read);
    assert(loaded.stopAfterTrade && loaded.arm && loaded.minimized && loaded.top && !loaded.tray &&
           loaded.deadline(500) == UINT64_MAX);
    loaded.toggle(73);
    assert(!loaded.restore && !loaded.arm);
    ini["connectOnStartup"] = "0";
    ini["tickerTimeout"] = "bad";
    loaded.load(read);
    assert(!loaded.arm && loaded.timeout == 3);
    Advanced options;
    assert(options.showPosition(true) && options.showOrder(true, "ABC", "XYZ"));
    assert(options.focusField() == 0 && options.options[Advanced::Complete]);
    options.options[Advanced::Focus] = 1;
    assert(options.focusField() == 1);
    options.options[Advanced::Focus] = 2;
    assert(options.focusField() == 7);
    options.options[Advanced::Closed] = 0;
    assert(options.showPosition(false) && !options.showPosition(true));
    for (int mode = 0; mode < 3; mode++) {
        options.options[Advanced::History] = mode;
        assert(options.showOrder(false, "ABC", "XYZ") && options.showOrder(false, "ABC", ""));
        assert(options.showOrder(true, "XYZ", "XYZ") == (mode != 2));
        assert(options.showOrder(true, "ABC", "XYZ") == (mode == 0));
    }
    StartupArm launch;
    assert(!launch.consume(1, 100, true, true));
    launch.begin(1, 100);
    assert(!launch.consume(1, 150, true, false));
    assert(launch.consume(1, 250, true, true));
    assert(!launch.consume(1, 350, true, true));
    launch.begin(2, 100);
    assert(!launch.consume(2, 200, false, true));
    assert(!launch.consume(2, 300, true, true));
    launch.begin(3, 100);
    assert(!launch.consume(4, 200, true, true));
    launch.begin(5, 100);
    assert(!launch.consume(5, 30100, true, true));
    launch.begin(6, 100);
    launch.cancel();
    assert(!launch.consume(6, 200, true, true));
    SettingsWheel wheel;
    assert(wheel.steps(SettingsArea::Editor, -60) == 0);
    assert(wheel.steps(SettingsArea::List, -60) == 0);
    assert(wheel.steps(SettingsArea::List, -60) == 1);
    assert(wheel.steps(SettingsArea::Editor, 240) == -2);
    assert(wheel.steps(SettingsArea::Neither, -120) == 0);
    Recent h;
    for (int i = 0; i <= 20; ++i)
        h.remember("A" + to_string(i));
    assert(h.items.size() == 20 && h.complete("A0") == "A0" && h.items.back() == "A1");
    h.remember("A1");
    assert(h.items.size() == 20 && h.complete("A") == "A1");
    h.remember("TSLA");
    h.remember("TSM");
    assert((h.matches("TS") == vector<string>{"TSM", "TSLA"}));
    assert(h.matches("") == h.items && h.matches("ZZ").empty());
    assert(h.matches("TSL").size() == 1 && h.matches("TSL").front() == "TSLA");
    assert(h.complete("TS") == "TSM" && h.complete("TSL") == "TSLA");
    h.remember("T");
    assert(h.complete("T") == "T" && h.complete("TSX") == "TSX");
    assert((destinations("SMART,ARCA,ISLAND,BATS,IEX,BATS", "ARCA") ==
            vector<string>{"ISLAND", "ARCA", "BATS", "IEX", "SMART"}));
    Engine e;
    e.synced = e.positions = e.orders = e.history = e.subscribed = true;
    e.next = 42;
    e.type = 1;
    e.con = 17;
    e.symbol = "XYZ";
    e.venues = "SMART,ARCA,ISLAND";
    e.ask = 5.10;
    e.bid = 5.00;
    e.bt = e.at = 500;
    e.pos[17] = 103;
    auto p = defaults();
    auto plan = [&](int i) { return p[i].plan(e, "25", false, "ARCA", 1000); };
    string shortcuts[] = {"SHIFT+1", "SHIFT+2", "SHIFT+3", "CTRL+Z", "CTRL+X", "CTRL+C",
                          "CTRL+K", "CTRL+L", "CTRL+;", "CTRL+Q"};
    for (int i = 0; i < 10; ++i)
        assert(p[i+3].shortcut == shortcuts[i] && !p[i+3].global && p[i+3].check().empty());
    assert(p[12].kind == CancelStonker);
    for (int i = 0; i < 3; ++i) {
        auto buy = plan(i+3), bid = plan(i+6), ask = plan(i+9);
        assert(buy.side == "BUY" && buy.px == 5.15 && buy.qty == int(1000*(i+1)/5.15));
        assert(bid.side == "SELL" && bid.px == 4.95 && bid.qty == (103 >> i));
        assert(ask.side == "SELL" && ask.px == 5.10 && ask.qty == bid.qty);
    }
    assert(p[9].plan(e, "2000", true, "ARCA", 1000, "5.03").px == 5.03);
    e.pos[17] = 1;
    assert(plan(11).qty == 1);
    for (double h : {0., -100., 1.5}) {
        e.pos[17] = h;
        assert(!plan(6).error.empty() && !plan(11).error.empty());
    }
    e.pos[17] = 103;
    for (string bad : {"0", "-1", "100.01", "nan", ""}) {
        p[6].size = bad;
        assert(!p[6].check().empty());
    }
    p[6].size = "12.5";
    assert(plan(6).qty == 12);
    p[6].kind = Buy;
    assert(!p[6].check().empty());
    p = legacyDefaults();
    assert(unchangedLegacy(p));
    p[0].global = true;
    assert(!unchangedLegacy(p));
    p[0].global = false;
    assert(plan(0).qty == 25 && plan(0).px == 5.12);
    assert(plan(1).qty == 25 && plan(1).px == 4.98);
    assert(plan(2).qty == 103 && plan(2).px == 4.95);
    assert(plan(3).qty == 25 && plan(4).qty == 51 && plan(4).side == "SELL");
    assert(plan(7).qty == 100 && plan(8).qty == 97 && plan(9).qty == 100);
    p[7].route = "ISLAND";
    p[7].basis = 1;
    assert(plan(7).px == 5.07 && p[7].venue("ARCA") == "ISLAND");
    p[7].basis = 2;
    assert(plan(7).px == 5.02);
    p[7].route = "OTHER";
    assert(!plan(7).error.empty());
    p[9].basis = 2;
    assert(plan(9).px == 5.08);
    e.pos[17] = -3;
    assert(plan(4).qty == 1 && plan(4).side == "BUY");
    e.pos[17] = 1;
    assert(plan(3).qty == 1);
    e.pos[17] = 0;
    assert(!plan(3).error.empty());
    for (string bad : {"0", "-1", "100.1", "nan", ""}) {
        p[3].size = bad;
        assert(!p[3].check().empty());
    }
    vector<int> ids;
    e.transmit = [&](string bytes) {
        assert(wire::number(bytes.substr(4)) == 204);
        wire::Msg m(bytes.substr(8));
        ids.push_back(m.n(1));
    };
    for (int j = 0; j < 4; j++) {
        Row r;
        r.id = j + 1;
        r.client = j == 2 ? 22 : Engine::client;
        r.done = j == 3;
        r.con = j == 1 ? 45 : 17;
        r.symbol = j == 1 ? "ABC" : "XYZ";
        e.rows.push_back(r);
    }
    assert(cancelMatching(e, false) == 1 && ids[0] == 1);
    ids.clear();
    assert(cancelMatching(e, true) == 2 && ids[0] == 1 && ids[1] == 2);
    e.automation.active = true;
    e.pinned.con = 45;
    e.pinned.symbol = "ABC";
    ids.clear();
    assert(cancelMatching(e, true) == 1 && ids.front() == 1);
    e.automation.active = false;
    e.pinned = Market{};
    for (int w = MinW; w <= 3840; w += 3)
        for (int h = MinH; h <= 2160; h += 5) {
            Layout l{w, h};
            assert(l.stepY(0) + 40 <= l.stepY(1) && l.stepY(1) + 40 <= l.optionY(0));
            assert(l.optionY(0) + 38 <= l.optionY(1));
            for (int row : {2, 3})
                assert(l.optionY(row - 1) + 38 <= l.optionY(row) - 26 - l.advancedGap() / 2);
            assert(l.optionY(3) + 38 <= h - 88);
            int width = w - 2 * l.pad();
            assert((width - 12) / 2 >= 282 && 453 <= h - 88 && width - 422 >= 154);
            assert(l.settingsArea(l.pad() + 2, 171) == SettingsArea::List);
            assert(l.settingsArea(l.split() - 2, 171) == SettingsArea::Neither);
            assert(l.settingsArea(l.split() + 2, 171) == SettingsArea::Editor);
            assert(l.settingsArea(w - l.pad() - 10, 300) == SettingsArea::Editor);
            assert(l.settingsArea(l.pad() + 2, h - 86) == SettingsArea::Neither);
            assert(l.settingsArea(l.split() + 2, h - 86) == SettingsArea::Neither);
            assert(l.settingsArea(l.split() + 2, 100) == SettingsArea::Neither);
            assert(549 - l.maxScroll(true) <= l.editorBottom());
            assert(467 - l.maxScroll(false) <= l.editorBottom());
            assert(231 - l.maxScroll(true) >= l.editorTop);
            assert(l.maxScroll(true) == 0 || h < 644);
            assert(l.primaryW() >= 110 && l.primaryW() * 3 + l.sizeW() + 10 <= width);
            assert(l.inputW() >= 88 && l.priceX() + l.inputW() <= l.pad() + l.sizeW() &&
                   l.symbolW() >= 120);
            assert(l.rightW() >= 315 && l.split() - l.pad() - 114 >= 90);
            assert(l.portfolioW() >= 220 && l.ordersW() >= 330);
            assert(l.portfolioRows() >= 1 &&
                   l.portfolioTop() + l.portfolioRow() * l.portfolioRows() <= h - 40);
            assert(l.pad() + l.portfolioW() + 20 == l.ordersX() &&
                   l.ordersX() + l.ordersW() == w - l.pad());
            assert(l.pages(0) == 1 && l.pages(l.rows()) == 1 && l.pages(l.rows() + 1) == 2);
            assert(l.rows() >= 2 && 440 + l.rowH() * l.rows() <= h - 40);
            assert(170 + 36 * l.presets() <= h - 92);
            assert((width - 72) / l.quick() >= 125);
        }
    cout << "Preferences, startup arming, preset sizing, price references, cancellation and layout "
            "passed.\n";
}
