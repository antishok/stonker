#include "scanner/monitor.hpp"
#include <cassert>
#include <iostream>
using namespace scanner;
using namespace wire;

static void burst(SqueezeTape &t,uint64_t now,bool weak=false){
    t.quote(now-5500,1.99,2);
    t.print(now-5500,2,500);
    t.quote(now-1100,weak?2.06:2.01,2.07);
    t.quote(now-100,2.06,2.07);
    for(int i=0;i<10;++i)t.print(now-100+i,2.07,6000);
}
int main(){
    using namespace autom;
    SqueezeTape tape;
    burst(tape,12000);
    auto sig=tape.take(12000,2.06,2.07);
    assert(sig.level==2.01&&!sig.warnings&&sig.turnover>100000);
    assert(!tape.take(12001,2.06,2.07).level);
    // Two cents here passes the old 1% rule. A narrower quote alone
    // cannot recycle the print rejected at the wider spread.
    SqueezeTape wide;
    burst(wide,12000);
    wide.quote(12000,2.05,2.07);
    assert(!wide.take(12000,2.05,2.07).level);
    wide.quote(12001,2.06,2.07);
    assert(!wide.take(12001,2.06,2.07).level);
    wide.print(12002,2.07,100);
    assert(wide.take(12002,2.06,2.07).level);
    // Below a dollar even a one-cent spread can exceed 1%.
    SqueezeTape cheap;
    cheap.quote(6500,.92,.93);
    cheap.print(6500,.93,500);
    cheap.quote(10900,.93,.94);
    cheap.quote(11900,.97,.98);
    for(int j=0;j<10;++j)cheap.print(11900+j,.98,12000);
    assert(!cheap.take(12000,.97,.98).level);
    cheap.quote(12001,.975,.98);
    cheap.print(12001,.98,100);
    assert(cheap.take(12001,.975,.98).level);
    SqueezeTape weak;
    burst(weak,12000,true);
    weak.legs={2000,4000};
    auto bad=weak.take(12000,2.06,2.07);
    assert(bad.blocked() && (bad.warnings&SqueezeTape::WeakBid));
    SqueezeTape stale;
    burst(stale,12000);
    assert(!stale.take(13000,2.06,2.07).level);
    Config c;
    c.v[kmode]=1;
    c.v[kshadowDelay]=100;
    c.v[krisk]=50;
    c.v[kshares]=150;
    auto plan=squeezePlan(sig,c,.01);
    assert(plan.qty==150 && plan.stop==2 && plan.limit==2.09 && plan.perShare*plan.qty<=50);
    assert(!squeezePlan(bad,c,.01).qty);
    recording::Feed feed;
    feed.con=111;feed.symbol="TEST";feed.book=21;feed.last=22;feed.increment=.01;
    Stamp utc=1735826400;
    SqueezeSlot slot;
    slot.begin(feed,c,1000,utc);
    assert(slot.bot.d.shadow && slot.bot.s.cfg.v[kmode]==0 && c.v[kmode]==1);
    auto send=[&](int id,string raw,uint64_t now){
        wire::Msg m(raw);
        slot.receive(feed,id,raw,m,now,utc+(now-1000)/1000);
    };
    auto quote=[&](uint64_t now,double bid,double ask){
        send(1,i(1,21)+i(2,1)+wire::d(3,bid)+s(4,"1000"),now);
        send(1,i(1,21)+i(2,2)+wire::d(3,ask)+s(4,"100"),now);
    };
    auto trade=[&](uint64_t now,double px){
        send(99,i(1,22)+i(2,1)+s(3,i(1,utc+(now-1000)/1000)+wire::d(3,px)+s(4,"6000")),now);
    };
    send(58,i(1,21)+i(2,1),1000);
    quote(6500,1.99,2);trade(6500,2);
    quote(10900,2,2.01);quote(11900,2.06,2.07);
    for(int j=0;j<10;++j)trade(11900+j,2.07);
    Status st;
    SqueezeAttempts attempts;
    slot.advance(true,12000,utc+11,attempts,st);
    assert(slot.bot.d.pendingBuy && attempts.tries==1 && !attempts.filled);
    slot.advance(true,12100,utc+11,attempts,st);
    assert(slot.bot.d.exposed && attempts.filled && slot.bot.qty==100);
    st.close({"TEST",utc,utc+1,10,1,2,9});
    quote(12200,1.99,2);
    slot.advance(false,12200,utc+11,attempts,st);
    slot.advance(false,12300,utc+11,attempts,st);
    assert(!slot.bot.d.exposed && !slot.bot.d.active);
    assert(st.trades.size()==2 && st.trades.back().squeeze && st.trades.back().shares==100);
    assert(st.squeeze.trades==1 && st.squeeze.net<-8 && st.net==9 && st.totals.at("TEST").trades==1);
    assert(!attempts.ready(60000));
    SqueezeAttempts misses;
    SqueezeSlot rejected;
    rejected.begin(feed,c,1000,utc);
    auto &engine=rejected.local;
    engine.setType(1);
    engine.applyTick(1,2.06,12000,100);
    engine.applyTick(2,2.07,12000,100);
    rejected.bot.ticks=22;
    rejected.bot.lastTrade=12000;
    rejected.bot.s.add({utc+11,2.07,2.07,2.07,2.07,100,207});
    burst(rejected.tape,12000);
    rejected.advance(true,12000,utc+11,misses,st);
    assert(rejected.bot.d.pendingBuy);
    rejected.advance(false,12100,utc+11,misses,st);
    assert(!rejected.bot.d.pendingBuy && !misses.filled && !misses.ready(41999) && misses.ready(42000));
    burst(rejected.tape,42000);
    rejected.advance(true,42000,opening(utc)+19800,misses,st);
    assert(misses.tries==1 && !rejected.tape.confirm);
    misses.tries=3;
    assert(!misses.ready(99999));
    // Share the recorder's real dispatch path. Both models can hold the
    // same contract, and a feed removed from a comparison stays consumed.
    Engine broker;
    broker.account="DU_TEST";
    broker.next=1;
    broker.synced=broker.orders=broker.positions=broker.history=broker.subscribed=true;
    broker.broker.base=utc*1000;
    broker.broker.sampled=1000;
    broker.transmit=[](const string &bytes){
        int command=number(bytes.substr(4))-200;
        assert(command!=3&&command!=4);
    };
    recording::Recorder recorder(broker);
    Monitor mon(broker,recorder);
    Update u;
    u.shadow=true;u.record=false;
    auto wall=utc*1000;
    u.frame=parse("S1 "+to_string(wall)+" 1 TEST 3 1000000 5 50 0 0",wall);
    mon.start(u,c,".",wall);
    mon.cycle(1000,wall);
    assert(recorder.d.feeds.size()==1);
    auto &f=recorder.d.feeds.front();
    broker.receive(10,i(1,f.lookup)+s(2,stock("TEST","SMART",111))+s(3,s(2,"0.01")),1001);
    broker.receive(52,i(1,f.lookup),1002);
    broker.receive(58,i(1,f.book)+i(2,1),1003);
    assert(mon.comparisons.count("TEST"));
    auto &other=*mon.comparisons.at("TEST");
    auto &main=*mon.slots.at("TEST");
    assert(&main.local!=&other.local);
    auto book=[&](uint64_t ms,double b,double a){
        broker.receive(1,i(1,f.book)+i(2,1)+wire::d(3,b)+s(4,"500"),ms);
        broker.receive(1,i(1,f.book)+i(2,2)+wire::d(3,a)+s(4,"500"),ms);
    };
    auto print=[&](uint64_t ms,double px){
        broker.receive(99,i(1,f.last)+i(2,1)+s(3,i(1,utc+(ms-1000)/1000)+wire::d(3,px)+s(4,"6000")),ms);
    };
    book(6500,1.99,2);print(6500,2);
    book(10900,2,2.01);book(11900,2.06,2.07);
    for(int j=0;j<10;++j)print(11900+j,2.07);
    assert(main.local.ask==other.local.ask && other.tape.tape.size()==11);
    main.bot.warm=true;
    main.bot.s.add({utc+11,2.07,2.07,2.07,2.07,100,207});
    main.bot.lastTrade=11909;
    main.bot.candidate=plan;
    main.bot.signal=true;
    mon.input.frame.stamp=wall+11000;
    mon.input.frame.rows[0].alert=wall+11000;
    broker.broker.sampled=12000;
    broker.broker.base=wall+11000;
    mon.cycle(12000,wall+11000);
    mon.cycle(12100,wall+11100);
    assert(main.bot.d.exposed && other.bot.d.exposed);
    assert(mon.attempts.at("TEST").filled);
    mon.interrupted(12200);
    assert(mon.comparisons.empty() && mon.attempts.at("TEST").filled);
    assert(mon.status.squeezeUnfinished==1 && mon.status.unfinished==1 && mon.status.trades.empty());
    mon.stop("test");
    std::cout<<"Squeeze tests passed\n";
}
