#include "recording/recorder.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <set>
using namespace wire;
namespace fs = std::filesystem;
string readFile(fs::path path) {
    ifstream in(path, ios::binary);
    assert(in);
    return string(istreambuf_iterator<char>(in), {});
}
int main() {
    auto root = fs::temp_directory_path() / ("rec-test-" + to_string(recording::micros()));
    fs::create_directory(root);
    stonkerLog.start(root / "test.log");
    Engine e;
    e.account = "DU1234567";
    e.next = 42;
    e.synced = e.orders = e.positions = e.history = e.subscribed = e.armed = true;
    e.symbol = "ABC";
    e.con = 111;
    e.type = 1;
    e.bid = 3;
    e.ask = 3.01;
    vector<int> sent;
    e.transmit = [&](string data) { sent.push_back(number(data.substr(4)) - 200); };
    recording::Recorder rec(e);
    auto &d = rec.d;
    auto finish = [&] {
        for (int n = 0; n < 5000 && d.busy; n++) {
            rec.update(40000);
            this_thread::sleep_for(chrono::milliseconds(1));
        }
        assert(!d.busy && !e.recordAction && !e.capture);
    };
    rec.start({"ABC", "XYZ", "ABC"}, root.string(), 10);
    assert(!d.busy && sent.empty());
    assert(e.broker.poll(80) == 105);
    assert(e.broker.accept(109, 1797816097000LL, 90, 1797816079005000LL));
    rec.start({"ABC", "XYZ", "DEF"}, root.string(), 100);
    assert(d.running);
    auto path = root / "Recordings" / d.folder;
    int con = 111;
    for (auto &f : d.feeds) {
        e.receive(10, i(1, f.lookup) + s(2, stock(f.symbol, "SMART", con++)), 110);
        e.receive(52, i(1, f.lookup), 120);
        assert(f.book && f.last);
        e.receive(58, i(1, f.book) + i(2, 1), 130);
        e.receive(17, i(1, f.minute) + s(2, s(1, "1600000000") + wire::d(5, 2.5)), 140);
        e.receive(108, i(1, f.minute), 150);
        e.receive(108, i(1, f.fine), 150);
    }
    assert(e.acquireLast(111, "ABC", 160) == d.feeds[0].last);
    assert(count(sent.begin(), sent.end(), 97) == 3);
    assert(count(sent.begin(), sent.end(), 3) == 0);
    e.place(Ticket{"BUY", "", 10, 3.04}, "ARCA");
    assert(sent.back() == 3);
    e.receive(5,
              i(1, 42) + s(2, stock("ABC", "ARCA", 111)) +
                  s(3, i(1, 37) + s(5, "BUY") + s(6, "10") + wire::d(9, 3.04) + s(12, e.account)) +
                  s(4, s(1, "PreSubmitted")),
              200);
    auto st = i(1, 42) + s(2, "PreSubmitted") + s(3, "0") + s(4, "10") + i(9, 37) + s(10, "locate");
    e.receive(3, st, 201);
    e.receive(3, st, 202);
    e.cancel(e.rows.back());
    e.receive(3, i(1, 42) + s(2, "Cancelled") + s(3, "0") + s(4, "10") + i(9, 37), 203);
    e.load("ZZZ");
    for (int n = 0; n < 10800; n++) {
        auto &f = d.feeds[n % 3];
        e.receive(1, i(1, f.book) + i(2, 1 + n % 2) + wire::d(3, 11.35), 300 + n * 1000);
        e.receive(2, i(1, f.book) + i(2, 0) + s(3, "123"), 301 + n * 1000);
        e.receive(99,
                  i(1, f.last) + i(2, 1) + s(3, i(1, 1700000000 + n) + wire::d(3, 11.36) + s(4, "75")),
                  302 + n * 1000);
        if (n % 500 == 0)
            rec.update(302 + n * 1000);
    }
    assert(e.symbol == "ZZZ" && !isfinite(e.bid));
    for (auto &f : d.feeds)
        assert(f.trades == 3600 && f.updates == 7200);
    rec.stop("manual");
    assert(count(sent.begin(), sent.end(), 98) == 2);
    e.releaseLast(d.feeds[0].last);
    assert(count(sent.begin(), sent.end(), 98) == 3);
    finish();
    assert(!d.alarm);
    stonkerLog.stop();
    auto info = readFile(path / "session.txt");
    assert(info.find("clock_source=ibkr_ms") != string::npos);
    assert(info.find("start_utc_us=1797816097015000") != string::npos);
    string actions = readFile(path / "actions.tsv"), market = readFile(path / "market.tsv");
    string log = readFile(root / "test.log");
    assert(log.find("status=PreSubmitted") != string::npos && log.find("via=openOrder") != string::npos);
    assert(log.find("whyHeld=locate") != string::npos &&
           log.find("whyHeld=locate") == log.rfind("whyHeld=locate"));
    assert(actions.find("submit\t42\tBUY") != string::npos &&
           actions.find("cancel\t42") != string::npos);
    assert(actions.find("locate") != string::npos && actions.find(e.account) == string::npos);
    assert(market.find("submit") == string::npos && market.find("ZZZ") == string::npos);
    assert(count(market.begin(), market.end(), '\n') == 32419);
    map<int, long long> times;
    for (auto *track : {&actions, &market}) {
        istringstream rows(*track);
        string row;
        getline(rows, row);
        while (getline(rows, row)) {
            int seq;
            long long us;
            istringstream fields(row);
            fields >> seq >> us;
            assert(fields && times.emplace(seq, us).second);
        }
    }
    int seq = 0;
    long long prior = 0;
    for (auto [n, us] : times) {
        assert(n == ++seq && us >= prior);
        prior = us;
    }
    assert(readFile(path / "session.txt").find("events=" + to_string(seq) + "\nend=manual") !=
           string::npos);
    e.broker = BrokerClock{};
    rec.start({"DEF"}, root.string(), 20000);
    e.receive(4, i(1, d.feeds[0].lookup) + i(3, 200) + s(4, "unknown"), 20100);
    rec.update(20101);
    assert(d.alarm);
    rec.stop("disconnect", false);
    finish();
    assert(d.alarm && readFile(root / "Recordings" / d.folder / "session.txt").find("end=disconnect") !=
                          string::npos);
    assert(readFile(root / "Recordings" / d.folder / "session.txt").find("clock_source=pc") !=
           string::npos);
    rec.start({"ABC"}, (root / "test.log").string(), 30000);
    finish();
    assert(d.alarm && d.status.find("File error") != string::npos);
    rec.start({"ABC"}, root.string(), 50000);
    auto livePath = root / "Recordings" / d.folder;
    auto resolve = [&](int slot, int contract, uint64_t now) {
        auto &f = d.feeds[slot];
        e.receive(10, i(1, f.lookup) + s(2, stock(f.symbol, "SMART", contract)), now);
        e.receive(52, i(1, f.lookup), now);
        assert(f.book);
    };
    resolve(0, 111, 50001);
    auto abc = d.feeds[0];
    e.receive(1, i(1, abc.book) + i(2, 1) + wire::d(3, 5), 50002);
    sent.clear();
    rec.change({"ABC", "XYZ"}, 70000);
    assert(d.running && d.start == 50000 && d.feeds.size() == 2 && sent == vector<int>{9});
    assert(d.feeds[0].book == abc.book && d.feeds[0].updates == 1);
    resolve(1, 222, 70001);
    auto xyz = d.feeds[1];
    sent.clear();
    rec.change({"XYZ", "ABC"}, 70002);
    rec.change({"XYZ", "XYZ"}, 70003);
    rec.change({}, 70004);
    assert(sent.empty() && d.feeds[0].last == xyz.last && d.feeds[1].book == abc.book);
    rec.change({"DEF", "ABC"}, 70005);
    assert(count(sent.begin(), sent.end(), 25) == 2);
    assert(count(sent.begin(), sent.end(), 2) == 1 && count(sent.begin(), sent.end(), 98) == 1);
    e.receive(1, i(1, xyz.book) + i(2, 1) + wire::d(3, 6), 70006);
    int stale = d.feeds[0].lookup;
    rec.change({"ABC"}, 70007);
    sent.clear();
    e.receive(10, i(1, stale) + s(2, stock("DEF", "SMART", 333)), 70008);
    e.receive(52, i(1, stale), 70009);
    assert(sent.empty() && d.feeds.size() == 1);
    rec.change({"ABC", "XYZ"}, 70010);
    resolve(1, 222, 70011);
    assert(d.feeds[1].pending && d.feeds[1].book != xyz.book);
    rec.update(87000);
    assert(d.feeds[1].last && !d.feeds[1].pending);
    e.receive(1, i(1, d.feeds[1].book) + i(2, 1) + wire::d(3, 7), 87001);
    // Automation still owns the shared Last stream after removal.
    assert(e.acquireLast(222, "XYZ", 87002) == d.feeds[1].last);
    sent.clear();
    rec.change({"ABC"}, 87003);
    assert(count(sent.begin(), sent.end(), 98) == 0 && e.lastFeeds[222].users == 1);
    e.releaseLast(e.lastFeeds[222].id);
    assert(count(sent.begin(), sent.end(), 98) == 1);
    rec.stop("manual");
    finish();
    info = readFile(livePath / "session.txt");
    assert(info.find("symbols_at_us=") != string::npos && info.find("symbols=DEF,ABC") != string::npos);
    assert(info.find("symbol=XYZ conId=222 l1=0") != string::npos);
    assert(info.find("symbol=XYZ conId=222 l1=1") != string::npos);
    market = readFile(livePath / "market.tsv");
    assert(market.find("XYZ\tl1") == market.rfind("XYZ\tl1") && market.find("XYZ\tl1") != string::npos);
    fs::remove_all(root);
    cout << "Recorder: " << seq
         << " interleaved events, status, pacing, disconnect and file failure passed.\n";
}
