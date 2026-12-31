#include "trading/engine.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
using namespace wire;
int main(int argc, char **argv) {
    vector<string> out;
    Engine e;
    auto init = [&] {
        e = Engine{};
        e.transmit = [&](string b) { out.push_back(b); };
    };
    auto recv = [&](int id, string body = "") { e.receive(id, body, 11000); };
    auto connect = [&](string acct) {
        e.start();
        recv(9, i(1, 40));
        recv(15, s(1, acct));
    };
    auto refused = [&](string acct, bool live, string exp) {
        init();
        e.live = live;
        e.expected = exp;
        try {
            connect(acct);
        } catch (const runtime_error &) {
            return true;
        }
        return false;
    };
    assert(refused("U123", false, ""));
    assert(refused("DU123", true, "DU123"));
    assert(refused("U123", true, ""));
    assert(refused("U123", true, "U321"));
    assert(refused("DU123,DU124", false, ""));
    assert(!refused("U123", true, "U123"));
    init();
    out.clear();
    connect("DU123,");
    assert(!e.ready());
    recv(62);
    recv(53);
    recv(102);
    assert(e.ready());
    assert(out.size() == 5 && number(out.front().substr(4)) == 271);
    recv(94, i(1, 90000000) + d(2, -3) + d(3, -4) + d(4, 1));
    assert(e.realized == 1 && e.daily == -3 && e.unrealized == -4);
    auto contract = stock("ABC", "SMART", 123);
    auto qualify = [&] {
        e.load("ABC");
        recv(10, i(1, e.lookup) + s(2, contract) + s(3, s(2, "0.01") + s(4, "SMART,ARCA,ISLAND")));
        recv(52, i(1, e.lookup));
    };
    auto quote = [&](double b, double a) {
        recv(58, i(1, e.feed) + i(2, 1));
        recv(1, i(1, e.feed) + i(2, 1) + d(3, b));
        recv(1, i(1, e.feed) + i(2, 2) + d(3, a));
    };
    auto plan = [&](int a) { return e.plan(a, "100", true, "2", "ARCA", 11500); };
    {
        e.load("ABC");
        auto details = s(2,"0.01") + s(4,"SMART,ARCA") +
            s(58,s(1,"i189")+s(2,"No Opening Trades")) + s(58,s(1,"i69")+s(2,"Microcap"));
        recv(10, i(1,e.lookup)+s(2,contract)+s(3,details));
        recv(52, i(1,e.lookup));
        quote(4.91,4.92);
        assert(e.nt.text=="i189 No Opening Trades / i69 Microcap");
        assert(plan(0).error.find("NT /")!=string::npos);
        e.pos[123]=50;
        assert(!plan(0).error.empty() && plan(1).error.empty() && plan(2).error.empty());
        e.pos[123]=-50;
        assert(plan(2).error.empty() && plan(2).side=="BUY");
        e.pos.clear();
        assert(!restriction(s(2,"0.01")) && !restriction(s(58,"")));
        assert(restriction(s(58,s(1,"newCode"))));
    }
    qualify();
    assert(!e.nt);
    assert(!plan(0).error.empty());
    assert(wire::number(out[out.size() - 2].substr(4)) == 259);
    assert(wire::Msg(out[out.size() - 2].substr(8)).n(1) == 3);
    auto tick = [&](int field, double px) { recv(1, i(1, e.feed) + i(2, field) + d(3, px)); };
    tick(66, 4.91);
    tick(67, 4.92);
    tick(68, 4.915);
    tick(75, 4.88);
    recv(58, i(1, e.feed) + i(2, 3));
    assert(e.bid == 4.91 && e.ask == 4.92 && e.last == 4.915 && e.previousClose == 4.88);
    assert(e.paper() && e.allowArm() && plan(0).qty == 20 && plan(0).px == 4.94);
    assert(e.plan(0, "1", false, "2", "ARCA", 90000).qty == 1);
    Engine real = e;
    real.live = true;
    real.account = real.expected = "U111";
    assert(!real.allowArm() && !real.plan(0, "1", false, "2", "ARCA", 11500).error.empty());
    real.armed = true;
    real.marketType(3);
    assert(real.armed && !real.allowArm());
    real.marketType(1);
    assert(real.allowArm() && isnan(real.ask));
    assert(!real.plan(0, "10", false, "2", "ARCA", 11500, 0, "5.25").error.empty());
    {
        Engine paper = e;
        paper.marketType(1);
        paper.armed = true;
        assert(!paper.book());
        auto manual = [&](string limit) {
            return paper.plan(0, "100", true, "99", "ARCA", 11500, 1, limit);
        };
        for (string bad : {"", "0", "5.", "4.567", "1.2.3", "-1", "NaN", "10000000"})
            assert(!manual(bad).error.empty());
        auto t = manual("5.25");
        assert(t.manual && t.qty == 19 && t.px == 5.25);
        paper.place(t, "ARCA");
        assert(paper.rows.size() == 1 && paper.rows.back().limit == 5.25);
    }
    recv(58, i(1, e.feed) + i(2, 1));
    assert(isnan(e.bid) && isnan(e.last) && isnan(e.previousClose));
    recv(58, i(1, e.feed) + i(2, 2));
    tick(4, 4.90);
    assert(e.last == 4.90 && e.feedLabel() == "FROZEN" && !plan(0).error.empty());
    recv(58, i(1, e.feed) + i(2, 4));
    tick(68, 4.89);
    assert(e.last == 4.89 && e.type == 4 && !plan(0).error.empty());
    quote(4.98, 5);
    e.armed = true;
    tick(66, 4.00);
    assert(e.armed && e.type == 3 && isnan(e.ask));
    e.armed = false;
    quote(4.98, 5);
    assert(plan(0).qty == 19 && plan(0).px == 5.02);
    assert(!plan(1).error.empty() && !plan(2).error.empty());
    assert(e.plan(0, "1", false, "0", "ARCA", 21001).error.empty());
    {
        Engine live = e;
        live.live = true;
        live.account = live.expected = "U111";
        live.armed = true;
        live.applyTick(1, 4.97, 999999);
        assert(live.liveBook() && live.plan(0, "1", false, "0", "ARCA", 1000000).px == 5);
        live.receive(4, i(1, live.feed) + i(3, 10197), 1000001);
        assert(live.armed && !live.book() &&
               !live.plan(0, "1", false, "0", "ARCA", 1000001).error.empty());
    }
    assert(!e.plan(0, "1", false, "0", "IEX", 11000).error.empty());
    for (string v : {"0", "-1", "1.5", "nan", "10xyz", "1e2", ""})
        assert(!e.plan(0, v, false, "1", "ARCA", 11000).error.empty());
    quote(5.1, 5);
    assert(!plan(0).error.empty());
    quote(4.98, 5);
    recv(58, i(1, e.feed) + i(2, 3));
    assert(!plan(0).error.empty());
    quote(4.98, 5);
    e.place(plan(0), "ARCA");
    assert(e.rows.empty());
    e.armed = true;
    e.place(plan(0), "ARCA");
    assert(e.rows.size() == 1 && !plan(0).error.empty());
    auto bytes = out.back();
    assert(number(bytes) == bytes.size() - 4 && number(bytes.substr(4)) == 203);
    if (argc == 2)
        ofstream(argv[1], ios::binary).write(bytes.data(), bytes.size());
    Msg m(bytes.substr(8)), o(m.t(3)), c(m.t(2));
    assert(c.t(8) == "ARCA" && o.n(66) && o.n(19) && o.t(12) == "DU123" && o.t(6) == "19" &&
           o.real(9) == 5.02);
    recv(5, bytes.substr(8) + s(4, s(1, "Submitted")));
    assert(e.rows.size() == 1);
    auto status = [&](string st, string filled) {
        recv(3, i(1, 40) + s(2, st) + s(3, filled) + s(4, "12") + d(5, 5.01) + i(6, 500) + i(9, 37));
    };
    recv(11, s(2, contract) +
                 s(3, i(1, 40) + s(4, "DU123") + i(9, 500) + i(10, 37) + s(12, "7") + d(13, 5.01)));
    assert(e.rows[0].filled == 7 && e.rows[0].left == 12);
    status("Submitted", "7");
    assert(e.rows[0].left == 12);
    e.cancel(e.rows[0]);
    assert(number(out.back().substr(4)) == 204);
    status("Cancelled", "7");
    assert(!plan(0).error.empty());
    auto position = [&](string n) { recv(61, s(1, "DU123") + s(2, contract) + s(3, n)); };
    position("7");
    assert(e.portfolio.at(123).symbol == "ABC" && e.portfolio.at(123).stockUSD && e.pos.at(123) == 7);
    {
        Engine multi = e;
        auto other = stock("DEF", "SMART", 998);
        auto update = [&](string qty) {
            multi.receive(61, s(1, "DU123") + s(2, other) + s(3, qty) + d(4, 40.1), 11000);
        };
        update("21");
        assert(multi.watchPositions(11000));
        assert(multi.watchPositions(11300));
        auto &holding = multi.portfolio.at(998);
        Msg subscription(out.back().substr(8));
        assert(number(out.back().substr(4)) == 294 && subscription.n(1) == holding.pnlReq &&
               subscription.t(2) == "DU123" && subscription.n(4) == 998);
        assert(holding.average == 40.1 && multi.portfolio.at(123).pnlReq > 0);
        auto pnl = [&](string amount, double daily, double value) {
            multi.receive(95, i(1, holding.pnlReq) + s(2, amount) + d(3, daily) + d(6, value), 11400);
        };
        pnl("21", -12.5, 878.50);
        assert(holding.dayText(21) == "-12.50" && holding.marketValue(21, 41) == 878.50);
        assert(multi.watchPositions(11600));
        int req = holding.request;
        multi.receive(10, i(1, req) + s(2, other) + s(3, s(2, "0.01") + s(4, "ISLAND,SMART")), 11000);
        multi.receive(52, i(1, req), 11000);
        int feed = multi.portfolio.at(998).feed;
        multi.receive(58, i(1, feed) + i(2, 1), 11000);
        multi.receive(1, i(1, feed) + i(2, 1) + d(3, 41.8), 11000);
        multi.receive(1, i(1, feed) + i(2, 2) + d(3, 41.9), 11000);
        Engine ctx = multi;
        static_cast<Market &>(ctx) = multi.portfolio.at(998);
        auto exit = ctx.plan(2, "", false, "5", "ISLAND", 11010);
        assert(exit.qty == 21 && exit.side == "SELL" && exit.px == 41.75);
        assert(ctx.plan(2, "", false, "5", "ISLAND", 22000).error.empty());
        assert(!ctx.plan(2, "", false, "5", "ARCA", 11000).error.empty());
        multi.placeOn(ctx, exit, "ISLAND");
        assert(multi.rows.back().con == 998 && multi.con == 123 && multi.holding() == 7);
        update("0");
        assert(holding.closed && holding.dayText(0) == "~-12.50" && holding.marketValue(0, NAN) == 0 &&
               multi.portfolio.size() == 2 && number(out.back().substr(4)) == 202);
        pnl("0", -13.01, 0);
        pnl("21", 99, 700);
        assert(holding.dayText(0) == "-13.01" && multi.pos.at(998) == 0 && !multi.watchPositions(12000));
        update("4");
        assert(!holding.closed && holding.dayText(4) == "--" && holding.marketValue(4, 10) == 40 &&
               multi.watchPositions(12500));
        pnl("4", 4, 40);
        pnl("0", 5.5, 0);
        assert(multi.pos.at(998) == 4);
        update("0");
        assert(holding.dayText(0) == "5.50");
    }
    assert(plan(2).qty == 7 && plan(2).px == 4.96 && plan(2).side == "SELL");
    assert(!plan(1).error.empty());
    position("-8");
    assert(plan(2).side == "BUY" && plan(2).qty == 8);
    position("7.25");
    assert(!plan(2).error.empty());
    int old = e.feed;
    qualify();
    recv(1, i(1, old) + i(2, 1) + d(3, 10));
    assert(isnan(e.bid) && e.armed);
    recv(58, i(1, e.feed) + i(2, 3));
    assert(!e.checkHistory(14999) && e.checkHistory(15000) && !e.checkHistory(20000));
    assert(number(out.back().substr(4)) == 220);
    if (argc == 2)
        ofstream(string(argv[1]) + ".hist", ios::binary).write(out.back().data(), out.back().size());
    int barReq = e.quotes.barReq;
    recv(17,
         i(1, barReq) + s(2, s(1, "1735689600") + d(5, 100)) + s(2, s(1, "1735689660") + d(5, 102.25)));
    assert(e.quotes.barClose == 102.25 && e.quotes.barTime() == "2025-01-01 00:01 UTC");
    assert(isnan(e.last) && !plan(0).error.empty());
    recv(4, i(1, e.feed) + i(3, 10167) + s(4, "secret-text"));
    assert(e.report().find("secret-text") == string::npos && e.report().find("DU123") == string::npos);
    assert(e.report().find("10167x1") != string::npos);
    tick(68, 123.25);
    assert(e.quotes.prices == 1 && e.last == 123.25);
    qualify();
    recv(17, i(1, barReq) + s(2, s(1, "1735689720") + d(5, 33)));
    assert(isnan(e.quotes.barClose) && e.quotes.prices == 0);
    quote(4.98, 5);
    assert(!e.checkHistory(20000));
    e.today = "20260102";
    auto completed = [&](string date) {
        recv(101, s(1, contract) + s(2, s(12, "DU123") + s(5, "SELL") + s(6, "3") + i(3, 700)) +
                      s(3, s(1, "Filled") + s(29, date)));
    };
    completed("20260101 09:00");
    assert(e.rows.size() == 1);
    completed("20260102 10:00");
    assert(e.rows.size() == 2 && e.rows.back().done);
    // Replay the TSLA case: zero stream callbacks, a historical bar, then advisory 2188.
    qualify();
    int silent = e.feed;
    assert(!e.retryStream(15999));
    assert(e.checkHistory(15000));
    int hist = e.quotes.barReq;
    recv(17, i(1, hist) + s(2, s(1, "1797538740") + d(5, 376.21)));
    recv(4, i(1, hist) + i(3, 2188));
    assert(e.quotes.historyState == "received" && e.quotes.barClose == 376.21 && e.quotes.messages == 0);
    assert(e.retryStream(16000) && e.feed != silent && e.quotes.barReq == hist);
    assert(number(out[out.size() - 3].substr(4)) == 202 && number(out.back().substr(4)) == 201);
    recv(1, i(1, silent) + i(2, 68) + d(3, 400));
    assert(isnan(e.last) && e.quotes.ignoredTicks == 1);
    assert(!e.retryStream(25999) && e.retryStream(26000) && e.retryStream(46000) &&
           !e.retryStream(99999));
    assert(!e.checkHistory(74999) && e.checkHistory(75000));
    recv(4, i(1, e.quotes.barReq) + i(3, 2188));
    recv(17, i(1, e.quotes.barReq) + s(2, s(1, "1797538800") + d(5, 376.41)));
    assert(e.quotes.barClose == 376.41 && isnan(e.last) && !plan(0).error.empty());
    recv(58, i(1, e.feed) + i(2, 3));
    tick(68, 376.55);
    assert(!e.checkHistory(140000) && e.last == 376.55 && !plan(0).error.empty());
    qualify();
    quote(4.98, 5);
    assert(!e.retryStream(21000) && !e.checkHistory(21000));
    bool bad = false;
    try {
        Msg x(string("\x0a\x40", 2));
    } catch (...) {
        bad = true;
    }
    assert(bad);
    cout << "stonker engine and wire checks passed.\n";
}
