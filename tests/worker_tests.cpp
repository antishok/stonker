#include "trading/worker.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace chrono_literals;
using namespace wire;

// The test thread stands in for the window. The real Trader loop runs on
// a second thread, with synthetic network and OS events instead of Win32.
struct Simulation {
    Engine e;
    uint64_t started = 0, clock = 10000;
    thread::id window = this_thread::get_id();
    atomic<int> stage{-2}, sent{0}, cancels{0}, ticks{0};
    int failedKey = 0, keyError = 1409;
    atomic<bool> testPress{false};
    atomic<int> opens{0};
    atomic<bool> refuse{false};
    bool online = false, bound = false, failBind = false;
    vector<string> orders;
    uint64_t now() { return clock; }
    void wait(int) {
        this_thread::sleep_for(1ms);
        clock += stage == 9 && !online ? 100 : 20;
        armedClock = clock;
    }
    void unbind() { bound = false; }
    bool bindKeys(const array<Key, N> &keys) {
        assert(keys[0].key == 112);
        return bound = !failBind;
    }
    bool active() { return online; }
    void stop(string msg) {
        online = false;
        e = Engine{};
        e.notice = msg;
    }
    void open(bool live, int port, string acct) {
        assert(!live && port == 4002 && acct == "DU123");
        ++opens;
        if(refuse.exchange(false))throw runtime_error("Connection refused");
        online = true;
        started = now();
        e.transmit = [this](string bytes) {
            assert(this_thread::get_id() != window);
            auto type = number(bytes.substr(4));
            if (type == 203) {
                orders.push_back(bytes);
                ++sent;
            }
            if (type == 204)
                ++cancels;
        };
        e.receive(9, i(1, 40), now());
        e.receive(15, s(1, acct), now());
        for (int id : {62, 53, 102})
            e.receive(id, "", now());
    }
    bool pollNetwork() {
        if (!online)
            return false;
        if (stage == 8) {
            stage = 9;
            throw runtime_error("Lost connection");
        }
        if (stage == 10) {
            failBind = true;
            stage = 11;
        }
        if (e.lookup > 0) {
            e.receive(10,
                      i(1, e.lookup) + s(2, stock(e.symbol, "SMART", e.symbol == "NEW" ? 789 : 123)) +
                          s(3, s(2, "0.01") + s(4, "SMART,ARCA")),
                      now());
            e.receive(52, i(1, e.lookup), now());
            if (stage >= 8 || e.symbol == "NEW")
                e.receive(58, i(1, e.feed) + i(2, 1), now());
        }
        if (!e.subscribed)
            return false;
        if (stage == 5) {
            e.receive(61, s(1, "DU123") + s(2, stock("XYZ", "SMART", 456)) + s(3, "-7"), now());
            stage = 6;
        }
        if (stage == 6 && e.portfolio.at(456).request > 0) {
            int req = e.portfolio.at(456).request;
            e.receive(10,
                      i(1, req) + s(2, stock("XYZ", "SMART", 456)) +
                          s(3, s(2, "0.01") + s(4, "SMART,ARCA,ISLAND")),
                      now());
            e.receive(52, i(1, req), now());
            int id = e.portfolio.at(456).feed;
            e.receive(58, i(1, id) + i(2, 3), now());
            e.receive(1, i(1, id) + i(2, 66) + d(3, 71.21), now());
            e.receive(1, i(1, id) + i(2, 67) + d(3, 71.30), now());
            stage = 7;
        }
        if (stage == -2)
            return false;
        if (stage == -1) {
            e.receive(58, i(1, e.feed) + i(2, 3), now());
            stage = 0;
        }
        if (pollDone) {
            pollDone = false;
            return false;
        }
        pollDone = true;
        ++ticks;
        e.receive(1, i(1, e.feed) + i(2, e.type == 3 ? 66 : 1) + d(3, 4.98), now());
        e.receive(1, i(1, e.feed) + i(2, e.type == 3 ? 67 : 2) + d(3, stage >= 1 ? 5.20 : 5.00), now());
        if (stage == 2 && sent == 1) {
            e.receive(3, i(1, 40) + s(2, "Filled") + s(3, "19") + s(4, "0") + i(9, 37), now());
            e.receive(61, s(1, "DU123") + s(2, stock("ABC", "SMART", 123)) + s(3, "19"), now());
            stage = 3;
        }
        return true;
    }
    bool pollDone = false;
    bool nextKey(Trigger &t) {
        if (bound && testPress.exchange(false)) {
            t = {0, now()};
            return true;
        }
        if (stage == 1 && bound) {
            stage = 2;
            t = {0, now()};
            return true;
        }
        if (stage == 3 && bound && clock >= exitAfter) {
            stage = 4;
            t = {2, now()};
            return true;
        }
        return false;
    }
    atomic<uint64_t> armedClock{0};
    atomic<uint64_t> exitAfter{0};
};
int main() {
    assert(hotTimestamp(0x100000003ULL, 0xfffffffeu) == 0xfffffffeULL);
    assert(hotTimestamp(2000, 2002) == 2000 && hotTimestamp(2000, 1500) == 1500);
    Channel ch;
    Command empty;
    for (unsigned k = 0; k < Channel::capacity; k++)
        assert(ch.push(empty));
    assert(!ch.push(empty));
    while (ch.pop(empty)) {
    }
    // Stress single-producer/single-consumer ownership and ordering.
    thread consumer([&] {
        for (int n = 0; n < 100000; n++) {
            Command item;
            while (!ch.pop(item))
                this_thread::yield();
            assert(item.order == n && item.symbol == to_string(n));
        }
    });
    for (int n = 0; n < 100000; n++) {
        Command item;
        item.order = n;
        item.symbol = to_string(n);
        while (!ch.push(item))
            this_thread::yield();
    }
    consumer.join();
    Simulation sim;
    thread trader([&] { Trader<Simulation>(ch, sim).run(); });
    unique_ptr<Snapshot> view;
    auto await = [&](auto predicate) {
        for (int n = 0; n < 2000; n++) {
            if (auto s = ch.take()) {
                view = std::move(s);
                if (predicate(view->state))
                    return;
            }
            this_thread::sleep_for(1ms);
        }
        cerr << view->state.symbol << " " << view->state.notice << " " << sim.sent
             << " Snapshot timeout\n";
        abort();
    };
    Command bindings(Op::Bindings);
    bindings.global[0] = {2, 112};
    bindings.presets = defaults();
    bindings.presets[0].shortcut = "CTRL+F1";
    bindings.action = 1;
    bindings.revision = ch.revision;
    assert(ch.push(bindings));
    auto checkDisarmed = [&] {
        sim.testPress = true;
        await([](const Engine &e) {
            return !e.armed && e.keyReport == DisarmedMessage && e.notice == DisarmedMessage;
        });
    };
    checkDisarmed();
    assert(!view->connected && sim.sent == 0 && sim.cancels == 0);
    Command open(Op::Open);
    open.account = "DU123";
    open.port = 4002;
    assert(ch.push(open));
    await([](const Engine &e) { return e.ready(); });
    Command load(Op::Load);
    load.session = view->session;
    load.symbol = "ABC";
    assert(ch.push(load));
    await([](const Engine &e) { return e.subscribed && e.type == 0; });
    checkDisarmed();
    assert(!sim.sent && !sim.cancels);
    Command arm(Op::Arm);
    arm.session = view->session;
    arm.revision = ch.revision;
    arm.symbol = "ABC";
    arm.account = "DU123";
    arm.feed = view->state.feed;
    arm.amount = "100";
    arm.dollars = true;
    arm.route = "ARCA";
    arm.presets = bindings.presets;
    arm.global[0] = {2, 112};
    arm.pressed = view->state.quotes.started;
    assert(ch.push(arm));
    await([](const Engine &e) { return e.armed; });
    assert(!view->state.transmit);
    Command noQuote(Op::Fire);
    noQuote.action = 0;
    noQuote.revision = arm.revision;
    noQuote.session = arm.session;
    noQuote.pressed = sim.armedClock.load();
    assert(ch.push(noQuote));
    await([](const Engine &e) { return e.notice.find("No order queued") != string::npos; });
    assert(sim.sent == 0);
    sim.stage = -1;
    await([](const Engine &e) { return e.type == 3 && e.armed && e.book(); });
    assert(sim.sent == 0);
    Command stale(Op::Fire);
    stale.session = arm.session;
    stale.revision = arm.revision;
    stale.action = 0;
    stale.pressed = view->state.at - 300;
    assert(ch.push(stale));
    await([](const Engine &e) { return e.notice == "Expired input ignored."; });
    assert(sim.sent == 0);
    Command edit(Op::Edit);
    edit.session = arm.session;
    edit.revision = arm.revision;
    edit.edit = ++ch.edits;
    edit.amount = "19";
    edit.limit = "5.";
    edit.pressed = view->state.at;
    assert(ch.push(edit));
    auto incomplete = stale;
    incomplete.pressed = edit.pressed;
    incomplete.edit = edit.edit;
    assert(ch.push(incomplete));
    await([](const Engine &e) { return e.armed && e.notice.find("positive limit") != string::npos; });
    assert(sim.sent == 0);
    edit.edit = ++ch.edits;
    edit.limit = "5.40";
    edit.pressed = view->state.at;
    assert(ch.push(edit));
    incomplete.pressed = edit.pressed;
    assert(ch.push(incomplete));
    arm.edit = edit.edit;
    int ticks = sim.ticks;
    // No UI reads, dispatch, or paints until BOTH submissions have occurred.
    sim.exitAfter = view->state.at + 800;
    sim.stage = 1;
    this_thread::sleep_for(250ms);
    assert(sim.sent == 2 && sim.ticks > ticks + 40);
    await([](const Engine &e) { return e.rows.size() == 2; });
    assert(view->state.rows[0].done && view->state.holding() == 19);
    Command cancel(Op::Cancel);
    cancel.session = arm.session;
    cancel.order = 41;
    assert(ch.push(cancel));
    await([](const Engine &e) { return e.notice.find("Cancel requested") != string::npos; });
    assert(sim.cancels == 1);
    Command extra(Op::Fire);
    extra.session = arm.session;
    extra.revision = arm.revision;
    extra.edit = arm.edit;
    extra.action = 12;
    extra.pressed = view->state.at;
    assert(ch.push(extra));
    await([](const Engine &e) { return e.notice.find("Cancel requested for 1") != string::npos; });
    assert(sim.cancels == 2);
    sim.stage = 5;
    await([](const Engine &e) { return e.portfolio.count(456) && e.portfolio.at(456).ask == 71.30; });
    Command closeRow(Op::Flatten);
    closeRow.contract = 456;
    closeRow.symbol = "XYZ";
    closeRow.session = arm.session;
    closeRow.revision = arm.revision;
    closeRow.edit = arm.edit;
    closeRow.quantity = -8;
    closeRow.pressed = view->state.at;
    assert(ch.push(closeRow));
    await([](const Engine &e) { return e.notice.find("Position changed") == 0; });
    assert(sim.sent == 2);
    closeRow.quantity = -7;
    closeRow.pressed = view->state.at;
    assert(ch.push(closeRow));
    await([](const Engine &e) { return e.rows.size() == 3; });
    assert(view->state.symbol == "ABC" && view->state.holding() == 19 && view->state.armed);
    assert(view->state.rows.back().con == 456 && view->state.rows.back().base == -7);
    extra.action = 14;
    extra.pressed = view->state.at;
    assert(ch.push(extra));
    await([](const Engine &e) { return !e.armed && e.notice == "Disarmed by shortcut."; });
    arm.pressed = view->state.at;
    assert(ch.push(arm));
    await([](const Engine &e) { return e.armed; });
    auto originalFeed = view->state.feed;
    ch.tickerBlockedThrough = UINT64_MAX;
    sim.testPress = true;
    await([](const Engine &e) { return e.armed && e.notice.find("Load the ticker with Enter") == 0; });
    assert(sim.sent == 3 && view->state.feed == originalFeed);
    ch.tickerBlockedThrough = sim.armedClock.load();
    auto lastReport = view->state.keyTime;
    ++ch.selection;
    sim.testPress = true;
    await([](const Engine &e) { return e.armed && e.notice.find("Load the ticker with Enter") == 0; });
    assert(sim.sent == 3);
    await([&](const Engine &e) { return e.armed && e.keyTime > lastReport; });
    Command change = load;
    change.selection = ++ch.selection;
    change.symbol = "NEW";
    assert(ch.push(change));
    await([](const Engine &e) { return e.armed && e.con == 789 && e.liveBook(); });
    assert(sim.sent == 3);
    auto afterGuard = sim.armedClock.load() + 420;
    await([&](const Engine &e) { return e.at >= afterGuard; });
    sim.testPress = true;
    await([](const Engine &e) { return e.rows.size() == 4; });
    assert(view->state.rows.back().con == 789 && view->state.rows.back().limit == 5.22);
    ++ch.revision;
    await([](const Engine &e) { return !e.armed; });
    checkDisarmed();
    assert(sim.sent == 4 && sim.cancels == 2);
    sim.stage = 8;
    await([](const Engine &e) { return e.notice == "Lost connection"; });
    assert(view->session != arm.session && !view->connected);
    checkDisarmed();
    assert(sim.sent == 4 && sim.cancels == 2);
    open.session = view->session;
    assert(ch.push(open));
    await([](const Engine &e) { return e.ready(); });
    load.session = view->session;
    load.selection = arm.selection = ch.selection;
    assert(ch.push(load));
    await([](const Engine &e) { return e.type == 1; });
    // Previous-session arm and cancel cannot cross the reconnect.
    arm.revision = ch.revision;
    arm.pressed = view->state.at;
    assert(ch.push(arm));
    assert(ch.push(cancel));
    sim.stage = 10;
    await([&](const Engine &e) { return sim.stage == 11 && !e.armed; });
    arm.session = view->session;
    arm.pressed = view->state.at;
    assert(ch.push(arm));
    await([](const Engine &e) {
        return !e.armed && e.notice.find("Windows refused CTRL+F1 (1409)") == 0;
    });
    // Start before the dashboard connects. Drop IBKR, refuse one attempt, then sync.
    Command startScan(Op::ScanStart);
    startScan.session=view->session;
    startScan.scan.record=false;
    startScan.scan.shadow=true;
    assert(ch.push(startScan));
    await([&](const Engine &){return view->scan.active && view->recordingInfo.running;});
    assert(view->scan.message.find("Waiting for dashboard")!=string::npos);
    int before=sim.opens;
    sim.refuse=true;
    sim.stage=8;
    await([&](const Engine &){return !view->connected && view->scan.active;});
    await([&](const Engine &e){return e.ready() && view->scan.active && view->recordingInfo.running;});
    assert(sim.opens==before+2 && !view->state.armed && view->scan.shadow);
    assert(view->session!=startScan.session);
    sim.stage=8;
    await([&](const Engine &){return !view->connected && view->scan.active;});
    Command stopScan(Op::ScanStop);
    stopScan.session=startScan.session; // Stop can race a transport reset
    assert(ch.push(stopScan));
    await([&](const Engine &){return !view->scan.active;});
    open.session=view->session;
    assert(ch.push(open));
    await([](const Engine &e){return e.ready();});
    startScan.session=view->session;
    assert(ch.push(startScan));
    await([&](const Engine &){return view->scan.active;});
    Command disconnect(Op::Close);
    disconnect.session=view->session;
    assert(ch.push(disconnect));
    await([&](const Engine &){return !view->connected && !view->scan.active;});
    // Explicit Trade is session-bound. A failed transport never rearms it.
    open.session=view->session;
    assert(ch.push(open));
    await([](const Engine &e){return e.ready();});
    startScan.session=view->session;
    startScan.scan.record=startScan.scan.trade=true;
    startScan.directory="./";
    startScan.route="SMART";
    startScan.account="DU999";
    startScan.pressed=sim.armedClock.load();
    assert(ch.push(startScan));
    await([&](const Engine &){return view->scan.message.find("Trade unavailable")==0;});
    assert(!view->scan.active && !view->scan.trading);
    startScan.account="DU123";
    startScan.pressed=sim.armedClock.load();
    assert(ch.push(startScan));
    await([&](const Engine &){return view->scan.trading && view->recordingInfo.running;});
    assert(view->scan.combinedEnabled && view->scan.shadow);
    sim.stage=8;
    await([&](const Engine &){return !view->connected && !view->scan.active;});
    assert(!view->scan.trading);
    ch.quitting = true;
    trader.join();
    assert(!sim.online && !sim.bound && sim.sent == 4 && sim.cancels == 2);
    Msg third(sim.orders[2].substr(8)), closed(third.t(3)), contract(third.t(2));
    assert(contract.n(1) == 456 && contract.t(2) == "XYZ" && contract.t(8) == "ARCA");
    assert(closed.t(5) == "BUY" && closed.t(6) == "7" && closed.real(9) == 71.35);
    Msg first(sim.orders[0].substr(8)), second(sim.orders[1].substr(8));
    Msg buy(first.t(3)), sell(second.t(3));
    assert(buy.t(5) == "BUY" && buy.t(6) == "19" && buy.real(9) == 5.40);
    assert(sell.t(5) == "SELL" && sell.t(6) == "19" && sell.real(9) == 5.40);
    cout << "Worker checks passed, including simulated buy, fill and exit during UI stall.\n";
}
