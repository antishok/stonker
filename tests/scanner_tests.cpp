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
    string s2="S2"+data.substr(2)+" 1 XX 3 100000 10 20 1 14 31000 0 "+to_string(wall)+" 484F44";
    auto richer=scanner::parse(s2,wall);
    assert(richer.hasAlerts && richer.alerts.size()==1 && richer.alerts[0].rank==14);
    assert(richer.alerts[0].strategy=="HOD" && !richer.alerts[0].kind);
    assert(scanner::parse(s2+"F",wall).rows.empty());
    auto s3="S3 "+to_string(wall)+" 1 AA 2 1000000 5 50 1 0 15000000 1 AA 2 1000000 5 50 1 1 31000 0 "+to_string(wall)+" 484F44 12345678";
    auto vol=scanner::parse(s3,wall);
    assert(vol.hasVolume && vol.rows.size()==1 && vol.alerts.size()==1);
    assert(vol.alerts.front().volume==12345678 && vol.rows.front().volume==15000000);
    assert(scanner::parse(s3+" extra",wall).rows.empty());
    {
        map<string,int64_t> seen;
        auto hist=vol;
        auto &alert=hist.alerts[0];
        alert.secondsET=9*3600-180;
        scanner::applyHistory(hist,seen);
        assert(hist.rows[0].alert==wall-180000 && alert.alert==wall-180000);
        scanner::Filters rules;
        rules.window=300;
        assert(scanner::recent(hist.rows[0],rules,wall+119999));
        assert(!scanner::recent(hist.rows[0],rules,wall+120001));
        auto refresh=frame;
        scanner::applyHistory(refresh,seen);
        assert(refresh.rows[0].alert==wall-180000);
        refresh.rows[0].alert=wall;
        scanner::applyHistory(refresh,seen);
        assert(refresh.rows[0].alert==wall);
        for(int kind:{0,2}){
            seen.clear();
            auto reject=vol;
            reject.alerts[0].secondsET=9*3600+(kind?-1:50);
            reject.alerts[0].kind=kind;
            scanner::applyHistory(reject,seen);
            assert(!reject.rows[0].alert);
        }
        assert(scanner::timeET(wall/1000)=="09:00:00");
        assert(scanner::timeET(1751374800)=="09:00:00");
        scanner::Slot slot;
        scanner::Status session;
        auto &stats=slot.bot.d.stats();
        stats.fill(true,100,3,"AA","",.5);
        slot.account(session,"AA",100,0);
        stats.fill(false,25,4,"AA","",.1);
        slot.account(session,"AA",101,0);
        assert(session.trades.empty());
        stats.fill(false,75,3.2,"AA","",.4);
        stats.finish(true);
        slot.account(session,"AA",102,0);
        assert(session.trades.size()==1 && abs(session.net-39)<1e-7);
        assert(abs(session.trades[0].exit-3.4)<1e-7);
        session.close({"AA",105,106,10,3,2,-10});
        assert(session.totals.at("AA").trades==2 && session.totals.at("AA").last==-10);
        assert(abs(session.net-29)<1e-7);
    }
    scanner::Filters limit;
    limit.minVolume=15000000;
    assert(limit.reject(vol.rows.front()).empty());
    assert(limit.reject(richer.rows.front())=="Volume unknown");
    vol.rows[0].volume--;
    assert(limit.reject(vol.rows[0])=="Volume");
    assert(scanner::Filters::parseStop("")==-1);
    assert(scanner::Filters::parseStop("9:30")==570);
    assert(scanner::Filters::parseStop("09:30")==570);
    for(auto bad:{"9","9:3","24:00","12:60","-1:30","1: 2","a:bb","1:0x"})
        assert(scanner::Filters::parseStop(bad)==-2);
    // 09:30 ET is 14:30 UTC in winter and 13:30 UTC during daylight saving.
    assert(scanner::nextStop(wall,-1)==0);
    assert(scanner::nextStop(wall,570)==wall+1800000);
    assert(scanner::nextStop(wall+1800000,570)==wall+1800000+86400000);
    assert(scanner::nextStop(wall+180LL*86400000-3600000,570)==wall+180LL*86400000-1800000);
    assert(scanner::nextStop(1772942400000LL,570)==1772976600000LL);
    scanner::Filters filter;
    auto fifth=frame;
    for(int j=0;j<4;++j)fifth.rows[j].shares=11000000;
    fifth.rows[4].shares=6240000;
    assert((scanner::select(fifth,filter,wall)==vector<string>{"EE"}));
    fifth.rows[0].shares=3000000;
    assert((scanner::select(fifth,filter,wall)==vector<string>{"AA","EE"}));
    assert(filter.maxFeeds==4);
    auto expanded=frame;
    expanded.rows[4].shares=1000000;
    for(int j=5;j<10;++j){
        auto next=expanded.rows[4];
        next.rank=j+1;
        next.symbol=string(2,char('A'+j));
        expanded.rows.push_back(next);
    }
    filter.rank=7;
    assert(scanner::select(expanded,filter,wall).size()==4);
    {
        scanner::LightWatch light;
        auto snap=expanded;
        for(auto &r:snap.rows){r.price=2;r.volume=1000000;}
        for(int i=0;i<=30;i++){
            snap.stamp=wall+1000*i;
            if(i==30){snap.rows[4].volume+=50000;snap.rows[5].volume+=250000;}
            light.update(snap,filter,snap.stamp);
        }
        auto pick=[&](){return scanner::select(snap,filter,snap.stamp,{}, {},light.bands);};
        assert((pick()==vector<string>{"FF","EE","AA","BB"}));
        snap.rows[3].alert=snap.stamp;
        assert((pick()==vector<string>{"DD","FF","EE","AA"}));
        auto protectedSet=scanner::select(snap,filter,snap.stamp,{"BB"},{"FF"},light.bands);
        assert((protectedSet==vector<string>{"BB","DD","EE","AA"}));
        snap.stamp+=1000;snap.rows[4].volume=-1;snap.rows[5].volume=10;
        light.update(snap,filter,snap.stamp);
        assert(!light.bands.count("EE") && light.bands.at("FF")==0);
        light.update(snap,filter,snap.stamp+5000);
        assert(light.bands.empty() && light.history.empty());
    }
    expanded.rows[5].alert=wall;
    assert(scanner::select(expanded,filter,wall).front()=="FF");
    expanded.rows[5].alert=wall-61000;
    expanded.rows[1].price=.50;
    expanded.rows[2].relative=1;
    expanded.rows[6].price=.50;
    assert((scanner::select(expanded,filter,wall)==vector<string>{"AA","DD","EE","FF"}));
    filter.rank=5;
    filter.maxFeeds=0;assert(!filter.valid());
    filter.maxFeeds=11;assert(!filter.valid());
    filter.maxFeeds=3;
    auto ranked=frame;
    ranked.rows[3].alert=wall-10;
    assert((scanner::select(ranked,filter,wall)==vector<string>{"DD","AA","BB"}));
    ranked.rows[2].alert=wall-5;
    assert((scanner::select(ranked,filter,wall,{"BB"})==vector<string>{"BB","CC","DD"}));
    ranked.rows[3].alert=wall-61000;
    assert((scanner::select(ranked,filter,wall)==vector<string>{"CC","AA","BB"}));
    assert((scanner::select(ranked,filter,wall+5000,{"BB"})==vector<string>{"BB"}));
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
    u.filters.maxFeeds=3;
    u.frame=frame;u.shadow=true;
    autom::Config cfg;
    cfg.v[autom::kmode]=1;
    cfg.v[autom::kshadowBook]=0;
    int accepted=0;
    u.trade=true;
    mon.start(u,cfg,root.string());
    assert(!mon.status.active); // No order manager installed.
    mon.onEntry=[&](const autom::Controller &signal){
        assert(signal.market().symbol=="AA" && signal.market().venues=="SMART,ISLAND");
        assert(signal.candidate.qty==10 && !signal.d.exposed && signal.d.shadow);
        ++accepted;
    };
    mon.toggleSkip("DD");
    mon.start(u,cfg,root.string());
    assert(mon.status.skipped("DD"));
    mon.cycle(100,wall);
    assert(rec.d.running && rec.d.feeds.size()==3 && mon.slots.count("DD")==0);
    mon.toggleSkip("DD");
    assert(!mon.status.skipped("DD"));
    int con=100;
    for(auto &f:rec.d.feeds){
        e.receive(10,i(1,f.lookup)+s(2,stock(f.symbol,"SMART",con++))+s(3,s(2,"0.01")+s(4,"SMART,ISLAND")),110);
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
        assert(!slot.bot.trial && mon.trials.at(f.symbol).size()==7);
        auto &group=mon.trials.at(f.symbol);
        assert(group[0]->rule.flow==group[2]->rule.flow);
        assert(group[2]->rule.flow!=group[3]->rule.flow);
        assert(group[3]->rule.flow==group[6]->rule.flow);
        assert(group[0]->rule.flow->prints.size()==1);
        assert(group[6]->rule.flow->prints.size()==1);
        for(auto &t:mon.trials.at(f.symbol)){
            assert(t->bot.d.shadow && t->bot.s.cfg.v[autom::kmode]==0 && t->bot.warm);
            assert(t->rule.flow->shares==100 && t->bot.trial==&t->rule);
        }
    }
    assert(e.symbol=="TICKET" && e.con==30);
    auto &feed=rec.d.feeds.front();
    auto sendPrint=[&](int count){
        e.receive(99,i(1,feed.last)+i(2,1)+s(3,i(1,1735826400)+wire::d(3,3.01)+s(4,to_string(count))),130);
    };
    sendPrint(200);
    sendPrint(300);
    for(auto &t:mon.trials.at(feed.symbol)){
        assert(t->rule.flow->shares==600 && t->rule.flow->prints.size()==3);
        assert(t->local.ask==3.01 && t->local.bid==3.0 && t->local.askShares==500);
    }
    assert(!mon.needsFeed("AA"));
    auto &sq=mon.comparisons.at("AA")->bot.d;
    sq.exposed=true;assert(mon.needsFeed("AA"));sq.exposed=false;
    auto &jointState=mon.combined.at("AA").squeeze->bot.d;
    jointState.pendingBuy=true;assert(mon.needsFeed("AA"));jointState.pendingBuy=false;
    assert(!mon.needsFeed("AA"));
    auto &a=mon.slots.at("AA")->bot;
    a.signal=true;
    mon.cycle(132,wall+32);
    assert(!a.signal && !a.d.exposed && !accepted);
    assert(mon.status.feedStates.size()==3);
    assert(mon.status.feedStates.at(0).second.find("Waiting for HOD")==0);
    assert(mon.status.lines.at(0).find("Waiting for HOD")!=string::npos);
    assert(mon.status.lines.at(0).find("pullback")==string::npos);
    mon.input.frame.rows[0].alert=wall+40;
    mon.input.frame.stamp=wall+40;
    a.candidate.qty=10;a.candidate.stop=2.90;a.candidate.limit=3.05;
    a.candidate.trigger=3.01;a.candidate.perShare=.11;
    a.signal=true;
    auto &orderSignal=mon.slots.at("AA")->entrySlot().bot;
    assert(&orderSignal!=&a && orderSignal.signalsOnly && !a.accepted);
    orderSignal.signal=true;
    orderSignal.candidate=a.candidate;
    auto &trial=mon.trials.at("AA").front()->bot;
    trial.signal=true;
    trial.candidate=a.candidate;
    auto &joint=mon.combined.at("AA");
    assert(joint.pull->bot.warm && joint.squeeze && joint.pull->local.ask==3.01);
    joint.pull->bot.candidate=a.candidate;
    joint.pull->bot.signal=true;
    mon.cycle(145,wall+45);
    assert(joint.owner==scanner::Combined::Pullback && !joint.squeeze && joint.pull->bot.qty==10);
    assert(trial.d.exposed && trial.qty==10);
    assert(a.d.exposed && a.qty==10 && accepted==1); // Neither trial nor Combined sent a signal.
    assert(!orderSignal.d.exposed && !orderSignal.d.pendingBuy);
    orderSignal.signal=true;
    mon.cycle(146,wall+46);
    assert(accepted==2 && a.d.exposed && !orderSignal.d.exposed);
    mon.toggleSkip("AA");
    assert(mon.needsFeed("AA"));
    mon.input.frame.rows[3].alert=wall+100;
    mon.input.frame.stamp=wall+100;
    mon.input.frame.rows[0].shares=5e7;
    mon.cycle(420,wall+320);
    assert(mon.slots.count("AA") && mon.slots.size()==3);
    assert(mon.slots.count("DD") && !mon.slots.count("CC"));
    assert(scanner::recent(mon.input.frame.rows[3],mon.input.filters,wall+320));
    mon.input.frame={};
    mon.cycle(740,wall+640);
    assert(rec.d.running && mon.slots.size()==3);
    e.receive(1,i(1,a.market().feed)+i(2,1)+wire::d(3,2.85)+s(4,"500"),750);
    mon.cycle(755,wall+655);
    assert(!a.d.exposed && a.d.stats().trades==1);
    assert(!joint.pull->bot.d.exposed && joint.pull->bot.d.stats().trades==1);
    assert(!trial.d.exposed && trial.d.stats().trades==1);
    assert(mon.trials.at("AA")[1]->bot.d.stats().trades==0);
    assert(!mon.trials.count("CC"));
    assert(mon.status.trades.size()==2 && mon.status.trades[0].shares==10);
    assert(abs(mon.status.net-(a.d.stats().realized-a.d.stats().fees))<1e-6);
    assert(mon.status.totals.at("AA").trades==1);
    assert(mon.status.combinedEnabled && mon.status.pullbackCount()==1);
    assert(!mon.status.trades[0].combined && mon.status.trades[1].combined);
    assert(string(mon.status.trades[1].strategy())=="Combined / Pullback");
    assert(mon.status.combined.trades==1 && abs(mon.status.combined.net-mon.status.net)<1e-6);
    auto net=mon.status.net;
    mon.input.frame=frame;
    mon.input.frame.rows[0].shares=5e7;
    mon.cycle(1060,wall+960);
    assert(!mon.slots.count("AA") && mon.status.net==net);
    assert(!joint.pull && joint.lost>0 && joint.owner==scanner::Combined::Pullback);
    mon.toggleSkip("AA");
    mon.input.frame=frame;
    mon.input.frame.rows[0].alert=wall;
    mon.cycle(1340,wall+1240);
    assert(mon.slots.count("AA") && mon.status.totals.at("AA").last==net);
    assert(mon.status.lines.front().find("59s left")!=string::npos);
    mon.input.frame.stamp=wall+61000;
    mon.cycle(1610,wall+61000);
    assert(mon.status.lines.front().find("Waiting for HOD")!=string::npos);
    assert(count(sent.begin(),sent.end(),3)==0 && count(sent.begin(),sent.end(),4)==0);
    mon.toggleSkip("BB");
    mon.stop("manual");
    assert(mon.status.vetoes.empty());
    assert(mon.trials.empty());
    assert(mon.status.trades.size()==2);
    for(int i=0;i<2000&&rec.d.busy;++i){
        rec.update(1000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!rec.d.busy&&!rec.tap&&!e.capture);
    auto eventDir=root/"Recordings"/rec.d.folder;
    ifstream dispatch(eventDir/"dispatch.tsv"),marketFile(eventDir/"market.tsv");
    string row,marketRow;
    getline(dispatch,row);
    assert(row=="seq\telapsed_us\tworker_ms\tbroker_ms\tkind\tdetail");
    getline(marketFile,marketRow);
    int inputs=0,steps=0,at130=0;
    bool gated=false,enabled=false;
    while(getline(dispatch,row)){
        istringstream parts(row);
        long long seq,us,now,broker;
        string kind,detail;
        assert(parts>>seq>>us>>now>>broker>>kind>>detail);
        assert(broker==wall+now-100);
        if(kind=="input"){
            assert(getline(marketFile,marketRow));
            assert(marketRow.find(to_string(seq)+"\t"+to_string(us)+"\t"+detail+"\t")==0);
            if(now==130)++at130;
            ++inputs;
        }else{
            assert(kind=="step");
            ++steps;
            if(now==132)gated=row.find(" AA=2050 ")!=string::npos;
            if(now==145)enabled=row.find(" AA=3583 ")!=string::npos;
        }
    }
    assert(!getline(marketFile,marketRow) && inputs>20 && at130==5);
    assert(steps>=4 && gated && enabled);
    ifstream events(root/"Recordings"/rec.d.folder/"scanner.tsv");
    string trace((istreambuf_iterator<char>(events)),{});
    assert(trace.find("pb.0.early.audit")!=string::npos && trace.find("pb.25000.standard.audit")!=string::npos);
    assert(trace.find("DD\tveto\ton")!=string::npos && trace.find("AA\tveto\toff")!=string::npos);
    assert(trace.find("combined.owner\tPullback")!=string::npos);
    assert(trace.find("combined.pullback.audit\tclosed ")!=string::npos);
    assert(trace.find("combined.squeeze.audit")!=string::npos);
    assert(trace.find("pb.0.early.decision")!=string::npos);
    assert(trace.find("SIM BUY")!=string::npos && trace.find("netUSD=")!=string::npos);
    assert(trace.find("1 AA [prewarm]")!=string::npos && trace.find("5 EE [Float unknown]")!=string::npos);
    assert(trace.find("4 DD [HOD]")!=string::npos && trace.find("1 AA [position]")!=string::npos);
    events.close();
    std::filesystem::remove_all(root);
    u.shadow=false;
    u.record=false;
    e.broker.sampled=25000;
    mon.start(u,cfg,root.string(),wall);
    mon.cycle(25000,wall);
    {
        auto &f=rec.d.feeds.front();
        e.receive(10,i(1,f.lookup)+s(2,stock(f.symbol,"SMART",con++))+s(3,s(2,"0.01")+s(4,"SMART,ISLAND")),25010);
        e.receive(52,i(1,f.lookup),25011);
        e.receive(58,i(1,f.book)+i(2,1),25012);
        e.receive(1,i(1,f.book)+i(2,1)+wire::d(3,3.0)+s(4,"500"),25013);
        e.receive(1,i(1,f.book)+i(2,2)+wire::d(3,3.01)+s(4,"500"),25014);
        auto &entry=mon.slots.at("AA")->bot;
        assert(entry.signalsOnly && entry.accepted && mon.status.trading);
        entry.warm=entry.signal=true;
        entry.lastTrade=25014;entry.s.latest=wall/1000;
        entry.candidate.qty=10;entry.candidate.stop=2.90;entry.candidate.limit=3.05;
        entry.candidate.trigger=3.01;entry.candidate.perShare=.11;
        mon.input.frame.rows[0].alert=wall+15;
        mon.input.frame.stamp=wall+15;
        mon.cycle(25015,wall+15);
        assert(accepted==3 && !entry.d.exposed && !entry.d.pendingBuy);
        assert(mon.trials.empty() && mon.comparisons.empty() && mon.combined.empty());
        assert(mon.status.trades.empty() && mon.status.totals.empty() && !mon.status.recording);
    }
    mon.stop("manual");
    assert(!std::filesystem::exists(root));
    e.broker.sampled=100;
    u.trade=false;
    for(bool shadow:{false,true}){
        u.shadow=shadow;
        u.record=false;
        mon.start(u,cfg,root.string());
        uint64_t now=shadow?50000:30000;
        mon.cycle(now,wall);
        assert(mon.status.trades.empty() && !mon.status.net);
        assert(rec.d.running && rec.d.monitorOnly && rec.d.folder.empty() && !mon.status.recording);
        assert(mon.status.shadow==shadow && rec.d.feeds.size()==3);
        auto &f=rec.d.feeds.front();
        e.receive(10,i(1,f.lookup)+s(2,stock(f.symbol,"SMART",con++))+s(3,s(2,"0.01")),now+10);
        e.receive(52,i(1,f.lookup),now+11);
        e.receive(58,i(1,f.book)+i(2,1),now+12);
        assert(mon.slots.at(f.symbol)->attached==shadow);
        assert(mon.combined.empty()==!shadow && mon.status.combinedEnabled==shadow && mon.trials.empty());
        rec.update(now+20);
        mon.input.frame.rows[3].alert=wall;
        mon.cycle(now+300,wall+300);
        assert(mon.slots.count("DD") && !mon.slots.count("CC"));
        mon.stop("manual");
        assert(!rec.d.busy && !e.capture && !std::filesystem::exists(root));
    }
    assert(count(sent.begin(),sent.end(),3)==0);
    for(bool shadow:{false,true}){
        u.shadow=shadow;
        mon.start(u,cfg,root.string());
        mon.cycle(55000,wall);
        auto &f=rec.d.feeds.front();
        string sym=f.symbol;
        auto details=s(2,"0.01")+s(58,s(1,"i189")+s(2,"No Opening Trades"));
        e.receive(10,i(1,f.lookup)+s(2,stock(sym,"SMART",con++))+s(3,details),55001);
        assert(mon.status.restricted.empty());
        e.receive(52,i(1,f.lookup),55002);
        assert(!f.book && !f.last && !mon.slots.at(sym)->attached);
        mon.cycle(55003,wall+3);
        assert(!mon.slots.count(sym) && !mon.comparisons.count(sym));
        assert(mon.slots.count("DD") && rec.d.feeds.size()==3);
        assert(scanner::reservation(e,sym,&mon.status)=="NT / Compliance");
        mon.cycle(55400,wall+400);
        assert(!mon.slots.count(sym));
        mon.stop("manual");
        assert(mon.status.restricted.empty());
    }
    // One folder per monitoring interval, including an idle start and gaps.
    u.record=true;
    u.shadow=true;
    u.frame=richer;
    for(auto &row:u.frame.rows)row.relative=2.01;
    u.frame.rows[2].alert=wall;
    u.frame.rows[2].news=0;
    assert(u.filters.explain(u.frame.rows[2])=="Daily RVOL 2.01 < 5");
    mon.start(u,cfg,root.string());
    mon.cycle(60000,wall);
    string folder=rec.d.folder;
    assert(rec.d.running && !folder.empty() && rec.d.feeds.empty());
    for(int i=1;i<=4;++i){
        auto &input=mon.input.frame;
        input.stamp=wall+300*i;
        input.rows[2].relative=i%2?5:2.01;
        mon.cycle(60000+300*i,input.stamp);
        assert(rec.d.running && rec.d.folder==folder);
        assert(rec.d.feeds.size()==size_t(i%2));
        if(i%2)assert(rec.d.feeds[0].symbol=="CC");
    }
    mon.stop("manual");
    for(int i=0;i<2000&&rec.d.busy;++i){
        rec.update(63000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!rec.d.busy);
    ifstream idle(root/"Recordings"/folder/"scanner.tsv");
    string records((istreambuf_iterator<char>(idle)),{});
    assert(records.find("Daily RVOL 2.01 < 5")!=string::npos);
    assert(records.find("CC [HOD]")!=string::npos);
    assert(records.find("XX\thod\t")!=string::npos);
    assert(records.find("filters\t")!=string::npos);
    idle.close();
    std::filesystem::remove_all(root);
    assert(count(sent.begin(),sent.end(),3)==0);
    // No dashboard overnight. Recover the same watch through the first fresh frame,
    // then roll the folder and discard stale subscriptions after a broker gap.
    u.frame={};
    mon.start(u,cfg,root.string());
    mon.cycle(64000,wall);
    assert(rec.d.running && rec.d.feeds.empty() && mon.status.active);
    string first=rec.d.folder;
    mon.input.frame=frame;
    mon.cycle(64300,wall);
    assert(rec.d.folder==first && rec.d.feeds.size()==3);
    auto &slot=*mon.slots.at("AA");
    slot.attached=true;
    slot.bot.ledger.lost=17;
    slot.bot.cooldownUntil=98765;
    mon.interrupted(65000);
    assert(!rec.d.running && mon.retryAt==95000 && mon.slots.empty());
    assert(mon.history.at("AA").first==17 && mon.history.at("AA").second==98765);
    for(int i=0;i<2000&&rec.d.busy;++i){
        rec.update(65000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    mon.cycle(96000,wall+32000);
    assert(rec.d.running && rec.d.folder!=first && rec.d.feeds.empty());
    mon.input.frame=frame;
    mon.input.frame.stamp=wall+32500;
    mon.cycle(96500,wall+32500);
    assert(rec.d.feeds.size()==3 && !mon.retryAt);
    mon.stop("manual");
    for(int i=0;i<2000&&rec.d.busy;++i){
        rec.update(97000);
        this_thread::sleep_for(chrono::milliseconds(1));
    }
    assert(!rec.d.busy);
    std::filesystem::remove_all(root);
    // Exercise the complete scanner subscription path at both capacities.
    for(int limit:{5,10}){
        u.filters.rank=10;
        u.filters.maxFeeds=limit;
        u.frame=expanded;
        for(auto &row:u.frame.rows){row.price=5;row.relative=10;}
        mon.start(u,cfg,root.string());
        uint64_t start=100000*limit;
        mon.cycle(start,wall);
        assert(rec.d.running && int(rec.d.feeds.size())==limit && int(mon.slots.size())==limit);
        for(auto &f:rec.d.feeds){
            e.receive(10,i(1,f.lookup)+s(2,stock(f.symbol,"SMART",con++))+s(3,s(2,"0.01")),start+10);
            e.receive(52,i(1,f.lookup),start+11);
            assert(f.last && f.book && mon.slots.at(f.symbol)->attached);
        }
        rec.update(start+16000);
        assert(rec.d.alarm && !rec.d.wantsFlash());
        mon.cycle(start+16000,wall+16000);
        assert(int(mon.status.lines.size())==limit);
        mon.stop("manual");
        for(int i=0;i<2000&&rec.d.busy;++i){
            rec.update(start+17000);
            this_thread::sleep_for(chrono::milliseconds(1));
        }
        assert(!rec.d.busy && !rec.d.wantsFlash());
    }
    // Manual intent does not reserve a symbol. Automation and actual holdings do.
    u.record=false;
    u.frame=frame;
    u.filters=scanner::Filters{};
    u.filters.maxFeeds=3;
    u.filters.stopMinute=570;
    e.symbol="AA";
    mon.start(u,cfg,root.string(),wall);
    mon.cycle(2000000,wall);
    assert(mon.slots.count("AA"));
    mon.toggleSkip("AA");
    mon.cycle(2000010,wall+10);
    assert(!mon.slots.count("AA") && mon.slots.count("DD"));
    mon.input.frame.rows[0].alert=wall+11;
    mon.input.frame.stamp=wall+11;
    mon.cycle(2000270,wall+270);
    assert(!mon.slots.count("AA"));
    mon.toggleSkip("AA");
    e.armed=true;
    mon.cycle(2000300,wall+300);
    assert(mon.slots.count("AA") && !mon.slots.count("DD"));
    ::Row pending;
    pending.symbol="AA";
    e.rows.push_back(pending);
    mon.cycle(2000600,wall+600);
    assert(mon.slots.count("AA"));
    auto &held=e.portfolio[999];
    held.symbol="AA"; held.stockUSD=true; held.closed=false;
    mon.cycle(2000601,wall+601);
    assert(!mon.slots.count("AA") && mon.slots.count("DD"));
    held.closed=true;
    mon.cycle(2000900,wall+900);
    assert(mon.slots.count("AA") && !mon.slots.count("DD"));
    e.rows.back().done=true;
    e.armed=false;
    e.automation.active=true;
    e.pinned.con=444;
    e.pinned.symbol="BB";
    mon.cycle(2000901,wall+901);
    assert(!mon.slots.count("BB") && mon.slots.count("AA"));
    e.automation.active=false;
    e.pinned=Market{};
    held.closed=false;
    mon.input.frame={};
    mon.cycle(2000902,wall+902);
    assert(!mon.slots.count("AA"));
    held.closed=true;
    mon.input.frame=frame;
    mon.cycle(2001200,wall+1200);
    assert(mon.slots.count("AA") && mon.slots.count("BB"));
    mon.cycle(3800000,wall+1800000);
    assert(!mon.status.active && !rec.d.running && !e.armed);
    mon.start(u,cfg,root.string(),wall);
    mon.interrupted(2000000);
    mon.cycle(3800000,wall+1800000);
    assert(!mon.retryAt && !mon.status.active);
    recording::Display manual;
    manual.alarm=true;
    assert(manual.wantsFlash());
    std::filesystem::remove_all(root);
    assert(count(sent.begin(),sent.end(),3)==0);
    cout<<"Scanner tests passed\n";
}
