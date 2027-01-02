#include "scanner/monitor.hpp"
#include <cassert>
#include <iostream>

using namespace scanner;
using namespace autom;

int main(){
    Config cfg;
    cfg.v[kmode]=1;
    cfg.v[kshadowBook]=1;
    cfg.v[kshadowDelay]=100;
    cfg.v[kshares]=150;
    cfg.v[krisk]=50;
    cfg.v[kcooldownLoss]=120;
    recording::Feed f;
    f.symbol="TEST";f.con=111;f.book=21;f.last=22;f.increment=.01;
    Engine source;
    source.transmit=[](const string &){assert(false);};
    Stamp utc=1735826400;
    vector<string> events;
    auto begin=[&](Combined &c){
        c.emit=[&](const string &k,const string &v){events.push_back(k+" "+v);};
        c.begin(f,cfg,1000,utc);
    };
    auto ready=[&](Slot &slot,uint64_t now){
        assert(slot.bot.d.shadow);
        slot.local.setType(1);
        slot.local.applyTick(1,2.06,now,500);
        slot.local.applyTick(2,2.07,now,50);
        auto &b=slot.bot;
        b.warm=true;b.lastTrade=now;b.ticks=22;
        b.s.add({utc+11,2.07,2.07,2.07,2.07,100,207});
    };
    auto burst=[&](Combined &c,uint64_t now){
        auto &t=c.squeeze->tape;
        t.quote(now-5500,1.99,2);
        t.print(now-5500,2,500);
        t.quote(now-1100,2,2.01);
        t.quote(now-100,2.06,2.07);
        for(int i=0;i<10;++i)t.print(now-100+i,2.07,6000);
    };
    auto signal=[&](Combined &c){
        auto &p=c.pull->bot;
        p.candidate.qty=150;p.candidate.stop=2;p.candidate.limit=2.09;
        p.candidate.trigger=2.01;p.candidate.perShare=.10;p.signal=true;
    };
    constexpr auto both=Combined::pullGate|Combined::squeezeGate;
    Status result;
    Combined c;
    begin(c);
    assert(c.gates(false,true,utc)==Combined::squeezeGate);
    assert(!c.gates(true,true,opening(utc)+19800));
    ready(*c.pull,12000);ready(*c.squeeze,12000);
    signal(c);burst(c,12000);
    c.advance(both,12000,utc+11,source,&result);
    assert(c.owner==Combined::None && c.pull->bot.d.pendingBuy && !c.squeeze->bot.d.pendingBuy);
    assert(c.attempts.tries==0 && !c.squeeze->tape.confirm);
    c.pull->local.applyTick(2,2.12,12100,100);
    c.advance(both,12100,utc+11,source,&result);
    assert(!c.pull->bot.d.pendingBuy && c.owner==Combined::None);
    burst(c,12200);
    c.advance(both,12200,utc+11,source,&result);
    assert(c.squeeze->bot.d.pendingBuy && c.owner==Combined::None);
    signal(c);
    c.advance(both,12300,utc+11,source,&result);
    assert(c.owner==Combined::Squeeze && !c.pull && c.squeeze->bot.qty==50);
    assert(count(events.begin(),events.end(),"owner Squeeze")==1);
    c.squeeze->local.applyTick(1,1.99,12400,500);
    c.squeeze->bot.observeBid(1.99);
    c.advance(0,12400,utc+11,source,&result);
    c.advance(0,12500,utc+11,source,&result);
    assert(c.squeeze->bot.d.stats().trades==1 && c.squeeze->bot.d.stats().lastFees>0);
    assert(result.trades.size()==1 && result.trades[0].shares==50);
    assert(string(result.trades[0].strategy())=="Combined / Squeeze");
    assert(result.combined.trades==1 && abs(result.combined.net-(c.squeeze->bot.d.stats().lastGross-c.squeeze->bot.d.stats().lastFees))<1e-6);
    assert(result.net==0 && !result.squeeze.trades && result.totals.empty());
    c.detach("rotation");begin(c);
    assert(!c.pull && !c.squeeze && !c.unfinished);

    Combined p;
    begin(p);ready(*p.pull,12000);signal(p);
    p.advance(both,12000,utc+11,source,&result);
    p.advance(both,12100,utc+11,source,&result);
    assert(p.owner==Combined::Pullback && !p.squeeze && p.pull->bot.qty==50);
    p.pull->local.applyTick(1,1.99,12200,500);
    p.pull->bot.observeBid(1.99);
    p.advance(0,12200,utc+11,source,&result);
    p.advance(0,12300,utc+11,source,&result);
    assert(result.combined.trades==2 && !result.pullbackCount());
    p.detach("disconnect");begin(p);
    assert(p.pull && !p.squeeze && p.pull->bot.cooling(12400));
    assert(p.pull->bot.ledger.lost>0 && p.pull->bot.s.lastTradeLost);
    assert(p.gates(true,true,utc)==Combined::pullGate);
    Combined interrupted;
    begin(interrupted);ready(*interrupted.pull,12000);signal(interrupted);
    interrupted.advance(both,12000,utc+11,source,&result);
    interrupted.detach("rotation");
    assert(events.back()=="cancelled Pullback rotation");
    begin(interrupted);
    assert(interrupted.pull && interrupted.squeeze);
    ready(*interrupted.pull,12000);signal(interrupted);
    interrupted.advance(both,12000,utc+11,source,&result);
    interrupted.advance(both,12100,utc+11,source,&result);
    interrupted.detach("disconnect");
    assert(events.back()=="unfinished Pullback shares=50 disconnect");
    begin(interrupted);
    assert(!interrupted.pull && !interrupted.squeeze && interrupted.unfinished);
    assert(result.trades.size()==2);
    Combined wide;
    begin(wide);
    ready(*wide.pull,12000);ready(*wide.squeeze,12000);
    burst(wide,12000);
    wide.squeeze->local.applyTick(1,2.05,12000,500);
    wide.squeeze->tape.quote(12000,2.05,2.07);
    wide.advance(both,12000,utc+11,source);
    assert(!wide.squeeze->bot.d.pendingBuy && wide.attempts.tries==0);
    assert(!wide.squeeze->tape.confirm && wide.owner==Combined::None);
    // Pullback still uses its own spread limit.
    wide.pull->bot.s.cfg.v[kspread]=1.5;
    wide.pull->local.applyTick(1,2.05,12020,500);
    signal(wide);
    wide.advance(both,12020,utc+11,source);
    assert(wide.pull->bot.d.pendingBuy && !wide.squeeze->bot.d.pendingBuy);
    wide.advance(both,12120,utc+11,source);
    assert(wide.owner==Combined::Pullback && !wide.squeeze);
    std::cout<<"Combined tests passed\n";
}
