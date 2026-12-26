#include "recording/download.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
namespace fs = std::filesystem;
string readFile(fs::path p) {
    ifstream f(p);
    assert(f);
    return string(istreambuf_iterator<char>(f), {});
}
int main() {
    hist::Request r{"PMAX", "2025-07-08", "07:00", "09:30"};
    hist::Stamp a, b;
    assert(r.range(a, b) && hist::utc(a) == "20250708-11:00:00");
    r.date = "2025-02-29";
    assert(!r.range(a, b));
    r.date = "2025-12-22";
    r.from = "03:59";
    assert(!r.range(a, b));
    r.from = "07:00";
    assert(r.range(a, b) && hist::utc(a) == "20251222-12:00:00");
    Engine e;
    e.synced = e.positions = e.orders = e.history = true;
    e.next = 5;
    e.broker.base = (b + 100) * 1000;
    hist::Download dl(e);
    int id = 0, key = 0;
    string body;
    e.transmit = [&](string raw) {
        id = number(raw.substr(4)) - 200;
        body = raw.substr(8);
        key = Msg(body).n(1);
        assert(id == 9 || id == 20 || id == 96);
    };
    auto root = fs::temp_directory_path() / ("history-" + to_string(recording::micros()));
    uint64_t now = 100;
    auto reply = [&](int kind, string data) { e.receive(kind, i(1, key) + data, now); };
    auto update = [&]() {
        now += 1200;
        dl.update(now);
    };
    auto drain = [&]() {
        for (int j = 0; j < 2000 && dl.d.busy; j++) {
            dl.update(now);
            this_thread::sleep_for(chrono::milliseconds(1));
        }
        assert(!dl.d.busy && !e.historyReply);
    };
    dl.start(r, root.string(), now);
    assert(id == 9 && dl.d.busy);
    reply(10, s(2, stock("PMAX", "SMART", 123)));
    reply(52, "");
    for (auto interval : {"1 min", "5 secs"}) {
        update();
        Msg m(body);
        assert(id == 20 && m.t(4) == interval && m.t(3) == hist::utc(a));
        reply(17, s(2, s(1, to_string(a - 60)) + d(5, 1.2)) + s(2, s(1, to_string(a)) + d(5, 999)));
        reply(108, "");
    }
    update();
    assert(id == 96 && Msg(body).t(6) == "BID_ASK" && !Msg(body).n(8) && Msg(body).n(5) == 1000);
    auto quote = [](hist::Stamp t) {
        return s(2, i(1, t) + d(3, 1.1) + d(4, 1.2) + s(5, "100") + s(6, "200"));
    };
    auto trade = [](hist::Stamp t) { return s(2, i(1, t) + d(3, 1.2) + s(4, "30")); };
    reply(97, quote(a - 1) + quote(a) + i(3, 0));
    reply(97, quote(a) + i(3, 1));
    update();
    assert(Msg(body).t(6) == "TRADES");
    reply(98, trade(a + 1) + trade(b) + trade(a) + i(3, 1));
    update();
    assert(Msg(body).t(3) == hist::utc(a + 1));
    reply(97, quote(a) + quote(a + 3) + i(3, 0));
    reply(97, quote(a + 2) + i(3, 1));
    update();
    assert(Msg(body).t(3) == hist::utc(a + 4));
    reply(97, quote(b) + i(3, 1));
    update();
    drain();
    assert(!dl.d.error && dl.d.percent == 100);
    auto dir = root / "Recordings" / dl.d.folder;
    auto meta = readFile(dir / "session.txt");
    assert(meta.find("trades=2\nquotes=4\nminute_bars=1\nfive_second_bars=1") != string::npos);
    auto market = readFile(dir / "market.tsv");
    auto q = market.find("\t0\tPMAX\tl1\t1\t");
    auto t = market.find("\t0\tPMAX\tlast\t99\t");
    assert(q < t && t < market.find("\t1000000\tPMAX\tlast\t99\t") &&
           market.find("\t2000000\tPMAX\tl1\t1\t") != string::npos);
    assert(market.find("\t2000000\tPMAX\tl1\t1\t") < market.find("\t3000000\tPMAX\tl1\t1\t"));
    assert(meta.find("overlap_ticks=2") != string::npos);
    assert(meta.find("reordered_pages=2") != string::npos);
    dl.start(r, root.string(), now);
    reply(4, i(3, 200) + s(4, "Unknown symbol"));
    drain();
    assert(dl.d.error && e.ready() && dl.d.status.find("200") != string::npos);
    dl.start(r, root.string(), now);
    dl.cancel();
    drain();
    assert(dl.d.error && dl.d.status == "Cancelled");
    // A stale-only page should neither skip a second nor cause an endless loop.
    now += 20000;
    dl.start(r, root.string(), now);
    reply(10, s(2, stock("PMAX", "SMART", 123)));
    reply(52, "");
    update();
    reply(108, "");
    update();
    reply(108, "");
    update();
    assert(id == 96 && Msg(body).t(3) == hist::utc(a));
    auto prior = key;
    reply(97, quote(a - 1) + i(3, 1));
    update();
    assert(dl.d.busy && key == prior);
    now += 16000;
    update();
    assert(key != prior && Msg(body).t(3) == hist::utc(a));
    reply(97, quote(a - 1) + i(3, 1));
    drain();
    assert(dl.d.error && dl.d.status.find("Incomplete") != string::npos);
    // Exceed the old 55-unit cutoff without a broker error.
    now += 20000;
    r.priceOnly = true;
    dl.start(r, root.string(), now);
    reply(10, s(2, stock("PMAX", "SMART", 123)));
    reply(52, "");
    for (int j = 0; j < 2; ++j) {
        update();
        reply(17, s(2, s(1, to_string(a - 60)) + d(5, 1.2)));
        reply(108, "");
    }
    update();
    for (int n = 0; n < 70; ++n) {
        Msg request(body);
        assert(id == 96 && request.t(6) == "BID_ASK" && request.n(8) == 1 &&
               request.t(3) == hist::utc(a + n));
        reply(97, quote(a + n) + i(3, 1));
        update();
        if (!n) {
            assert(Msg(body).t(6) == "TRADES" && !Msg(body).n(8));
            reply(98, trade(a) + trade(b) + i(3, 1));
            update();
        }
    }
    assert(dl.d.detail.find("07:01:09 ET") != string::npos);
    auto retry = key;
    reply(4, i(3, 162) + s(4, "Historical data request pacing violation"));
    update();
    assert(key == retry && dl.d.detail.find("ETA") == string::npos &&
           dl.d.status.find("IBKR pacing") != string::npos);
    now += 602000;
    update();
    assert(key != retry && Msg(body).t(3) == hist::utc(a + 70));
    reply(97, quote(b) + i(3, 1));
    update();
    drain();
    assert(!dl.d.error && dl.d.percent == 100);
    auto summary = readFile(root / "Recordings" / dl.d.folder / "session.txt");
    assert(summary.find("quotes=70\n") != string::npos &&
           summary.find("ignore_size_only=1") != string::npos);
    // Distinguish an explicit broker error from a successful but empty tick reply.
    auto log = root / "history.log";
    stonkerLog.start(log);
    for (bool explicitError : {true, false}) {
        now += 602000;
        dl.start(r, root.string(), now);
        reply(10, s(2, stock("PMAX", "SMART", 123)));
        reply(52, "");
        for (int j = 0; j < 2; ++j) {
            update();
            reply(17, s(2, s(1, to_string(a - 60)) + d(5, 1.2)));
            reply(108, "");
        }
        update();
        assert(Msg(body).t(6) == "BID_ASK");
        if (explicitError)
            reply(4, i(3, 162) + s(4, "HMDS query returned no data"));
        else
            reply(97, i(3, 1));
        update();
        assert(Msg(body).t(6) == "TRADES");
        if (explicitError)
            reply(4, i(3, 165) + s(4, "No historical data for request"));
        else
            reply(98, trade(b) + i(3, 1));
        update();
        drain();
        assert(dl.d.error && dl.d.status == "Incomplete. Missing trades or quotes.");
    }
    stonkerLog.stop();
    auto text = readFile(log);
    for (auto expected : {"History PMAX conId=123 BID_ASK req=", "conId=123 TRADES req=",
                          "rangeUTC=[20251222-12:00:00,20251222-14:30:00)",
                          "cursorUTC=20251222-12:00:00 IB 162 HMDS query returned no data",
                          "IB 165 No historical data for request", "empty tick reply",
                          "first tick outside range at 20251222-14:30:00 UTC",
                          "trades=0 quotes=0 minute_bars=1 five_second_bars=1 Incomplete."})
        assert(text.find(expected) != string::npos);
    fs::remove_all(root);
    cout << "Historical paging, UTC, range, ordering, errors and cancellation passed.\n";
}
