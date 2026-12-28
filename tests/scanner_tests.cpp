#include "scanner/monitor.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
int main(){
    const int64_t wall=1735826400000LL;
    const string prefix="S1 "+to_string(wall)+" ";
    auto data=prefix+"5 AA 2 10000000 5 50 1 0 BB 20 500000 7 30 0 0 CC 5 500000 6 21 0 0 DD 3 100000 7 19 0 0 EE 3 -1 7 10 0 0";
    auto frame=scanner::parse(data,wall);
    assert(frame.rows.size()==5);
    assert(scanner::parse(data,wall+4001).rows.empty());
    assert(scanner::parse(data+" BUY",wall).rows.empty());
    assert(scanner::parse(prefix+"1 AA 2 20 3 20 1 9999999999999",wall).rows.empty());
    assert(scanner::parse(prefix+"2 AA 2 20 3 20 1 0 AA 2 20 3 20 1 0",wall).rows.empty());
    scanner::Filters filter;
    assert(filter.reject(frame.rows.front()).empty());
    assert(filter.reject(frame.rows[1]).empty());
    assert(filter.reject(frame.rows.back())=="Float unknown");
    filter.news=true;
    assert(filter.reject(frame.rows[1])=="No news flag");
    auto root=std::filesystem::temp_directory_path()/("scanner-test-"+to_string(recording::micros()));
    std::filesystem::create_directory(root);
    Engine e;
    e.account="DU_TEST"; e.next=42;
    e.synced=e.orders=e.positions=e.history=e.subscribed=true;
    e.symbol="TICKET";e.con=30;
    e.broker.base=wall;e.broker.sampled=100;
    vector<int> sent;
    e.transmit=[&](string bytes){sent.push_back(number(bytes.substr(4))-200);};
    recording::Recorder rec(e);
    scanner::Monitor mon(e,rec);
    scanner::Update u;
    u.frame=frame;u.shadow=true;
    autom::Config cfg;
    cfg.v[autom::kmode]=1;
    cfg.v[autom::kshadowBook]=0;
    mon.start(u,cfg,root.string());
    mon.cycle(100,wall);
    assert(rec.d.running && rec.d.feeds.size()==3 && mon.slots.count("DD")==0);
    int con=100;
    for(auto &f:rec.d.feeds){
        e.receive(10,i(1,f.lookup)+s(2,stock(f.symbol,"SMART",con++))+s(3,s(2,"0.01")),110);
        e.receive(52,i(1,f.lookup),115);
        e.receive(58,i(1,f.book)+i(2,1),118);
        e.receive(1,i(1,f.book)+i(2,1)+wire::d(3,3.0)+s(4,"500"),120);
        e.receive(1,i(1,f.book)+i(2,2)+wire::d(3,3.01)+s(4,"500"),121);
        for(int id:{f.minute,f.fine}){
            auto bar=s(1,"1735826340")+wire::d(2,3)+wire::d(3,3)+wire::d(4,3)+wire::d(5,3)+s(6,"100");
            e.receive(17,i(1,id)+s(2,bar),123);
            e.receive(108,i(1,id),124);
        }
        e.receive(99,i(1,f.last)+i(2,1)+s(3,i(1,1735826400)+wire::d(3,3.01)+s(4,"100")),130);
        auto &slot=*mon.slots.at(f.symbol);
        assert(slot.bot.warm && slot.bot.lastTrade && slot.local.liveBook() && slot.local.tick==.01);
        assert(slot.bot.d.shadow && slot.bot.s.cfg.v[autom::kmode]==0);
    }
    assert(e.symbol=="TICKET" && e.con==30);
    auto &a=mon.slots.at("AA")->bot;
    a.signal=true;
    mon.cycle(132,wall+32);
    assert(!a.signal && !a.d.exposed);
    mon.input.frame.rows[0].alert=wall+40;
    mon.input.frame.stamp=wall+40;
    a.candidate.qty=10;a.candidate.stop=2.90;a.candidate.limit=3.05;
    a.candidate.trigger=3.01;a.candidate.perShare=.11;
    a.signal=true;
    mon.cycle(145,wall+45);
    assert(a.d.exposed && a.qty==10);
    mon.input.frame.rows[0].shares=5e7;
    mon.cycle(420,wall+320);
    assert(mon.slots.count("AA") && mon.slots.size()==3);
    mon.input.frame={};
    mon.cycle(740,wall+640);
    assert(rec.d.running && mon.slots.size()==3);
    e.receive(1,i(1,a.market().feed)+i(2,1)+wire::d(3,2.85)+s(4,"500"),750);
    mon.cycle(755,wall+655);
    assert(!a.d.exposed && a.d.stats().trades==1);
    assert(count(sent.begin(),sent.end(),3)==0 && count(sent.begin(),sent.end(),4)==0);
    mon.stop("manual");
    for(int i=0;i<2000&&rec.d.busy;++i){
        rec.update(1000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!rec.d.busy&&!rec.tap&&!e.capture);
    ifstream events(root/"Recordings"/rec.d.folder/"scanner.tsv");
    string trace((istreambuf_iterator<char>(events)),{});
    assert(trace.find("SIM BUY")!=string::npos && trace.find("netUSD=")!=string::npos);
    events.close();
    std::filesystem::remove_all(root);
    cout<<"Scanner tests passed\n";
}
