#include "recording/automation.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
namespace fs = std::filesystem;
static string readText(fs::path path) {
    ifstream in(path, ios::binary);
    assert(in);
    return string(istreambuf_iterator<char>(in), {});
}

int main() {
    auto root = fs::temp_directory_path() / ("auto-rec-" + to_string(recording::micros()));
    fs::create_directory(root);
    Engine e;
    e.account = "DU1234567";
    e.next = 42;
    e.synced = e.orders = e.positions = e.history = e.subscribed = true;
    e.symbol = "ABC";
    e.venues = "SMART";
    e.con = 111;
    e.feed = 119;
    e.type = 1;
    e.tick = .01;
    e.applyTick(1, 3, 900, 500);
    e.applyTick(2, 3.01, 910, 200);
    int sent = 0;
    e.transmit = [&](string) { ++sent; };
    autom::Controller bot(e);
    bot.directory = root.string();
    recording::Recorder manual(e);
    auto start = 1735826400LL;
    e.broker.base = start * 1000;
    e.broker.sampled = 1000;
    autom::Config cfg;
    cfg.v[autom::kshadowDelay] = 180;
    bot.start(cfg, "SMART", 1000, start);
    assert(bot.d.active);
    auto book = e.feed, last = bot.ticks;
    int before = sent;
    {
        recording::AutoCapture rec(bot);
        rec.start(1000);
        assert(sent == before && e.autoCapture && e.autoAction && bot.trace);
        // Share the Last subscription while the independent manual recorder runs.
        manual.start({"ABC"}, root.string(), 1000);
        assert(manual.d.running && e.capture);
        auto lookup = manual.d.feeds.front().lookup;
        e.receive(10, i(1, lookup) + s(2, stock("ABC", "SMART", 111)), 1001);
        e.receive(52, i(1, lookup), 1002);
        assert(manual.d.feeds.front().last == last);
        e.receive(17, i(1, bot.hist), 1003);
        e.receive(108, i(1, bot.hist), 1004);
        e.receive(17, i(1, bot.fine), 1005);
        e.receive(108, i(1, bot.fine), 1006);
        e.load("XYZ");
        e.receive(10, i(1, e.lookup) + s(2, stock("XYZ", "SMART", 222)) +
                          s(3, s(2, "0.01") + s(4, "SMART")), 1007);
        e.receive(52, i(1, e.lookup), 1007);
        assert(e.feed != book && e.autoMarket().feed == book && e.con == 222);
        e.receive(58, i(1, e.feed) + i(2, 1), 1008);
        e.receive(1, i(1, e.feed) + i(2, 2) + d(3, 35.71), 1009);
        e.receive(1, i(1, e.feed) + i(2, 1) + d(3, 35.7), 1010);
        e.receive(1, i(1, book) + i(2, 1) + d(3, 3.02), 1011);
        e.receive(2, i(1, book) + i(2, 0) + s(3, "120"), 1011);
        e.receive(99, i(1, last) + i(2, 1) + s(3, i(1, start) + d(3, 3.02) + s(4, "25")), 1012);
        e.receive(4, i(1, book) + i(3, 2104) + s(4, "SECRET"), 1012);
        manual.stop("manual");
        assert(!e.capture && e.autoCapture && e.autoAction && e.halts.autoRecord);
        e.receive(99, i(1, last) + i(2, 1) + s(3, i(1, start) + d(3, 3.03) + s(4, "27")), 1013);
        Row row;
        row.client = Engine::client;
        row.symbol = "XYZ";
        row.con = 222;
        e.actionEvent(row, "unrelated");
        row.symbol = "ABC";
        row.con = 111;
        e.actionEvent(row, "matched");
        e.halts.emit(111, e.halts.get(111), "HALT", 1014);
        bot.audit("example decision");
        rec.cycle(1015);
        bot.d.exposed = true;
        bot.disarm(1015);
        rec.update();
        assert(bot.d.active && e.autoCapture);
        bot.d.exposed = false;
        bot.disarm(1016);
        rec.update();
        assert(!bot.d.active && !e.autoCapture && !bot.trace && !e.autoAction && !e.halts.autoRecord);
    }
    fs::path path;
    for (auto &entry : fs::directory_iterator(root / "Recordings"))
        if (entry.path().filename().string().find("_auto_ABC_") != string::npos)
            path = entry.path();
    assert(!path.empty());
    auto meta = readText(path / "session.txt");
    assert(meta.find("symbols=ABC") != string::npos && meta.find("shadowDelay=180") != string::npos);
    assert(meta.find("trades=2") != string::npos && meta.find("l1_updates=2") != string::npos);
    assert(meta.find("end=monitor ended") != string::npos && meta.find(e.account) == string::npos);
    auto market = readText(path / "market.tsv");
    assert(count(market.begin(), market.end(), '\n') == 15);
    assert(market.find("XYZ") == string::npos && market.find("534543524554") == string::npos);
    assert(market.find("ABC\t5sec\t17") != string::npos && market.find("ABC\tlast\t99") != string::npos);
    auto actions = readText(path / "actions.tsv");
    assert(actions.find("matched") != string::npos && actions.find("unrelated") == string::npos);
    assert(readText(path / "halts.tsv").find("HALT") != string::npos);
    auto decisions = readText(path / "automation.tsv");
    assert(decisions.find("example decision") != string::npos && decisions.find("step\t15 ") != string::npos);
    for (int n = 0; n < 5000 && manual.d.busy; ++n) {
        manual.update(2000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!manual.d.busy);
    // Two consecutive no-trade sessions can close while the previous file is flushing.
    {
        recording::AutoCapture rec(bot);
        for (int j = 0; j < 2; ++j) {
            auto now = 20000 + j * 20000;
            bot.start(cfg, "SMART", now, start + now / 1000);
            assert(bot.d.active);
            rec.start(now);
            bot.disarm(now + 1);
            rec.update();
        }
    }
    int quiet = 0;
    for (const auto &entry : fs::directory_iterator(root / "Recordings")) {
        if (entry.path().filename().string().find("_auto_XYZ_") == string::npos) continue;
        auto text = readText(entry.path() / "session.txt");
        assert(text.find("trades=0") != string::npos && text.find("end=monitor ended") != string::npos);
        ++quiet;
    }
    assert(quiet == 2);
    {
        recording::AutoCapture rec(bot);
        bot.directory = (root / "blocked").string();
        ofstream(bot.directory) << "not a directory";
        bot.start(cfg, "SMART", 60000, start + 60);
        assert(bot.d.active);
        rec.start(60000);
        for (int n = 0; n < 5000 && !bot.d.recordingError; ++n) {
            rec.update();
            this_thread::sleep_for(chrono::milliseconds(1));
        }
        assert(bot.d.active && bot.d.recordingError && !e.autoCapture && !bot.d.alarm);
        bot.disarm(60001);
    }
    fs::remove_all(root);
    cout << "Pinned automation recording and concurrent manual recording passed\n";
}
