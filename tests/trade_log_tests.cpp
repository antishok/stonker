#include "trading/engine.hpp"
#include <cassert>
#include <iostream>
using namespace wire;

int main() {
    namespace fs = std::filesystem;
    auto file = fs::temp_directory_path() /
                ("stonker-trades-" + to_string(chrono::steady_clock::now().time_since_epoch().count()));
    stonkerLog.start(file);
    Engine e;
    e.transmit = [](string) {};
    e.account = "DU1234567";
    e.rows.emplace_back();
    auto &r = e.rows.back();
    r.symbol = "ABC";
    r.side = "SELL";
    r.source = "manual";
    r.id = 14;
    r.qty = 350;
    r.client = 37;
    r.con = 123;
    auto contract = stock("ABC", "SMART", 123);
    auto exec = [&](string key, string qty, string total, double px, double avg, int req) {
        auto x = i(1, 14) + s(2, key) + s(3, "20261224 09:12:13") + s(4, e.account) +
                 s(5, "ARCA") + s(6, "SLD") + s(7, qty) + d(8, px) + i(10, 37) +
                 s(12, total) + d(13, avg);
        e.receive(11, i(1, req) + s(2, contract) + s(3, x), 1000);
    };
    auto fee = [&](string key, double amount, double pnl) {
        e.receive(59, s(1, key) + d(2, amount) + s(3, "USD") + d(4, pnl), 1010);
    };
    fee("first", .5, 11.54321);
    exec("first", "100", "100", 4.123456789, 4.123456789, -1);
    assert(r.fees == .5 && e.dayFees == .5 && !r.feePending());
    exec("first", "100", "100", 4.123456789, 4.123456789, -1);
    assert(r.fees == .5 && e.dayFees == .5 && !r.feePending());
    exec("second", "250", "350", 4.12, 4.12098765, -1);
    assert(r.feePending() && e.feesPending);
    fee("second", 1.25, 9.25);
    assert(r.fees == 1.75 && e.dayFees == 1.75 && !r.feePending());
    fee("second", 1.25, 9.25);
    assert(r.fees == 1.75 && e.dayFees == 1.75 && !r.feePending());
    assert(r.done && r.filled == 350);
    e.executionRequest = 123456;
    exec("older", "250", "350", 4.12, 4.12098765, e.executionRequest);
    fee("older", 1.25, 1.7976931348623157e308);
    fee("unknown", 15, 100);
    e.receive(4, i(1, 14) + i(3, 201) + s(4, "Rejected DU1234567\nU9876543 test") +
                       s(5, "sensitive-json"), 1020);
    auto pnl = i(1, 90000000) + d(2, 63.98) + d(3, 0) + d(4, 63.98);
    e.receive(94, pnl, 1030);
    e.receive(94, pnl, 1031);
    e.pos[123] = 0;
    auto &p = e.portfolio[123];
    p.symbol = "ABC";
    p.pnlReq = 981;
    e.receive(95, i(1, 981) + s(2, "0") + d(3, 22.2) + d(4, 0) + d(5, 22.2), 1100);
    stonkerLog.stop();
    fee("second", 1.5, 9.0);
    assert(e.dayFees == 3.25);
    fee("second", 1.5, 9.0);
    assert(e.dayFees == 3.25);
    // A prior day's execution can have the same account and a delayed fee.
    auto old = i(1, 72) + s(2, "prior") + s(3, "20261223 09:12:13") + s(4, e.account) +
               s(7, "100") + i(10, 37);
    e.receive(11, i(1, e.executionRequest) + s(2, contract) + s(3, old), 1200);
    fee("prior", 7.0, 0.);
    assert(e.dayFees == 3.25);

    ifstream f(file);
    string log((istreambuf_iterator<char>(f)), {});
    f.close();
    fs::remove(file);
    for (string token : {"BrokerFill ABC id=14 execId=first", "source=manual replay=0 shares=100 price=4.123456789",
                         "avg=4.12098765 side=SELL", "BrokerFees ABC id=14 execId=second",
                         "commissionAndFees=0.5 currency=USD brokerRealizedPnL=11.54321",
                         "brokerRealizedPnL=--", "replay=1 shares=250", "code=201 text=Rejected",
                         "BrokerPnL account realized=63.98 daily=63.98 unrealized=0",
                         "BrokerPnL ticker=ABC shares=0 realized=22.2"}) {
        assert(log.find(token) != string::npos && log.find(token) == log.rfind(token));
    }
    for (string token : {"DU1234567", "U9876543", "sensitive-json", "execId=unknown"})
        assert(log.find(token) == string::npos);
    cout << "Trade precision, commissions, replay, privacy, rejection and P&L logging passed.\n";
}
