#pragma once
#include "scanner/feed.hpp"
#include "recording/recorder.hpp"
#include "automation/controller.hpp"

namespace scanner {
struct Update {
    Frame frame;
    Filters filters;
    bool shadow=false,record=true;
};
struct Status {
    bool active=false,shadow=false;
    string message;
    vector<string> lines;
    bool recording=false;
    vector<string> pinned;
};
inline int64_t epochMs(){return BrokerClock::pcUs()/1000;}

// US Eastern time, using the same US DST calendar as strategy sessions.
// Determine the offset at the actual instant, including the two transition Sundays.
inline int64_t nextStop(int64_t wall,int minute){
    if(minute<0)return 0;
    int64_t base=wall/86400000*86400;
    for(int day=-1;day<=2;++day){
        auto date=base+day*86400;
        auto offset=[](int64_t d){return int(autom::opening(d+43200)-d-14400);};
        int before=offset(date-86400),after=offset(date);
        for(int shift:{before,after}){
            int64_t t=date+minute*60+shift;
            if(t*1000>wall && shift==(t<date+7200+before?before:after))return t*1000;
        }
    }
    return 0;
}
inline string reservation(const Engine &e,const string &name){
    if(e.automation.active && e.autoMarket().symbol==name)return "Automation";
    if(e.armed && e.symbol==name)return "Main armed";
    for(auto &p:e.portfolio)
        if(p.second.stockUSD && !p.second.closed && p.second.symbol==name)return "Account position";
    for(auto &r:e.rows)if(!r.done && r.symbol==name)return "Working order";
    return {};
}
inline vector<string> reservations(const Engine &e,const Frame &f){
    vector<string> blocked;
    for(auto &r:f.rows)if(!reservation(e,r.symbol).empty())blocked.push_back(r.symbol);
    return blocked;
}

// Separate simulation engine per contract. Borrow the recorder streams without
// owning IB subscriptions. No order transport or account state is copied.
struct Slot {
    Engine local;
    autom::Controller bot{local};

