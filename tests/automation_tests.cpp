#include "automation/controller.hpp"
#include <cassert>
#include <iostream>
using namespace autom;
using namespace wire;
constexpr Stamp utc = 1735826400; // Jan 2, 2025 14:00 UTC
struct Run {
    Engine e;
    Controller c{e};
    vector<int> sent;
    Config cfg;
    Run(bool shadow = false, bool once = false, Config initial = {}, bool realistic = false, bool live = false) : cfg(initial) {
        cfg.stopAfterTrade = once;
        e.synced = e.positions = e.orders = e.history = e.subscribed = true;
        e.live = live;
        e.account = live ? "U123" : "DU123";
        if (live) e.expected = e.account;
        e.symbol = "ABC";
        e.venues = "SMART";
        e.feed = 100;
        e.type = 1;
        e.tick = .01;
        e.con = 51;
        e.next = 17;
        book(4.93);
        e.transmit = [&](string x) {
            int id = number(x.substr(4)) - 200;
            sent.push_back(id);
            if (id == 3) {
                Msg m(x.substr(8)), o(m.t(3));
                assert(o.t(8) == "LMT" && o.n(19) && !o.dbl.count(10));
            }
        };
        cfg.v[kmode] = !shadow;
        if (!realistic) cfg.v[kshadowBook] = 0; // Existing instant-fill tests
        cfg.v[kmacd] = cfg.v[ksignal] = cfg.v[kvwap] = cfg.v[kema] = 0;
        cfg.v[kdistance] = 5;
        c.start(cfg, "SMART", 1000, utc);
        assert(c.d.active);
    }
    void book(double bid, uint64_t now = 1000) {
        e.bid = bid;
        e.ask = bid + .01;
        e.bt = e.at = now;
    }
    void in(int id, string body, uint64_t t = 1010) {
        c.observe(id, body, t, utc);
        e.receive(id, body, t);
    }
    void history() {
        auto bar = [](int offset, double o, double h, double l, double close) {
            return s(2, s(1, to_string(utc - offset)) + d(2, o) + d(3, h) + d(4, l) + d(5, close) +
                            s(6, "100") + s(7, fmt(close)));
        };
        in(17, i(1, c.hist) + bar(120, 4, 4.3, 4, 4.2) + bar(60, 4.2, 4.5, 4.2, 4.5));
        in(108, i(1, c.hist));
        in(17, i(1, c.fine) + bar(60, 4.4, 4.5, 4.4, 4.5) + bar(30, 4.5, 5.02, 4.5, 4.98) +
                   bar(20, 4.98, 4.99, 4.88, 4.9) + bar(10, 4.9, 4.93, 4.84, 4.86));
        in(108, i(1, c.fine));
        assert(c.warm && c.s.high == 5.02 && c.s.vol == 500);
    }
    void tick(double px, Stamp stamp = utc, int shares = 50) {
        in(99, i(1, c.ticks) + i(2, 1) + s(3, i(1, stamp) + d(3, px) + s(4, to_string(shares))));
    }
    void buy() {
        history();
        tick(4.94);
        tick(4.94);
        c.step(1020, utc);
        assert(c.d.exposed && abs(c.stop - 4.83) < 1e-7 && c.candidate.count == 2);
    }
    void status(int id, string status, int qty, double px) {
        in(3, i(1, id) + s(2, status) + s(3, to_string(qty)) + s(4, "0") + d(5, px) + i(9, 37));
    }
    void pos(int qty) {
        in(61, s(1, e.account) + s(2, stock("ABC", "SMART", 51)) + s(3, to_string(qty)) + d(4, 4.94));
    }
};
int main() {
    // Real order encoder with an in-memory transport only. Scanner borrows Last
    // and owns its L1 through an exit even if the recorder is stopped.
    for(bool live:{false,true})for(bool delayed:{false,true}){
        Run signal(true,false,{},delayed), broker(false,false,{},false,live);
        auto &b=broker.c;
        auto &e=broker.e;
        b.end("reset");
        e.symbol="OTHER";e.con=53;
        int id=e.acquireLast(51,"ABC",18000);
        broker.sent.clear();
        int calls=0;
        signal.c.signalsOnly=true;
        signal.c.accepted=[&](const Controller &from){
            ++calls;
            assert(!b.follow(from,"BAD",1020,utc));
            assert(!b.follow(from,"SMART",9000,utc));
            assert(b.follow(from,"SMART",1020,utc));
            assert(!b.follow(from,"SMART",1020,utc));
        };
        signal.history(); signal.tick(4.94); signal.c.step(1020,utc);
        assert(!signal.c.d.exposed && !signal.c.d.pendingBuy);
        assert(calls==1 && b.d.exposed && !b.d.shadow && b.d.mode==(live?2:1));
        assert(b.ticks==id && e.lastFeeds[51].users==2 && e.pinned.con==51 && e.con==53);
        assert(count(broker.sent.begin(),broker.sent.end(),3)==1);
        assert(!count(signal.sent.begin(),signal.sent.end(),3));
        assert(e.rows.back().symbol=="ABC" && e.rows.back().side=="BUY" && b.ledger.pending);
        e.releaseLast(id);
        if(delayed){
            int n=e.rows.front().qty;
            broker.status(17,"Filled",n,4.94);
            broker.pos(n);
            b.step(1030,utc);
            assert(b.qty==n);
            e.pinned.bid=4.80;e.pinned.ask=4.81;
            b.observeBid(4.80);
            b.step(1050,utc);
            assert(e.rows.size()==2 && e.rows.back().side=="SELL" && e.rows.back().qty==n);
            broker.status(18,"Filled",n,4.80);
            broker.pos(0);
            b.step(1100,utc);
            assert(!b.d.active && !b.ledger.pending && b.ledger.lost>0 && !e.pinned.con);
            continue;
        }
        b.disarm(1030);
        assert(b.d.active && b.cancelling && e.lastFeeds[51].users==1);
        broker.status(17,"Cancelled",0,0);
        b.step(1040,utc);
        b.step(4000,utc+3);
        assert(!b.d.active && !e.pinned.con && !e.lastFeeds[51].users && !b.ledger.pending);
    }
    // Identical breakout through real tick decoding. The threshold includes the crossing print.
    for (int shares : {9999,10000}) for (bool early : {false,true}) {
        PullbackTrial rule{10000,early};
        Run r(true);
        r.c.trial=&rule;
        r.history();
        r.tick(4.94,utc,shares);
        r.c.step(1020,utc);
        assert(r.c.d.exposed==(shares==10000));
        if (!r.c.d.exposed) continue;
        r.book(4.89,3010);
        r.in(99,i(1,r.c.ticks)+i(2,1)+s(3,i(1,utc)+d(3,4.89)+s(4,"500")),3010);
        r.c.step(3019,utc);
        assert(r.c.d.exposed);
        r.c.step(3020,utc);
        assert(r.c.d.exposed!=early && r.c.d.stats().trades==int(early));
        assert(count(r.sent.begin(),r.sent.end(),3)==0);
    }
    for(int mode : {0,1,2}){
        Run r(mode==0,false,{},false,mode==2);
        r.e.nt={"i69 restricted","NT / Microcap"};
        r.c.step(1010,utc);
        assert(!r.c.d.active && !r.c.d.exposed);
        r.c.start(r.cfg,"SMART",1020,utc);
        assert(!r.c.d.active && r.c.d.status.find("NT /")!=string::npos);
        assert(count(r.sent.begin(),r.sent.end(),3)==0);
    }
    {
        Run r(true);
        r.buy();
        r.e.nt={"i128 risk","NT / Closing only"};
        r.book(4.80,1100);
        r.c.step(1100,utc);
        assert(!r.c.qty && r.c.d.stats().trades==1);
    }
    {
        Config cfg;
        assert(cfg.v[kfloorStart] == 0 && cfg.v[kfloorGap] == 1.5);
        assert(!cfg.set(kfloorStart, "-1") && !cfg.set(kfloorGap, "0") && !cfg.set(kfloorGap, "1%"));
        assert(cfg.set(ktarget, "3") && cfg.set(ktrim, "25"));
        Run off(true, false, cfg);
        off.buy();
        off.book(5.26);
        off.c.step(1100, utc);
        assert(off.c.stopKind == "initial");
        assert(cfg.set(kfloorStart, "2.5") && cfg.set(kfloorGap, "1.5"));
        for (int mode : {0, 1, 2}) {
            Run r(mode == 0, false, cfg, false, mode == 2);
            r.buy();
            if (mode) {
                int n = r.e.rows.front().qty;
                r.status(17, "Filled", n, 4.94);
                r.pos(n);
            }
            // Estimated fees move activation just beyond 5.25.
            r.book(5.25);
            r.c.step(1100, utc);
            assert(r.c.stopKind == "initial");
            r.book(5.26);
            r.c.step(1200, utc);
            assert(r.c.stopKind == "profit-floor" && abs(r.c.stop - 5.08) < 1e-7 && !r.c.trimmed);
            r.book(5.18);
            r.c.step(1300, utc);
            assert(abs(r.c.stop - 5.08) < 1e-7 && !r.c.closing);
            r.tick(5.08);
            assert(r.c.closing && r.c.exitReason == "profit-floor-stop-trade");
        }
        Run r(true, false, cfg);
        r.buy();
        int n = r.c.qty;
        r.book(5.40);
        r.c.step(1100, utc);
        assert(r.c.qty == n - cfg.trimShares(n) && abs(r.c.stop - 5.22) < 1e-7);
        r.book(5.50);
        r.c.step(1200, utc);
        assert(abs(r.c.stop - 5.32) < 1e-7);
        r.book(6.00);
        r.c.step(4000, utc);
        assert(abs(r.c.stop - 5.32) < 1e-7);
        r.book(5.32, 4010);
        r.c.step(4010, utc);
        assert(!r.c.d.exposed && r.c.ledger.lost == 0);
    }
    {
        Config cfg;
        assert(cfg.v[kminPrint] == 0 && !cfg.set(kminPrint, "-1") && !cfg.set(kminPrint, "1.5"));
        assert(cfg.set(kminPrint, "100") && cfg.set(ktarget, "2.5"));
        for (int mode : {0, 1, 2}) {
            Run r(mode == 0, false, cfg, false, mode == 2);
            r.history();
            r.tick(4.94);
            r.c.step(1011, utc);
            r.tick(4.94);
            assert(r.c.waitingPrint && !r.c.signal && !r.c.d.exposed && !r.c.d.pendingBuy);
            assert(r.c.candidate.reason == "Waiting for minimum print" && r.c.s.vol == 600);
            r.tick(4.94, utc, 100);
            r.tick(4.94, utc, 1);
            assert(r.c.signal && !r.c.waitingPrint);
            r.c.step(1020, utc);
            if (mode == 0) {
                assert(r.c.d.exposed && r.c.target >= r.c.avg + 2.5 * r.c.risk);
                r.tick(4.80, utc, 1);
                assert(r.c.closing);
            } else {
                assert(r.c.order >= 0);
            }
        }
        Run rejected(true, false, cfg);
        rejected.history();
        rejected.tick(4.94);
        rejected.e.bid = 4.60; // Widen spread while keeping the ask fixed.
        rejected.tick(4.94, utc, 200);
        assert(!rejected.c.signal && !rejected.c.waitingPrint);
        Run next(true, false, cfg);
        next.history();
        next.tick(4.94);
        assert(next.c.waitingPrint);
        next.tick(4.94, utc + 1, 99);
        assert(next.c.waitingPrint);
        next.tick(4.91, utc + 1);
        assert(!next.c.signal && !next.c.waitingPrint);
        Run expired(true, false, cfg);
        expired.history();
        expired.tick(4.94);
        assert(expired.c.waitingPrint);
        expired.c.observe(99, i(1, expired.c.ticks) + i(2, 1) + s(3, i(1, utc + 10) + d(3, 4.94) + s(4, "100")), 11010, utc + 10);
        assert(!expired.c.waitingPrint && !expired.c.signal);
    }
    {
        Config cfg;
        assert(cfg.v[kcooldownLoss] == 60 && cfg.v[kcooldownWin] == 0);
        assert(!cfg.set(kcooldownLoss, "-1") && !cfg.set(kcooldownWin, "2.5"));
        Run r(true);
        auto &c = r.c;
        r.buy();
        r.book(4.82, 1100);
        c.step(1100, utc);
        assert(!c.d.exposed && c.cooldownUntil == 61100);
        assert(c.d.watch.find("60s remaining") != string::npos);
        auto tick = [&](int sec, double px) {
            uint64_t ms = 1000 + sec * 1000;
            r.book(px - .01, ms);
            c.observe(99, i(1,c.ticks)+i(2,1)+s(3,i(1,utc+sec)+d(3,px)+s(4,"50")), ms, utc+sec);
            c.step(ms, utc+sec);
        };
        double volume = c.s.vol;
        tick(0, 4.94);
        tick(10, 4.85);
        tick(20, 4.86);
        assert(c.s.vol > volume && c.s.latest == utc+20 && !c.signal && !c.d.exposed);
        c.manual = true;
        c.step(61099, utc+60);
        assert(!c.manual && c.d.watch.find("1s remaining") != string::npos);
        c.step(61100, utc+60);
        assert(!c.cooling(61100) && !c.d.exposed && !c.d.pendingBuy && !c.signal);
        assert(c.d.watch.find("Cooldown") == string::npos);
        c.setCooldown(0);
        assert(!c.cooldownUntil);
    }
    {
        Config cfg;
        assert(cfg.set(kcooldownWin, "9"));
        Run r(true, false, cfg);
        r.buy();
        r.c.closeFor("profit");
        r.book(5.10, 1200);
        r.c.step(1200, utc);
        assert(!r.c.d.exposed && r.c.cooldownUntil == 10200);
        assert(r.c.d.watch.find("profit") != string::npos);
    }
    // A penny gross gain can be a net loss. Split executions must not multiply minimum fees.
    for (bool live : {false, true}) {
        Config cfg;
        cfg.v[kchopMode] = 1;
        cfg.v[kfeeMin] = 1;
        cfg.v[kcooldownWin] = 7;
        Run r(false, false, cfg, false, live);
        auto &c = r.c;
        r.buy();
        int n = r.e.rows.front().qty;
        r.status(17, "Submitted", 5, 4.94);
        r.status(17, "Filled", n, 4.94);
        r.pos(n);
        c.step(1030, utc);
        c.closeFor("test");
        r.book(4.95, 1050);
        c.step(1050, utc);
        r.status(18, "Filled", n, 4.95);
        r.pos(0);
        c.step(1100, utc);
        assert(c.d.active && !c.d.exposed && c.s.filterChop());
        assert(abs(c.ledger.lost - (2. - n * .01)) < 1e-7);
        assert(c.cooldownUntil == 61100);
        auto &buy = r.e.rows.front();
        auto &sell = r.e.rows.back();
        buy.feeShares = n;
        buy.fees = .01;
        sell.feeShares = 1;
        sell.fees = .01;
        ++r.e.feeRevision;
        c.reconcileFees();
        assert(abs(c.ledger.lost - max(0., 1.01 - n * .01)) < 1e-7);
        sell.feeShares = n;
        ++r.e.feeRevision;
        c.reconcileFees();
        assert(!c.s.filterChop() && c.ledger.lost < 1e-7);
        assert(c.cooldownUntil == 8100);
        sell.fees = n * .01;
        ++r.e.feeRevision;
        c.reconcileFees();
        ++r.e.feeRevision;
        c.reconcileFees();
        assert(c.s.filterChop() && abs(c.ledger.lost - .01) < 1e-7);
        assert(c.cooldownUntil == 61100);
        // The next connection can reuse order IDs. Its reports must never reprice this trade.
        r.e.tradeLog = make_shared<TradeLog>();
        sell.fees = 100;
        ++r.e.feeRevision;
        c.reconcileFees();
        assert(abs(c.ledger.lost - .01) < 1e-7);
    }
    {
        Config cfg;
        assert(!cfg.v[kchopMode] && cfg.v[kchopBars] == 12 && cfg.v[kchop] == 30);
        assert(!cfg.set(kchopBars, "2") && !cfg.set(kchop, "101") && !cfg.set(kchopMode, "3"));
        assert(cfg.set(kchopMode, "2") && cfg.set(kchopBars, "3"));
        Run r(true, false, cfg);
        r.history();
        r.tick(4.94);
        auto &st = r.c.s;
        assert(!r.c.signal && r.c.candidate.reason == "Chop filter warming up");
        auto &bars = st.entry.bars;
        bars.clear();
        auto add = [&](double close, double high) {
            bars.push_back({utc + 10 * Stamp(bars.size()), close, high, close, close, 100, close*100});
        };
        add(4.60,4.60);
        add(4.90,4.90);
        add(4.70,4.75);
        add(5.00,5.02);
        add(4.90,4.93);
        add(4.94,4.94);
        auto plan = [&]() { return st.evaluate(4.93,4.94,.01,50,5.02); };
        assert(abs(st.efficiency(3,3)-50)<1e-7);
        st.cfg.v[kchop] = 50;
        assert(plan().reason.empty());
        st.cfg.v[kchop] = 51;
        assert(plan().reason == "Choppy or falling run");
        assert(plan().detail.find("50.0%") != string::npos);
        st.cfg.v[kchopMode] = 1;
        assert(plan().reason.empty());
        st.lastTradeLost = true;
        assert(plan().reason == "Choppy or falling run");
        bars[0].t -= 10;
        assert(!isfinite(st.efficiency(3,3)));
        bars[0].t += 10;
        for (int i=0; i<4; ++i) bars[i].c = 4.60;
        assert(st.efficiency(3,3)==0);
        bars[3].c = 4.50;
        assert(st.efficiency(3,3)==0);
        bars[3].c = 4.70;
        assert(abs(st.efficiency(3,3)-100)<1e-7);
    }
    {
        Config cfg;
        cfg.v[kchopMode] = 1;
        Run r(true,false,cfg);
        r.buy();
        assert(!r.c.s.filterChop());
        r.book(4.82);
        r.c.step(1060,utc);
        assert(!r.c.qty && r.c.d.active && r.c.s.filterChop());
        r.c.disarm(1100);
        r.c.start(r.cfg,"SMART",18000,utc+17);
        assert(r.c.d.active && !r.c.s.filterChop());
    }
    {
        Config cfg;
        assert(cfg.v[kshadowBook] && cfg.v[kshadowDelay] == 100);
        assert(cfg.trailSeconds() == cfg.seconds());
        assert(cfg.set(ktrailPeriod, "5") && cfg.trailSeconds() == 60);
        assert(!cfg.set(ktrailPeriod, "7") && !cfg.set(kshadowDelay, "-1"));
        assert(cfg.set(kshadowSlip, "1"));
        Run r(true, false, cfg, true);
        auto &c = r.c;
        r.history();
        r.in(1, i(1,100)+i(2,2)+d(3,4.94)+s(4,"40"));
        r.tick(4.94);
        c.step(1020,utc);
        assert(c.d.pendingBuy && !c.qty && !c.d.exposed);
        c.step(1119,utc);
        assert(!c.qty);
        c.step(1120,utc);
        assert(c.qty == 40 && c.initial==40 && abs(c.avg-4.95)<1e-8 && c.d.stats().qty==40);
        assert(c.s.trailing.period==60 && c.s.entry.period==10);
        r.in(1,i(1,100)+i(2,2)+d(3,5.21)+s(4,"50"),1150);
        r.in(1,i(1,100)+i(2,1)+d(3,5.20)+s(4,"8"),1150);
        c.step(1150,utc);
        c.step(1250,utc);
        assert(c.qty==32 && abs(c.d.stats().trade-8*.24)<1e-7);
        c.step(1260,utc);
        r.in(2,i(1,100)+i(2,0)+s(3,"8"),1270);
        c.step(1360,utc);
        assert(c.qty==32); // Same liquidity cannot be sold twice.
        r.in(2,i(1,100)+i(2,0)+s(3,"15"),1370);
        c.step(1370,utc);
        assert(c.qty==20);
        c.step(1380,utc);
        assert(abs(c.stop-4.97)<1e-8);
        c.s.add({utc+10,5.1,5.2,5.1,5.2,100,510});
        c.s.add({utc+20,5.2,5.2,5.2,5.2,100,520});
        c.step(1390,utc);
        assert(abs(c.stop-4.97)<1e-8);
        c.s.add({utc+60,5.1,5.2,5.1,5.2,100,510});
        c.s.add({utc+120,5.2,5.2,5.2,5.2,100,520});
        c.step(1400,utc);
        assert(abs(c.stop-5.1)<1e-8);
        r.in(1,i(1,100)+i(2,1)+d(3,5.08)+s(4,"30"),1410);
        c.step(1410,utc);
        r.in(1,i(1,100)+i(2,1)+d(3,5.01)+s(4,"30"),1490);
        c.step(1510,utc);
        assert(c.qty==20); // prior limit no longer marketable
        c.step(1520,utc);
        c.step(1620,utc);
        assert(c.qty==0 && c.d.stats().trades==1 && c.d.active);
        assert(abs(c.d.stats().lastFees-80*.005045)<1e-8);
        assert(find(r.sent.begin(),r.sent.end(),3)==r.sent.end());
    }
    {
        Config cfg;
        cfg.v[kshadowDelay] = 0;
        Run r(true,true,cfg,true);
        r.e.askShares=60;
        r.buy();
        r.in(1,i(1,100)+i(2,1)+d(3,5.2)+s(4,"100"),1100);
        r.in(1,i(1,100)+i(2,2)+d(3,5.21)+s(4,"100"),1100);
        r.c.step(1100,utc);
        assert(r.c.qty==30);
        r.c.disarm(1110,true);
        r.c.step(1120,utc);
        assert(!r.c.qty && !r.c.d.active);
    }
    for (int reason=0;reason<5;reason++) {
        Run r(true,false,{},true);
        auto &c=r.c;
        r.history();
        r.e.askShares=100;
        r.tick(4.94);
        c.step(1020,utc);
        if(reason==0) r.book(5.01);
        if(reason==1) r.book(4.90);
        if(reason==2) r.e.askShares=0;
        if(reason==3) c.disarm(1040);
        c.step(reason==4?4000:1120,utc);
        assert(!c.qty && !c.d.pendingBuy && !c.d.exposed && !c.d.stats().fees);
        assert(c.d.active==(reason!=3));
    }
    {
        Run r(true, true);
        r.buy();
        auto &c = r.c;
        int n = c.qty;
        assert(n == 111 && abs(c.target - 5.07018) < 1e-8);
        assert(abs(c.d.stats().fees - .005045 * n) < 1e-8);
        r.book(4.95);
        c.disarm(1060, true);
        c.step(1070, utc);
        auto &st = c.d.stats();
        assert(st.lastGross > 0 && st.lastGross < st.lastFees && st.losses == 1);
        assert(abs(c.ledger.lost - (st.lastFees - st.lastGross)) < 1e-8);
        assert(abs(st.fees - n*.01009) < 1e-8);
    }
    {
        Config cfg;
        cfg.v[kfeeMin] = 1;
        Run r(true, true, cfg);
        r.buy();
        assert(r.c.qty == 105);
        r.book(5.12);
        r.c.step(1100, utc);
        r.c.step(1120, utc);
        assert(abs(r.c.stop - 4.97) < 1e-8);
        r.book(4.96);
        r.c.step(1200, utc);
        assert(r.c.d.stats().lastFees == 3);
        cfg.v[kfeeCents] = cfg.v[kfeeMin] = 0;
        Run free(true, true, cfg);
        free.buy();
        assert(free.c.qty == 117 && abs(free.c.target - 5.05) < 1e-8);
    }
    {
        Config cfg;
        assert(cfg.v[kspreadCents] == 1);
        assert(cfg.set(kspread, "0.8"));
        assert(cfg.spreadAllowed(.74, .75));
        assert(cfg.spreadAllowed(.10, .1099));
        assert(!cfg.spreadAllowed(.74, .7501));
        assert(cfg.spreadAllowed(5., 5.04));
        assert(!cfg.spreadAllowed(5., 5.0401));
        assert(!cfg.spreadAllowed(0, .01) && !cfg.spreadAllowed(1, .99));
        assert(!cfg.spreadAllowed(NAN, 1) && !cfg.spreadAllowed(1, INFINITY));
        assert(cfg.set(kspreadCents, "0") && !cfg.spreadAllowed(.74, .75));
        assert(!cfg.set(kspreadCents, "-1"));
        assert(cfg.set(kspreadCents, "0.5") && cfg.spreadAllowed(.2, .205));
        assert(!cfg.spreadAllowed(.2, .2051));
        assert(string(fields[kspreadCents].name) == "spreadCents");
        assert(tabs[1] <= kspreadCents && kspreadCents < tabs[2]);
    }
    for (bool widenLate : {false, true}) {
        Run r(true);
        r.history();
        if (!widenLate)
            r.e.bid = 4.90;
        r.tick(4.94);
        assert(r.c.signal == widenLate);
        r.e.bid = 4.90;
        r.c.step(1020, utc);
        assert(!r.c.d.exposed && r.c.d.active);
        auto &d = r.c.d;
        assert(d.status.find("Spread too wide") == 0);
        assert(d.log.lines->back().find("4.00c") != string::npos);
        assert(d.status.find("max 0.50% or 1.00c") != string::npos);
        auto count = d.log.total;
        r.c.step(1021, utc);
        assert(count == d.log.total);
    }
    for (bool allow : {false, true}) {
        Config cfg;
        cfg.v[kspread] = .1;
        cfg.v[kspreadCents] = allow ? 1 : 0;
        Run r(true, false, cfg);
        assert(r.c.d.active && r.c.d.activeConfig.v[kspreadCents] == (allow ? 1 : 0));
        r.history();
        r.tick(4.94);
        r.c.step(1020, utc);
        assert(r.c.d.exposed == allow);
    }
    // Switching tickets must not change the controller's subscription or order target.
    for (bool shadow : {true, false}) {
        Run r(shadow);
        auto &e = r.e;
        auto &c = r.c;
        auto resolve = [&](string name, int key) {
            r.in(10, i(1, e.lookup) + s(2, stock(name, "SMART", key)) +
                         s(3, s(2, "0.01") + s(4, "SMART")));
            r.in(52, i(1, e.lookup));
            assert(e.subscribed && e.con == key);
        };
        int trades = c.ticks;
        e.load("XYZ");
        assert(e.pinned.feed == 100 && !e.subscribed);
        r.buy();
        if (!shadow) {
            assert(e.rows.back().con == 51 && e.rows.back().symbol == "ABC");
            int n = e.rows.back().qty;
            r.status(17, "Filled", n, 4.94);
            r.pos(n);
            c.step(1030, utc);
            assert(c.d.stats().qty == n);
        }
        resolve("XYZ", 88);
        r.in(58, i(1, e.feed) + i(2, 1));
        r.in(1, i(1, e.feed) + i(2, 1) + d(3, 1.1), 1040);
        r.in(1, i(1, e.feed) + i(2, 2) + d(3, 1.2), 1040);
        c.step(1050, utc);
        assert(c.d.exposed && !c.closing && e.bid == 1.1 && e.autoMarket().bid == 4.93);
        e.armed = true;
        e.place(e.plan(0, "1", false, "0", "SMART", 1050), "SMART");
        assert(e.rows.back().con == 88 && e.rows.back().source == "manual");
        e.load("UNKNOWN");
        r.in(52, i(1, e.lookup));
        assert(!e.subscribed && e.pinned.con == 51);
        r.in(1, i(1, 100) + i(2, 1) + d(3, 4.82), 1100);
        c.step(1100, utc);
        if (!shadow) {
            auto sale = e.rows.back();
            assert(sale.con == 51 && sale.side == "SELL" && sale.limit > 4.7);
            r.status(sale.id, "Filled", sale.qty, 4.82);
            r.pos(0);
            c.step(1200, utc);
        }
        assert(c.d.active && !c.d.exposed && c.d.stats().trades == 1);
        e.load("ABC");
        resolve("ABC", 51);
        assert(e.feed == 100 && !e.pinned.con && e.bid == 4.82 && c.ticks == trades);
        size_t orders = e.rows.size();
        e.place(Ticket{"BUY", "", 1, 4.94}, "SMART");
        assert(e.rows.size() == orders);
        e.load("XYZ");
        c.disarm(1300);
        assert(!c.d.active && !e.pinned.con && r.sent.back() == 2);
    }
    {
        SessionStats st;
        assert(!isfinite(st.sessionReturn(0)));
        st.fill(true, 182, .7393, "CPHI", "18:12:39");
        st.fill(false, 91, .769, "CPHI", "18:13:09");
        assert(abs(st.tradeReturn(91 * (.769 - .7393)) - 100 * .0297 / .7393) < 1e-8);
        st.fill(false, 91, .8078, "CPHI", "18:14:58");
        assert(returnText(st.tradeReturn(0)) == "+6.64%");
        assert(st.fills.lines->back().find("+6.64%") != string::npos);
        st.finish(true);
        assert(returnText(st.lastReturn) == "+6.64%");
        st.fill(true, 100, 5, "XYZ", "18:20:00");
        assert(abs(st.sessionReturn(-10) - (8.9362 - 10) * 100 / 634.5526) < 1e-8);
        st.fill(false, 100, 4.9, "XYZ", "18:21:00");
        st.finish(true);
        assert(returnText(st.lastReturn) == "-2.00%" && returnText(st.sessionReturn(0)) == "-0.17%");
    }
    {
        Config cfg;
        assert(!cfg.set(kage, "1%") && !cfg.set(kslip, "100%") && !cfg.set(kstop, "%"));
        assert(cfg.set(kchase, "0.5%") && abs(cfg.offset(kchase, .74) - .0037) < 1e-9);
        assert(cfg.set(kchase, "3") && cfg.offset(kchase, .74) == .03);
        Run r(true);
        r.history();
        auto &c = r.c.s.cfg;
        assert(c.set(kbuffer, "0.25%") && c.set(kchase, "0.5%") &&
               c.set(kstop, "0.25%") && c.set(kslip, "0.5%"));
        r.tick(4.95);
        auto p = r.c.candidate;
        assert(abs(p.low - 4.84) < 1e-7 && abs(p.stop - 4.82) < 1e-7);
        assert(abs(p.trigger - 4.95) < 1e-7 && abs(p.limit - 4.97) < 1e-7);
        assert(abs(p.perShare - .18419) < 1e-7 && p.qty == 108);
        auto &e = r.e;
        e.pos[e.con] = 100;
        e.tick = .0001;
        r.book(.80);
        auto sale = e.plan(1, "50", false, "0", "SMART", 2000, 0, {}, .5);
        assert(sale.error.empty() && abs(sale.px - .796) < 1e-8);
    }
    {
        auto path = filesystem::temp_directory_path() /
            ("stonker-audit-" + to_string(chrono::steady_clock::now().time_since_epoch().count()));
        stonkerLog.start(path);
        Run r(true, true);
        r.buy();
        r.book(5.10);
        r.c.step(1100, utc);
        r.book(4.93);
        r.c.step(1200, utc);
        r.cfg.set(kslip, "0.5%");
        r.c.start(r.cfg, "SMART", 19000, utc + 18);
        Run broker;
        broker.buy();
        broker.status(17, "Submitted", 12, 4.94);
        broker.status(17, "Submitted", 12, 4.94);
        stonkerLog.stop();
        ifstream in(path);
        string log((istreambuf_iterator<char>(in)), {});
        in.close();
        filesystem::remove(path);
        for (auto &f : fields)
            assert(log.find(" " + string(f.name) + "=") != string::npos);
        for (auto part : {"slip=0.5%", "trigger=4.940000", "buyLimit=4.970000", "pullbackLow=4.840000",
                          "initialStop=4.830000", "riskBudget=20", "riskPerShare=0.180090",
                          "limitedBy=riskBudget", "avgFill=4.940000", "target=5.070180",
                          "reason=first-target", "reason=breakeven-stop-bid", "grossReturn=", "sessionReturn="})
            assert(log.find(part) != string::npos);
        auto match = log.find("fill order=17 side=BUY shares=12");
        assert(match != string::npos && log.rfind("fill order=17 side=BUY shares=12") == match);
    }
    {
        Run r(true);
        auto size = [&](int field, string amount, int feed = 100) {
            r.e.receive(2, i(1, feed) + i(2, field) + s(3, amount), 4000);
        };
        assert(!r.c.fresh(4000));
        for (int field : {5, 8, 69, 70})
            size(field, "100");
        for (auto amount : {"0", "-1", "", "nan", "bad"}) {
            size(0, amount);
            size(3, amount);
        }
        size(0, "120", 101);
        r.e.receive(2, i(1, 100) + s(3, "123"), 4000);
        assert(r.e.bt == 1000 && r.e.at == 1000);
        size(0, "300");
        assert(r.e.bt == 4000 && r.e.at == 1000 && !r.c.fresh(4000));
        size(3, "50");
        assert(r.c.fresh(4000) && !r.c.fresh(6501));
        assert(abs(r.e.bid - 4.93) < 1e-8 && abs(r.e.ask - 4.94) < 1e-8);
        r.e.clearPrices();
        size(0, "300");
        size(3, "100");
        assert(!r.e.book() && !r.e.bt && !r.e.at);
        for (int type : {0, 2, 3, 4}) {
            r.e.setType(type);
            r.book(4.93);
            size(0, "200");
            size(3, "200");
            assert(r.e.bt == 1000 && r.e.at == 1000);
        }
    }
    {
        Run r(true);
        r.history();
        r.tick(4.9);
        r.in(2, i(1, 100) + i(2, 0) + s(3, "300"), 4000);
        r.in(2, i(1, 100) + i(2, 3) + s(3, "200"), 4000);
        r.c.step(4001, utc + 3);
        assert(r.c.d.feed == "Entry paused - waiting for fresh trade");
    }
    {
        Run r(true);
        r.buy();
        r.in(2, i(1, 100) + i(2, 0) + s(3, "100"), 4000);
        r.c.step(4001, utc + 3);
        assert(!r.c.d.alarm && r.c.d.exposed && !r.c.fresh(4001));
        r.in(2, i(1, 100) + i(2, 3) + s(3, "100"), 6600);
        r.c.step(6601, utc + 6);
        assert(r.c.d.alarm && r.c.d.status.find("stale book") != string::npos);
    }
    {
        SessionStats st;
        st.fill(true, 10, 5, "ABC", "11:00:01");
        st.fill(true, 20, 5.3, "ABC", "11:00:02");
        assert(st.qty == 30 && abs(st.avg - 5.2) < 1e-8);
        st.fill(false, 10, 5.5, "ABC", "11:00:03");
        assert(st.qty == 20 && abs(st.realized - 3) < 1e-8 && !st.trades);
        st.fill(false, 20, 5.1, "ABC", "11:00:04");
        st.finish(true);
        assert(st.trades == 1 && st.wins == 1 && abs(st.realized - 1) < 1e-8);
        st.fill(true, 2, 2, "DEF", "11:01:01");
        st.fill(false, 2, 2, "DEF", "11:01:02");
        st.finish(true);
        assert(st.trades == 2 && st.wins == 1 && st.losses == 0);
        assert(st.fills.total == 6 && st.fills.bottom(3) == 3 && st.fills.bottom(10) == 0);
        assert(st.fills.top(2, 3) == 1 && st.fills.top(2, 8) == 0);
    }
    {
        Run r(true, true);
        r.buy();
        auto &st = r.c.d.sessions[0];
        int n = st.qty;
        assert(n && st.fills.total == 1 && abs(st.avg - 4.94) < 1e-8);
        r.book(5.1);
        r.c.step(1100, utc);
        assert(st.qty == n - n/2 && !st.trades && abs(st.realized - .16 * (n/2)) < 1e-7);
        r.book(4.93);
        r.c.step(1200, utc);
        assert(st.qty == 0 && st.trades == 1 && st.wins == 1 && st.fills.total == 3);
        assert(abs(st.realized + r.c.loss) < 1e-7);
        r.cfg.v[kmode] = 1;
        r.c.start(r.cfg, "SMART", 20000, utc + 19);
        assert(r.c.d.active && r.c.d.mode == 1 && !r.c.d.stats().trades);
        assert(r.c.d.sessions[0].trades == 1 && !r.c.d.sessions[2].fills.total);
    }
    {
        Run r;
        r.buy();
        assert(r.c.d.stats().fills.total == 0);
        r.status(17, "Submitted", 5, 4.9);
        r.status(17, "Submitted", 10, 4.92);
        r.status(17, "Submitted", 10, 4.92);
        auto &st = r.c.d.stats();
        assert(st.fills.total == 2 && st.qty == 10 && abs(st.avg - 4.92) < 1e-8);
        assert(st.fills.lines->back().find("$4.9400") != string::npos);
        r.c.end("Manual control");
        assert(st.trades == 0 && st.qty == 0);
    }
    {
        Config settings;
        assert(settings.v[ktimeout] == 0);
        assert(settings.loadWatch("", "120") && settings.v[ktimeout] == 0);
        assert(settings.loadWatch("", "600") && settings.v[ktimeout] == 600);
        assert(settings.loadWatch("120", "600") && settings.v[ktimeout] == 120);
        assert(!settings.set(ktimeout, "-1") && settings.set(ktimeout, "0"));
    }
    for (bool shadow : {true, false}) {
        Run r(shadow);
        r.history();
        r.c.step(601000, utc + 600);
        assert(r.c.d.active && r.c.d.watch.find("timer off") != string::npos);
        r.c.s.cfg.v[ktimeout] = 601;
        r.c.step(601500, utc + 600);
        assert(r.c.d.active && r.c.d.watch.find("1s left") != string::npos);
        r.c.step(602000, utc + 601);
        assert(!r.c.d.active && r.c.d.status.find("watch timer expired") != string::npos);
        assert(r.e.rows.empty());
    }
    {
        Run r(true);
        r.c.step(22000, utc + 21);
        assert(!r.c.d.active && r.c.d.status.find("history") != string::npos);
    }
    {
        Run r(true);
        r.history();
        r.tick(4.90);
        r.c.step(1020, utc);
        assert(r.c.d.plan.find("Preview") == 0 && !r.c.d.exposed);
        auto total = r.c.d.log.total;
        r.e.at = 4000;
        r.c.step(4000, utc + 3);
        assert(r.c.d.feed.find("bid trade") != string::npos && r.c.d.plan.empty());
        assert(r.c.d.log.total == total && r.c.d.active);
        r.book(4.93, 4010);
        r.c.lastTrade = 4010;
        r.c.step(4010, utc);
        assert(r.c.d.feed.empty() && r.c.d.log.total == total);
        auto check = [&](int k, double limit, string reason) {
            double saved = r.c.s.cfg.v[k];
            r.c.s.cfg.v[k] = limit;
            auto plan = r.c.s.evaluate(4.93, 4.94, .01, 100, 5.02);
            assert(plan.reason == reason && plan.detail.find("%") != string::npos);
            r.c.s.cfg.v[k] = saved;
        };
        check(krun, 99, "Run too small");
        check(kdepth, 1, "Pullback too deep");
        check(kdistance, 1, "Stop too far");
        check(kstopRun, 10, "Stop too wide for run");
    }
    {
        Config cfg;
        assert(cfg.v[kstopRun] == 0 && !cfg.set(kstopRun, "-1") && !cfg.set(kstopRun, "101"));
        assert(cfg.set(kstopRun, "40") && cfg.v[kstopRun] == 40);
        cfg.v[kdepth] = 65;
        Run r(true, false, cfg);
        r.history();
        r.tick(4.94);
        auto &s = r.c.s;
        auto plan = [&] { return s.evaluate(4.93, 4.94, .01, 100, 5.02); };
        // Limit 4.97, stop 4.83. A 35-cent run permits exactly 14 cents at 40%.
        s.entry.bars = {{utc-20, 4.67, 5.02, 4.67, 5.00}, {utc-10, 4.90, 4.93, 4.84, 4.86},
                        {utc, 4.94, 4.94, 4.94, 4.94}};
        auto p = plan();
        assert(p.reason.empty() && abs(p.limit - p.stop - .14) < 1e-8);
        s.entry.bars.front().l = 4.68;
        assert(plan().reason == "Stop too wide for run");
        s.cfg.v[kstopRun] = 0;
        assert(plan().reason.empty());
        s.cfg.v[kstopRun] = 40;
        s.entry.bars.front().l = 4.67;
        s.cfg.v[kdistance] = 1;
        assert(plan().reason == "Stop too far");
    }
    {
        DecisionLog log;
        for (int n = 0; n < 500; ++n)
            log.append(to_string(n));
        auto snapshot = log;
        assert(log.top(0) == 494 && log.top(51) == 50);
        log.append("500");
        assert(log.lines->size() == 500 && log.top(51) == 49 && log.top(1) == 0);
        assert(snapshot.lines->front() == "0" && log.lines->front() == "1");
    }
    {
        Run r(true);
        r.e.halts.watch(r.e.feed, r.e.con, r.e.symbol);
        r.in(45, i(1, r.e.feed) + i(2, 49) + d(3, 2));
        r.c.step(1020, utc);
        assert(!r.c.d.active && r.c.d.haltAlert);
        r.c.start(r.cfg, "SMART", 1030, utc);
        assert(!r.c.d.active && r.c.d.haltAlert);
        r.in(45, i(1, r.e.feed) + i(2, 49) + d(3, 0));
        assert(!r.c.d.active && !r.e.halts.get(r.e.con).active());
    }
    {
        Run r(true);
        r.history();
        auto &clock = r.e.broker;
        assert(clock.poll(1000) == 105);
        assert(clock.accept(109, utc * 1000, 1000, (utc - 18) * 1000000));
        auto tick = i(1, r.c.ticks) + i(2, 1) + s(3, i(1, utc) + d(3, 4.94) + s(4, "50"));
        r.c.observe(99, tick, 1010, utc - 18);
        assert(!r.c.lastTrade);
        r.c.observe(99, tick, 1011, clock.seconds(1011));
        assert(r.c.lastTrade == 1011);
        r.c.observe(99, tick, 5011, clock.seconds(5011));
        assert(r.c.lastTrade == 1011);
    }
    {
        Run r;
        r.c.disarm(1010);
        r.e.live = true;
        r.e.account = r.e.expected = "U123";
        r.c.start(r.cfg, "SMART", 18000, utc);
        assert(r.c.d.active && r.c.d.mode == 2);
        r.c.d.exposed = true;
        r.c.d.firstOrder = 100;
        Row row;
        row.id = 100;
        row.client = Engine::client;
        row.symbol = r.e.symbol;
        row.con = r.e.con;
        row.qty = 5;
        row.side = "BUY";
        row.source = "manual";
        r.e.automationFill(row, 5, 4.93);
        assert(!r.c.d.stats().qty);
        row.source = "automation";
        r.e.automationFill(row, 5, 4.93);
        assert(r.c.d.sessions[2].qty == 5 && !r.c.d.sessions[1].qty && !r.c.d.sessions[0].qty);
    }
    assert(opening(utc) == utc - 5 * 3600);
    Config cfg;
    assert(!cfg.set(kperiod, "1.2") && !cfg.set(krisk, "nan") && !cfg.set(kminBars, "0"));
    for (int k = 0; k < 6; k++) {
        cfg.v[kperiod] = k;
        cfg.v[klook] = 300;
        Strategy st;
        st.seed(utc, cfg);
        for (int n = 0; n < 3600; ++n)
            st.add({utc + n, 5, 5, 5, 5, 1, 5});
        assert(st.entry.bars.size() == 3600u / cfg.seconds() && st.samples == 59 && st.ema == 5 &&
               st.vw() == 5);
    }
    {
        Run r(true, true);
        r.buy();
        assert(r.e.rows.empty());
        assert(r.c.d.status.find("SIM BUY") == 0 && r.c.d.plan.empty());
        r.book(4.8);
        r.c.step(1030, utc);
        assert(!r.c.d.active && r.c.loss > 0 && r.e.rows.empty());
        auto &lines = *r.c.d.log.lines;
        assert(lines[lines.size()-2].find("SIM SELL") != string::npos);
        assert(r.c.d.position == "Simulation flat");
        auto count = r.c.d.log.total;
        r.c.start(r.cfg, "SMART", 20000, utc + 19);
        assert(r.c.d.log.total > count && r.c.d.active);
    }
    {
        Run r;
        r.history();
        r.tick(4.94, utc - 10);
        r.c.step(1020, utc);
        assert(r.e.rows.empty());
        r.book(4.7);
        r.tick(4.94);
        r.c.step(5000, utc);
        assert(r.e.rows.empty());
    }
    {
        Run r;
        r.buy();
        r.status(17, "Submitted", 12, 4.94);
        r.status(17, "Submitted", 12, 4.94);
        r.pos(12);
        r.book(4.8);
        r.c.step(1040, utc);
        assert(r.sent.back() == 4);
        r.c.step(1050, utc);
        assert(count(r.sent.begin(), r.sent.end(), 4) == 1);
        r.status(17, "Cancelled", 12, 4.94);
        r.c.step(1060, utc);
        // Late execution during cancel, then delayed position.
        r.in(11, s(3, i(1, 17) + s(4, "DU123") + i(10, 37) + s(12, "15") + d(13, 4.94)));
        r.c.step(1500, utc);
        assert(r.e.rows.size() == 1);
        r.pos(15);
        r.c.step(1510, utc);
        assert(r.e.rows.size() == 2 && r.e.rows.back().qty == 15);
        r.status(18, "Cancelled", 7, 4.8);
        r.pos(8);
        r.c.step(1520, utc);
        r.c.step(1860, utc);
        assert(r.e.rows.size() == 3 && r.e.rows.back().qty == 8);
        r.status(19, "Filled", 8, 4.8);
        r.pos(0);
        r.c.step(1900, utc);
        assert(!r.c.d.active && r.c.d.alarm && !r.c.d.exposed && !r.c.ledger.pending && abs(r.c.ledger.lost - (2.1 + 30 * .005045)) < 1e-6);
        auto &st = r.c.d.sessions[1];
        assert(st.trades == 1 && st.losses == 1 && !st.incomplete && st.fills.total == 4);
        assert(abs(st.realized + 2.1) < 1e-7);
    }
    {
        Run r;
        r.buy();
        r.c.step(2600, utc);
        r.c.step(4300, utc);
        assert(r.c.d.alarm && r.e.rows.size() == 1 && r.c.ledger.pending);
    }
    {
        Run r;
        r.buy();
        r.in(4, i(1, 17) + i(3, 201) + s(4, "Rejected"));
        r.c.step(1100, utc);
        assert(!r.c.d.active && r.c.ledger.lost == 0);
    }
    {
        Run r;
        r.buy();
        int n = r.e.rows[0].qty;
        r.status(17, "Filled", n, 4.94);
        r.pos(n);
        r.book(5.1);
        r.c.step(1100, utc);
        int trim = n / 2;
        assert(r.e.rows.back().qty == trim);
        r.status(18, "Filled", trim, 5.1);
        r.pos(n - trim);
        r.c.step(1200, utc);
        r.c.step(1300, utc);
        assert(r.c.stop >= 4.96 && !r.c.closing && r.e.rows.size() == 2 && abs(r.c.risk - .12009) < 1e-6);
        r.book(4.93);
        r.c.step(1400, utc);
        assert(r.e.rows.size() == 3);
        r.in(4, i(1, 19) + i(3, 201) + s(4, "No permission"));
        r.c.step(1500, utc);
        assert(r.c.d.alarm && r.c.failed && r.e.rows.size() == 3);
    }
    {
        Run r;
        r.history();
        r.in(4, i(1, r.c.ticks) + i(3, 354) + s(4, "No data"));
        r.tick(4.94);
        r.c.step(1020, utc);
        assert(!r.c.d.active && r.c.d.alarm && r.e.rows.empty());
    }
    {
        Run r;
        r.history();
        r.c.disarm(1050);
        r.tick(4.94);
        r.c.step(1080, utc);
        assert(!r.c.d.active && r.e.rows.empty());
    }
    {
        Run r;
        r.buy();
        r.c.disarm(1060);
        r.c.disarm(1070);
        assert(count(r.sent.begin(), r.sent.end(), 4) == 1);
        r.in(4, i(1, 17) + i(3, 202) + s(4, "Cancel notice"));
        r.c.step(1100, utc);
        assert(r.c.d.exposed && r.c.ledger.pending);
    }
    {
        Run r;
        r.buy();
        int n = r.e.rows.front().qty;
        r.status(17, "Filled", n, 4.94);
        r.pos(n);
        r.c.step(4000, utc);
        assert(r.c.d.alarm && r.e.rows.size() == 1);
        r.book(4.70, 4100);
        r.c.step(4100, utc);
        assert(r.e.rows.size() == 2);
    }
    {
        auto path = (filesystem::temp_directory_path() /
                     ("stonker-test-" + to_string(chrono::steady_clock::now().time_since_epoch().count())))
                        .string();
        Ledger first, second;
        assert(first.read(path, utc) && first.save(true, 18.5));
        assert(second.read(path, utc) && second.pending && second.lost == 18.5);
        assert(second.save(false, 7.5));
        assert(first.read(path, utc) && first.lost == 7.5 && !first.pending);
        assert(second.read(path, utc + 86400) && second.lost == 0);
        filesystem::remove(path);
    }
    // A single Start must support multiple round trips with one warm feed.
    for(bool shadow : {true,false}) {
        Config cfg;
        cfg.v[kcooldownLoss] = 0;
        Run r(shadow,false,cfg);
        auto &c=r.c;
        r.buy();
        int stream=c.ticks;
        if(!shadow) {
            int n=r.e.rows.front().qty;
            r.status(17,"Filled",n,4.94);
            r.pos(n);
            c.step(1030,utc);
        }
        r.book(4.82,1100);
        c.step(1100,utc);
        if(!shadow) {
            int n=r.e.rows.back().qty;
            r.status(18,"Filled",n,4.82);
            c.step(1150,utc);
            assert(c.d.exposed && !c.d.alarm && c.ledger.pending && r.e.rows.size()==2);
            r.pos(0);
            c.step(1200,utc);
        }
        assert(c.d.active && c.warm && !c.d.exposed && !c.qty && c.orders.empty() && !c.ledger.pending);
        assert(c.d.stats().trades==1 && c.ledger.lost>0 && c.ticks==stream);
        double lossUsed=c.ledger.lost;
        r.book(4.93,1300);
        r.in(99,i(1,stream)+i(2,1)+s(3,i(1,utc)+d(3,4.94)+s(4,"50")),1300);
        c.step(1300,utc);
        assert(!c.d.exposed && !c.signal);
        auto trade=[&](int seconds,double px){
            uint64_t ms=1000+seconds*1000;
            r.book(px-.01,ms);
            c.observe(99,i(1,stream)+i(2,1)+s(3,i(1,utc+seconds)+d(3,px)+s(4,"50")),ms,utc+seconds);
            c.step(ms,utc+seconds);
        };
        trade(10,4.85);
        trade(20,4.86);
        assert(c.d.exposed && c.ticks==stream && c.ledger.lost>=lossUsed);
        assert(count(r.sent.begin(),r.sent.end(),20)==2);
        if(!shadow) {
            assert(c.d.firstOrder==19 && r.e.rows.size()==3 && c.ledger.pending);
            int n=r.e.rows.back().qty;
            r.status(19,"Filled",n,4.86);
            r.pos(n);
            c.step(21100,utc+20);
        }
        c.disarm(21200,true);
        c.step(21300,utc+20);
        if(!shadow) {
            r.status(20,"Filled",r.e.rows.back().qty,4.85);
            r.pos(0);
            c.step(21400,utc+20);
        }
        assert(!c.d.active && c.d.stats().trades==2 && c.d.stats().fills.total==4);
        assert(c.ledger.lost>lossUsed && !c.ledger.pending && !c.ticks);
    }
    {
        Run r(true);
        r.buy();
        r.c.disarm(1100);
        assert(r.c.d.exposed && r.c.d.stopAfterTrade);
        r.book(4.82);
        r.c.step(1120,utc);
        assert(!r.c.d.active);
    }
    {
        Run r(true);
        r.buy();
        r.c.s.cfg.v[kloss]=1;
        r.book(4.82);
        r.c.step(1100,utc);
        assert(!r.c.d.active && r.c.d.status.find("daily loss cap")!=string::npos);
    }
    cout << "Automation scenarios passed\n";
}
