#include "recording/recorder.hpp"
#include "config/preferences.hpp"
#include "automation/controller.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
using namespace wire;
namespace fs = std::filesystem;
string contents(fs::path name) {
    ifstream in(name, ios::binary);
    assert(in);
    return string(istreambuf_iterator<char>(in), {});
}
int main() {
    Preferences prefs;
    assert(prefs.showHalts);
    prefs.toggle(83);
    map<string, string> values;
    prefs.save([&](string k, string v) { values[k] = v; });
    Preferences restored;
    restored.load([&](string k, string v) { return values.count(k) ? values[k] : v; });
    assert(!restored.showHalts);
    auto dir = fs::temp_directory_path() / ("stonker-halt-" + to_string(recording::micros()));
    fs::create_directory(dir);
    stonkerLog.start(dir / "test.log");
    Engine e;
    vector<string> out;
    e.transmit = [&](string packet) { out.push_back(packet); };
    e.next = 1;
    e.account = "DU1";
    e.synced = e.positions = e.orders = e.history = e.subscribed = true;
    e.symbol = "AAA";
    e.con = 11;
    e.type = 1;
    e.feed = ++e.seq;
    e.halts.watch(e.feed, 11, "AAA");
    auto status = [&](int req, double value, uint64_t t) {
        e.receive(45, i(1, req) + i(2, 49) + d(3, value), t);
    };
    auto auction = [&](int req, double v) { e.receive(1, i(1, req) + i(2, 35) + d(3, v), 2010); };
    status(e.feed, 0, 10);
    status(e.feed, -1, 11);
    auction(e.feed, 2);
    assert(out.empty() && !e.halts.get(11).visible(20));
    status(e.feed, 2, 100);
    const auto &h = e.halts.get(11);
    assert(h.active() && h.reason() == "Volatility" && h.duration(65100) == "1:05");
    int req = h.auction;
    assert(out.size() == 1 && number(out[0].substr(4)) == 201);
    Msg request(out[0].substr(8));
    assert(request.n(1) == req && request.t(3) == "mdoff,225");
    status(e.feed, 2, 140);
    status(e.feed, -1, 150);
    assert(h.since == 100 && out.size() == 1 && h.active());
    auction(req, 7.52);
    assert(h.banner(1200).find("Indicative $7.52") != string::npos && !isfinite(e.last));
    auction(req, -1);
    assert(h.indicative == 0);
    e.receive(58, i(1, req) + i(2, 3), 2100);
    auction(req, 8);
    assert(h.indicative == 0);
    e.receive(58, i(1, req) + i(2, 1), 2120);
    auction(req, 7.61);
    assert(h.indicative == 7.61);
    e.pos[11] = 100;
    e.portfolio[11].stockUSD = true;
    int old = e.feed;
    e.load("BBB");
    assert(e.portfolio[11].feed == old && h.active() && !e.halts.get(e.con).active());
    status(old, 0, 3000);
    assert(!h.active() && h.indicative == 0 && h.visible(12999) && !h.visible(13000));
    auction(req, 9);
    assert(h.indicative == 0 && e.halts.auctions.empty());
    recording::Recorder rec(e);
    rec.start({"AAA", "CCC"}, dir.string(), 4000);
    auto &a = rec.d.feeds.at(0);
    auto &b = rec.d.feeds.at(1);
    for (auto &f : rec.d.feeds) {
        int con = f.symbol == "AAA" ? 11 : 33;
        e.receive(10, i(1, f.lookup) + s(2, stock(f.symbol, "SMART", con)), 4010);
        e.receive(52, i(1, f.lookup), 4020);
    }
    status(old, 1, 4100);
    status(a.book, 1, 4200);
    assert(h.since == 4100 && h.reason() == "Regulatory" && !e.halts.get(33).active());
    auction(h.auction, 8.01);
    status(a.book, 0, 4300);
    auto marker = [&](bool flag, uint64_t now) {
        e.receive(99, i(1, b.last) + i(2, 1) + s(3, s(2, i(1, flag)) + d(3, 0) + s(4, "0")), now);
    };
    marker(true, 4500);
    assert(e.halts.get(33).active());
    marker(false, 4900);
    assert(!e.halts.get(33).active() && e.halts.get(33).visible(5000) && !b.trades);
    rec.stop("manual");
    for (int n = 0; n < 3000 && rec.d.busy; n++) {
        rec.update(6000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!rec.d.busy && !e.halts.record);
    auto data = contents(dir / "Recordings" / rec.d.folder / "halts.tsv");
    auto folder = dir / "Recordings" / rec.d.folder;
    map<int, long long> merged;
    for (string file : {"market.tsv", "actions.tsv", "halts.tsv"}) {
        istringstream in(contents(folder / file));
        string line;
        getline(in, line);
        while (getline(in, line)) {
            int seq;
            long long elapsed;
            istringstream row(line);
            row >> seq >> elapsed;
            assert(row && merged.emplace(seq, elapsed).second);
        }
    }
    int n = 0;
    long long prior = 0;
    for (auto [seq, us] : merged) {
        assert(seq == ++n && us >= prior);
        prior = us;
    }
    assert(contents(folder / "session.txt").find("events=" + to_string(n) + "\n") != string::npos);
    assert(count(data.begin(), data.end(), '\n') == 6);
    for (string check : {"AAA\tHALTED\tRegulatory", "AAA\tRESUMED\tRegulatory\t200", "INDICATIVE",
                         "8.010000", "CCC\tHALTED", "CCC\tRESUMED"})
        assert(data.find(check) != string::npos);
    stonkerLog.stop();
    auto log = contents(dir / "test.log");
    assert(log.find("HALTED AAA") != string::npos && log.find("RESUMED CCC") != string::npos);
    fs::remove_all(dir);
    cout << "Halt detection, handoff, isolated auction, resume, logging and toggle passed.\n";
}
