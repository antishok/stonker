#include "scanner/monitor.hpp"
#include <cassert>
using namespace scanner;
int main(){
    Market m;
    m.bid=2; m.ask=2.02; m.at=m.bt=1000;
    autom::PullbackTrial fast{10000}, slow{17500}, strict{25000};
    for(auto t:{&fast,&slow,&strict}){
        t->print(1000,2.01,40000,m);
        t->print(1001,2.02,10000,m);
        assert(t->accepts()==(t==&fast));
        t->print(2000,2.02,7500,m);
        assert(t->accepts()==(t==&fast));
        t->print(2001,2.02,0.5,m);
        assert(!t->accepts());
        t->print(3000,2.02,100,m);
        assert(t->accepts()==(t==&slow));
        t->print(3001,2.02,25000,m);
        assert(t->accepts());
        t->print(5500,2.02,30000,m);
        assert(!t->accepts());
    }
    autom::PullbackTrial exitRule{0,true};
    exitRule.print(2000,2.02,5000,m);
    exitRule.print(2800,2,500,m);
    assert(!exitRule.failed(2999,1000,1.9,2,2,.25));
    assert(exitRule.failed(3000,1000,1.9,2,2,.25));
    assert(!exitRule.failed(3000,1000,1.9,2,2.1,.25));
    assert(!exitRule.failed(3000,1000,1.99,2,2,.25));
    assert(!exitRule.failed(4000,1000,1.9,2,2,.25));
    exitRule.print(3001,2.02,500,m);
    assert(!exitRule.failed(3001,1000,1.9,2,2,.25));

    Engine engine;
    recording::Recorder recorder(engine);
    Monitor monitor(engine,recorder);
    recording::Feed f;
    f.symbol="TEST"; f.con=12; f.book=1; f.increment=.01;
    autom::Stamp utc=1735826400;
    monitor.status.shadow=true;
    monitor.input.record=false;
    monitor.startTrials(f,1000,utc);
    assert(monitor.trials.empty());
    monitor.input.record=true;
    monitor.startTrials(f,1000,autom::opening(utc)+19800);
    assert(monitor.trials.empty());
    monitor.startTrials(f,1000,utc);
    auto &t=*monitor.trials.at("TEST").front();
    t.bot.ledger.lost=12;
    t.bot.cooldownUntil=5000;
    t.bot.d.exposed=true;
    monitor.endComparisons("disconnect");
    assert(monitor.trials.empty() && monitor.status.net==0 && !monitor.status.unfinished);
    monitor.startTrials(f,2000,utc);
    auto &group=monitor.trials.at("TEST");
    assert(!group[0]->bot.d.exposed && group[0]->bot.ledger.lost==12 && group[0]->bot.cooling(2000));
    assert(!group[1]->bot.cooling(2000) && group[1]->bot.ledger.lost==0);
}
