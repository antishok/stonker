#include "trading/engine.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
int main() {
    constexpr int64_t epoch = 1797816097000LL;
    BrokerClock c;
    assert(!c.fresh(1000) && c.poll(1000) == 105 && !c.poll(1001));
    assert(!c.accept(49, epoch / 1000, 1002));
    assert(c.accept(109, epoch - 5, 1010, (epoch - 18000) * 1000));
    assert(c.rtt == 10 && c.offsetMs == 18000 && c.ms(1010) == epoch);
    assert(c.seconds(2010) == epoch / 1000 + 1);
    // Windows corrects its clock. The projected UTC continues to advance once.
    assert(!c.poll(61009) && c.poll(61010) == 105);
    assert(c.accept(109, epoch + 60005, 61020, (epoch + 60010) * 1000));
    assert(c.offsetMs == 0 && c.ms(61020) == epoch + 60010);
    assert(c.poll(121020) == 105);
    assert(c.accept(109, epoch + 119910, 121020, (epoch + 120010 + 25000) * 1000));
    assert(c.offsetMs == -25100);
    for (uint64_t n = 121020; n < 126022; ++n)
        assert(c.ms(n + 1) >= c.ms(n));
    assert(c.ms(126020) == epoch + 124910);
    assert(c.poll(181020) == 105);
    assert(!c.accept(109, epoch + 190000, 181025)); // outlier
    assert(!c.accept(109, epoch + 180000, 181540)); // delayed
    assert(c.poll(183020) == 49);
    assert(!c.accept(109, epoch + 182010, 183021)); // late response
    assert(c.accept(49, epoch / 1000 + 182, 183022));
    assert(c.coarse && c.fresh(483021) && !c.fresh(483022));
    assert(c.ms(483022) == epoch + 482501);
    Engine e;
    vector<string> sent;
    e.transmit = [&](string s) { sent.push_back(s); };
    e.syncClock(0);
    assert(sent.empty());
    e.next = 1;
    e.orders = e.positions = e.synced = e.history = true;
    e.syncClock(500);
    assert(sent.size() == 1 && sent[0] == packet(be(305)));
    e.receive(109, i(1, epoch), 508);
    assert(e.broker.ms(508) == epoch + 4 && e.broker.fresh(508));
    e.syncClock(60508);
    e.syncClock(62508);
    assert(sent.size() == 3 && sent.back() == packet(be(249)));
    e.receive(49, i(1, epoch / 1000 + 62), 62510);
    assert(e.broker.coarse);
    e = Engine{};
    assert(!e.broker.fresh(62510));
    cout << "Broker time: skew, PC correction, fallback, outliers, stale sync and reconnect passed.\n";
}