    bool attached=false;
    string lastSummary;
    void attach(const recording::Feed &f,const autom::Config &cfg,uint64_t now,autom::Stamp utc){
        attached=true;
        local.synced=local.positions=local.orders=local.history=local.subscribed=true;
        local.account="DU_SIM";
        local.next=1;
        local.transmit=[](const string &){};
        local.symbol=f.symbol;
        local.con=f.con;
        local.feed=f.book;
        local.tick=f.increment;
        local.venues="SMART";
        bot.session=autom::opening(utc);
        bot.ledger.day=bot.session;
        bot.route="SMART";
        bot.hist=f.minute;
        bot.fine=f.fine;
        bot.armed=now;
        bot.stopKind="initial";
        auto shadow=cfg;
        shadow.v[autom::kmode]=0;
        bot.s.seed(bot.session,shadow);
        bot.d.activeConfig=shadow;
        bot.d.shadow=bot.d.active=true;
        bot.audit("scanner "+bot.activation());
    }
    void input(const recording::Feed &f,int id,const string &data,wire::Msg &m,uint64_t now,autom::Stamp utc){
        if(!attached || !bot.d.active)return;
        bot.ticks=f.last;
        if(m.n(1)==f.book){
            if(id==58)local.setType(m.n(2));
            if(id==1)local.applyTick(m.n(2),m.real(3),now,decimal(m.t(4)));
            if(id==2)local.applySize(m,now);
        }
        if(id==17||id==108||id==99||id==1||id==4)bot.observe(id,data,now,utc);
    }
    void cycle(bool eligible,uint64_t now,autom::Stamp utc){
        auto &d=bot.d;
        if(!attached||!d.active)return;
        if(!eligible && !d.exposed){
            bot.signal=false;
            d.pendingBuy=false;
            return;
        }
        if(!d.exposed && (!local.liveBook()||!bot.warm||!bot.ticks||!(local.tick>0))){
            bot.signal=false;
            return;
        }
        bot.step(now,utc);
    }
};
struct Monitor {
    Engine &source;
    recording::Recorder &rec;
    Status status;
    Update input;
    autom::Config cfg;
    string dir;
    map<string,unique_ptr<Slot>> slots;
    uint64_t publishAt=0;
    bool owned=false,seenDashboard=false;
    uint64_t retryAt=0;
    int64_t stopAt=0;
    string lastSelection;
    vector<string> previousAlerts;
    int64_t loggedFrame=0;
    void logFrame(){
        if(!input.record || !owned || loggedFrame==input.frame.stamp)return;
        loggedFrame=input.frame.stamp;
        const auto &rules=input.filters;
        auto describe=[&](const scanner::Row &r){
            auto reason=reservation(source,r.symbol);
            if(reason.empty())reason=rules.explain(r);
            return "rank="+to_string(r.rank)+" price="+fmt(r.price,6)+" float="+fmt(r.shares,0)+
                " volume="+fmt(r.volume,0)+" dailyRVOL="+fmt(r.relative,6)+" gain="+fmt(r.gain,6)+" news="+to_string(r.news)+
                " hodMs="+to_string(r.alert)+" filter="+(reason.empty()?"pass":reason);
        };
        vector<string> current;
        for(const auto &a:input.frame.alerts){
            string key=a.symbol+" "+to_string(a.secondsET)+" "+to_string(a.alert)+" "+a.strategy;
            current.push_back(key);
            if(find(previousAlerts.begin(),previousAlerts.end(),key)!=previousAlerts.end())continue;
            auto row=find_if(input.frame.rows.begin(),input.frame.rows.end(),
                             [&](const auto &r){return r.symbol==a.symbol;});
            string detail="timeETsec="+to_string(a.secondsET)+" kind="+
                (a.kind==0?"history":a.kind==1?"timely":"late")+" alert "+describe(a)+
                " | gainers "+(row==input.frame.rows.end()?"outside top 10":describe(*row));
            rec.scannerEvent(a.symbol,"hod",detail);
        }
        previousAlerts=std::move(current);
        for(const auto &r:input.frame.rows)
            if(r.rank<=rules.rank)rec.scannerEvent(r.symbol,"candidate",describe(r));
    }
    map<string,pair<double,uint64_t>> history;
    Monitor(Engine &e,recording::Recorder &r):source(e),rec(r){}
    void start(const Update &u,autom::Config settings,string folder,int64_t wall=epochMs()){
        if(status.active || rec.d.busy || !source.ready() || !u.filters.valid())return;
        settings.v[autom::kmode]=0;
        if(u.shadow&&!settings.valid())return;
        status={true,u.shadow,"Waiting for dashboard",{}};
        seenDashboard=false;
        retryAt=0;
        status.recording=u.record;
        publishAt=0;
        history.clear();
        loggedFrame=0;
        previousAlerts.clear();
        input=u;
        stopAt=nextStop(wall,u.filters.stopMinute);
        cfg=settings;
        dir=std::move(folder);
        rec.tap=[this](const recording::Feed &f,int id,const string &data,wire::Msg &m,uint64_t now){
            if(!status.shadow || !f.book)return;
            auto it=slots.find(f.symbol);
            if(it==slots.end())return;
            auto &s=*it->second;
            auto utc=source.broker.seconds(now);
            if(!s.attached){
                s.bot.trace=[this,sym=f.symbol](const string &kind,const string &text){
                    rec.scannerEvent(sym,kind,text);
                };
                s.attach(f,cfg,now,utc);
                auto &saved=history[f.symbol];
                s.bot.ledger.lost=saved.first;
                s.bot.cooldownUntil=saved.second;
            }
            s.local.halts.states[f.con]=source.halts.get(f.con);
            s.input(f,id,data,m,now,utc);
        };
        stonkerLog.add(string("Scanner monitoring")+(u.record?" + recording":"")+(u.shadow?" + Shadow":""));
    }
    // Preserve filters, tap, loss limits and cooldowns across a transport gap.
    // A new subscription must warm up from scratch. Never carry simulated fills over a gap.
    void interrupted(uint64_t now){
        if(!status.active)return;
        retryAt=now+30000;
        status.message="IBKR disconnected / retrying every 30s";
        status.lines.clear();
        status.pinned.clear();
        for(auto &pair:slots){
            auto &s=*pair.second;
            if(s.attached)history[pair.first]={s.bot.ledger.lost,s.bot.cooldownUntil};
            if(s.bot.d.exposed){
                rec.scannerEvent(pair.first,"unfinished","IBKR disconnected");
                stonkerLog.add("Scanner unfinished simulation "+pair.first);
            }
        }
        slots.clear();
        owned=false;
        input.frame={};
        loggedFrame=0;
        previousAlerts.clear();
        seenDashboard=false;
        publishAt=0;
        rec.stop("disconnect",false);
        stonkerLog.add("Scanner paused / retrying IBKR");
    }
    void stop(string why,bool connected=true){
        if(!status.active)return;
        retryAt=0;
        rec.tap={};
        if(owned)rec.stop(connected?"manual":why,connected);
        for(auto &p:slots)if(p.second->bot.d.exposed)
            stonkerLog.add("Scanner unfinished simulation "+p.first);
        slots.clear();
        owned=false;
        status={false,false,why,{}};
        stonkerLog.add("Scanner "+why);
    }
    bool checkStop(int64_t wall){
        if(!status.active||!stopAt||wall<stopAt)return false;
        rec.scannerEvent("-","stop","Scheduled stop ET");
        stop("Scheduled stop ET",source.ready());
        return true;
    }
    bool cycle(uint64_t now,int64_t wall){
        if(checkStop(wall))return true;
        if(!status.active)return false;
        if(retryAt){
            if(!source.ready()||rec.d.busy)return false;
            retryAt=0;
            stonkerLog.add("Scanner resumed after broker sync");
        }
        if(!source.ready() || (owned&&!rec.d.running)){
            stop("Scanner stopped. Check connection or recorder.",source.ready());
            return true;
        }
        bool online=input.frame.fresh(wall);
        bool refresh=now>=publishAt;
        if(!refresh)for(auto &p:slots)if(!reservation(source,p.first).empty()){refresh=true;break;}
        if(refresh){
            vector<string> names;
            // Keep open simulations and their exits even when rank or browser changes.
            for(auto &p:slots)if(p.second->bot.d.exposed && reservation(source,p.first).empty())names.push_back(p.first);
            status.pinned=names;
            names=scanner::select(input.frame,input.filters,wall,std::move(names),reservations(source,input.frame));
            // Freeze the existing recorder on browser loss. Never admit new entries.
            if(!online)for(auto &f:rec.d.feeds)if(slots.count(f.symbol)&&reservation(source,f.symbol).empty()&&
                find(names.begin(),names.end(),f.symbol)==names.end())names.push_back(f.symbol);
            publishAt=now+250;
            for(auto it=slots.begin();it!=slots.end();)
                if(find(names.begin(),names.end(),it->first)==names.end()){
                    auto &s=*it->second;
                    if(s.attached)history[it->first]={s.bot.ledger.lost,s.bot.cooldownUntil};
                    auto why=reservation(source,it->first);
                    if(s.bot.d.exposed){
                        rec.scannerEvent(it->first,"unfinished",why);
                        stonkerLog.add("Scanner unfinished simulation "+it->first+" / "+why);
                    }
                    rec.scannerEvent(it->first,"removed",why.empty()?"No longer selected":why);
                    it=slots.erase(it);
                }
                else ++it;
            if(owned||!rec.d.busy){
                for(auto &sym:names)if(!slots.count(sym)){
                    auto &s=slots[sym];
                    s=make_unique<Slot>();

                }
                if(owned)rec.change(names,now);
                else {
                    rec.start(names,dir,now,input.record);
                    lastSelection.clear();
                    owned=rec.d.running;
                    if(!owned){stop("Recorder start failed");return true;}
                    const auto &f=input.filters;
                    rec.scannerEvent("-","filters","rank="+to_string(f.rank)+" maxFeeds="+to_string(f.maxFeeds)+" min="+fmt(f.low,6)+
                        " minVolume="+fmt(f.minVolume,0)+" stopMinuteET="+to_string(f.stopMinute)+
                        " max="+fmt(f.high,6)+" float="+fmt(f.shares,0)+" dailyRVOL="+fmt(f.relative,6)+
                        " gain="+fmt(f.gain,6)+" news="+to_string(f.news)+" hodSec="+to_string(f.window)+
                        " shadow="+to_string(input.shadow));
                }
            }
            if(online)seenDashboard=true;
            status.message=!online?(seenDashboard?"Scanner stale / entries paused":"Waiting for dashboard / monitoring active"):
                names.empty()?"No matches / see Selection":"Monitoring "+to_string(names.size())+" of "+to_string(input.filters.maxFeeds);
            if(owned)status.message+=input.record?"   /   Recording "+rec.d.folder:"   /   Record off";
            // Record changes to the whole ranking, including names that failed a filter.
            if(owned && input.record){
                string summary=online?"":"stale";
                if(online)for(const auto &r:input.frame.rows){
                    string why=reservation(source,r.symbol);
                    if(why.empty())why=input.filters.reject(r);
                    if(find(status.pinned.begin(),status.pinned.end(),r.symbol)!=status.pinned.end())
                        why="position";
                    else if(why.empty())
                        why=!slots.count(r.symbol)?"waitlist":
                            recent(r,input.filters,wall)?"HOD":"prewarm";
                    summary+=to_string(r.rank)+" "+r.symbol+" ["+why+"] ";
                }
                if(summary!=lastSelection){
                    rec.scannerEvent("-","selection",summary);
                    lastSelection=summary;
                }
            }
            status.lines.clear();
            for(auto &f:rec.d.feeds)if(slots.count(f.symbol)){
                auto &s=*slots.at(f.symbol);
                auto &bot=s.bot;
                string summary=online?"unranked":"stale";
                if(online)for(auto &r:input.frame.rows)if(r.symbol==f.symbol){
                    summary="volume="+fmt(r.volume,0)+" rank="+to_string(r.rank)+" float="+fmt(r.shares,0)+" rvol="+fmt(r.relative)+
                        " gain="+fmt(r.gain)+" news="+to_string(r.news)+" hodMs="+to_string(r.alert);
                }
                if(summary!=s.lastSummary){
                    rec.scannerEvent(f.symbol,"scanner",summary);
                    s.lastSummary=summary;
                }
                string line=f.symbol+"   "+f.state();
                if(status.shadow){
                    bool activeHod=false;
                    for(auto &r:input.frame.rows)if(r.symbol==f.symbol)activeHod=recent(r,input.filters,wall);
                    if(bot.d.exposed)line+="   In position";
                    else if(input.filters.hod&&!activeHod)line+="   Waiting for HOD";
                    line+="   "+string(bot.warm?"Warm":"Warming up");
                    auto &stats=bot.d.stats();
                    line+="   Net $"+fmt(stats.realized-stats.fees)+"   "+bot.d.status;
                }
                status.lines.push_back(line);
            }
        }
        if(online)logFrame();
        if(!refresh && !status.shadow)return false;
        if(status.shadow)for(auto &pair:slots){
            auto &s=*pair.second;
            if(!s.attached)continue;
            bool allow=false;
            if(online&&source.broker.fresh(now))for(auto &r:input.frame.rows)
                if(r.symbol==pair.first && input.filters.reject(r).empty() &&
                   (!input.filters.hod || recent(r,input.filters,wall)))allow=true;
            auto &halt=source.halts.get(s.local.con);
            s.local.halts.states[s.local.con]=halt;
            s.cycle(allow&&!halt.active()&&s.bot.ledger.lost<cfg.v[autom::kloss],now,source.broker.seconds(now));
        }
        return refresh;
    }
};
}
