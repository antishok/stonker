#pragma once
#include "scanner/feed.hpp"
#include "scanner/squeeze.hpp"
#include "recording/recorder.hpp"
#include "automation/controller.hpp"

namespace scanner {
struct Update {
    Frame frame;
    Filters filters;
    bool shadow=false,record=true,trade=false;
};
struct ClosedTrade {
    string symbol;
    autom::Stamp entered=0, exited=0;
    int shares=0;
    double entry=0, exit=0, net=0;
    bool squeeze=false,combined=false;
    const char *strategy() const {
        if(combined)return squeeze?"Combined / Squeeze":"Combined / Pullback";
        return squeeze?"Squeeze":"Pullback";
    }
};
struct Totals {
    int trades=0;
    double net=0,last=0;
};
struct Status {
    bool active=false,shadow=false;
    string message;
    vector<string> lines;
    bool recording=false, trading=false;
    string brokerSymbol, brokerStatus;
    vector<string> pinned;
    vector<string> vetoes;
    bool skipped(const string &symbol) const {
        return find(vetoes.begin(),vetoes.end(),symbol)!=vetoes.end();
    }
    LightWatch::Bands bands;
    vector<ClosedTrade> trades;
    vector<pair<string,string>> feedStates;
    map<string,Totals> totals;
    double net=0;
    int unfinished=0;
    Totals squeeze,combined;
    bool combinedEnabled=false;
    int combinedUnfinished=0;
    int pullbackCount() const {return int(trades.size())-squeeze.trades-combined.trades;}
    int squeezeUnfinished=0;
    map<string,wire::Restriction> restricted;
    void close(const ClosedTrade &t){
        trades.push_back(t);
        auto &row=t.combined?combined:t.squeeze?squeeze:totals[t.symbol];
        ++row.trades;
        row.last=t.net;
        row.net+=t.net;
        if(!t.squeeze && !t.combined)net+=t.net;
    }
};
inline int64_t epochMs(){return BrokerClock::pcUs()/1000;}

// US Eastern time, using the same US DST calendar as strategy sessions.
// Determine the offset at the actual instant, including the two transition Sundays.
inline string timeET(autom::Stamp utc){
    int sec=int(utc-autom::opening(utc)+14400);
    char stamp[20];
    snprintf(stamp,sizeof stamp,"%02d:%02d:%02d",sec/3600,sec/60%60,sec%60);
    return stamp;
}
// Old bridges carry receipt time on initial rows. Reconstruct the original
// clock time once, using the Eastern date at observation, never at refresh.
inline void applyHistory(Frame &frame,map<string,int64_t> &seen){
    if(!frame.stamp){seen.clear();return;}
    for(auto &a:frame.alerts)if(a.kind==0){
        auto received=a.alert;
        auto original=(autom::opening(received/1000)+a.secondsET-14400)*1000;
        a.alert=(a.secondsET>=14400 && a.secondsET<72000 && original<=received &&
                 received-original<=3600000)?original:0;
        if(a.alert)seen[a.symbol]=max(seen[a.symbol],a.alert);
    }
    for(auto it=seen.begin();it!=seen.end();){
        if(it->second>frame.stamp || frame.stamp-it->second>3600000)it=seen.erase(it);
        else ++it;
    }
    for(auto &r:frame.rows)if(seen.count(r.symbol))r.alert=max(r.alert,seen.at(r.symbol));
}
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
inline string reservation(const Engine &e,const string &name,const Status *state=nullptr){
    if(state && state->restricted.count(name))return state->restricted.at(name).label;
    if(state && state->brokerSymbol==name && e.managedContract(e.autoMarket().con) &&
       e.autoMarket().symbol==name)return {};
    if(e.automation.active && e.autoMarket().symbol==name)return "Automation";
    for(auto &p:e.portfolio)
        if(p.second.stockUSD && !p.second.closed && p.second.symbol==name)return "Account position";
    return {};
}
inline vector<string> reservations(const Engine &e,const Frame &f,const Status *state=nullptr){
    vector<string> blocked;
    for(auto &r:f.rows)if((state && state->skipped(r.symbol)) || !reservation(e,r.symbol,state).empty())blocked.push_back(r.symbol);
    return blocked;
}

// Separate simulation engine per contract. Borrow the recorder streams without
// owning IB subscriptions. No order transport or account state is copied.
struct Slot {
    // When both modes are enabled the broker evaluator shares market events
    // with Shadow but never borrows its fills, cooldown or loss budget.
    unique_ptr<Slot> broker;
    Slot &entrySlot(){return broker?*broker:*this;}
    Engine local;
    autom::Controller bot{local};

    bool attached=false;
    autom::Stamp entered=0;
    int entryQty=0;
    double entryPrice=0;
    void account(Status &status,const string &symbol,autom::Stamp utc,int before,bool squeeze=false,bool combined=false){
        auto &s=bot.d.stats();
        if(s.qty>0 && !entryQty){
            entered=utc;
            entryQty=s.qty;
            entryPrice=s.avg;
        }
        if(s.trades>before && entryQty){
            status.close({symbol,entered,utc,entryQty,entryPrice,
                          entryPrice+s.lastGross/entryQty,s.lastGross-s.lastFees,squeeze,combined});
            entryQty=0;
        }
    }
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
        local.venues=f.venues.empty()?"SMART":f.venues;
        local.nt=f.nt;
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
    static void bookUpdate(Market &book,int id,wire::Msg &m,uint64_t now){
        if(id==58)book.setType(m.n(2));
        if(id==1)book.applyTick(m.n(2),m.real(3),now,decimal(m.t(4)));
        if(id==2)book.applySize(m,now);
    }
    void input(const recording::Feed &f,int id,const string &data,wire::Msg &m,uint64_t now,autom::Stamp utc,
               const Market *shared=nullptr){
        if(!attached || !bot.d.active)return;
        bot.ticks=f.last;
        if(m.n(1)==f.book && (id==58 || id==1 || id==2)){
            if(shared){if(shared!=&local)static_cast<Market&>(local)=*shared;}
            else bookUpdate(local,id,m,now);
            if(id==1 && m.n(2)==1)bot.observeBid(m.real(3));
        }else if(id==99 && m.n(1)==f.last && m.n(2)==1){
            if(f.print.serial)bot.observeLast(f.print,now,utc);
            else bot.observeLast(LastPrint::decode(m),now,utc);
        }else if(id==17||id==108||id==4)bot.observe(id,data,now,utc);
    }
    void cycle(bool eligible,uint64_t now,autom::Stamp utc){
        auto &d=bot.d;
        if(!attached||!d.active)return;
        if(!eligible && !d.exposed){
            bot.signal=bot.waitingPrint=false;
            d.pendingBuy=false;
            return;
        }
        if(!d.exposed && (!local.liveBook()||!bot.warm||!bot.ticks||!(local.tick>0))){
            bot.signal=bot.waitingPrint=false;
            return;
        }
        bot.step(now,utc);
    }
};
// Read-only companion. It cannot subscribe, reserve a feed, or transmit orders.
struct SqueezeSlot : Slot {
    SqueezeTape tape;
    uint64_t lastDiagnostic=0;
    void begin(const recording::Feed &f,autom::Config c,uint64_t now,autom::Stamp utc){
        using namespace autom;
        c.v[kspread]=1;
        c.v[kspreadCents]=0;
        c.v[ktimeout]=0;
        c.v[ksize]=0;
        c.set(kstop,"3%");
        c.set(kchase,"1%");
        bot.d.stopAfterTrade=true;
        attach(f,c,now,utc);
        bot.warm=true; // Only real-time prints build the comparison candles.
    }
    void receive(const recording::Feed &f,int id,const string &data,wire::Msg &m,uint64_t now,autom::Stamp utc,const Market *shared=nullptr){
        if(!bot.d.active)return;
        if(id!=99){
            if(id==17||id==108)return;
            input(f,id,data,m,now,utc,shared);
            if(id==1 && m.n(1)==f.book && (m.n(2)==1||m.n(2)==2))
                tape.quote(now,local.bid,local.ask);
            return;
        }
        if(m.n(1)!=f.last || m.n(2)!=1 || local.halts.get(f.con).active())return;
        auto print=f.print.serial?f.print:LastPrint::decode(m);
        autom::Stamp t=print.time;
        double px=print.price,size=print.size;
        if(print.excluded||!(px>0&&size>0)||!isfinite(px*size)||
           t<utc-2||t>utc+1||t<bot.session||t<bot.s.latest)return;
        bot.ticks=f.last;
        bot.lastTrade=now;
        bot.s.add({t,px,px,px,px,size,px*size});
        if(bot.d.exposed){
            if(px<=bot.stop)bot.closeFor(bot.stopKind+"-stop-trade");
        }else tape.print(now,px,size);
    }
    void advance(bool eligible,uint64_t now,autom::Stamp utc,SqueezeAttempts &a,Status *out){
        auto &d=bot.d;
        if(!d.active || !d.shadow)return;
        int before=d.stats().trades;
        if(!d.exposed){
            // No late admission of an old trigger after a pause or missed fill.
            if(!eligible || utc<bot.session || utc>=bot.session+19800){
                if(d.pendingBuy)bot.audit("cancel pending - ineligible");
                bot.signal=d.pendingBuy=false;
                tape.confirm=0;
                return;
            }
            if(!d.pendingBuy){
                if(!a.ready(now)||now<bot.armed+10000||!bot.ticks||!bot.fresh(now)||
                   !local.liveBook()||!bot.trouble.empty()||!(local.tick>0)){
                    tape.confirm=0;
                    return;
                }
                auto trigger=tape.take(now,local.bid,local.ask);
                if(!trigger.level)return;
                auto p=squeezePlan(trigger,bot.s.cfg,local.tick);
                if(!p.qty || local.ask>p.limit+1e-8 || local.bid<=p.stop){
                    if(!lastDiagnostic||now-lastDiagnostic>=1000){
                        bot.audit("skip flags="+to_string(trigger.warnings)+" price="+fmt(trigger.price,4));
                        lastDiagnostic=now;
                    }
                    return;
                }
                bot.audit("signal flags="+to_string(trigger.warnings)+" move5="+fmt(trigger.gain,3)+
                    " dollars2="+fmt(trigger.turnover,0)+" attempt="+to_string(a.tries+1)+
                    " spreadCents="+fmt((local.ask-local.bid)*100,4));
                bot.candidate=p;
                bot.signal=true;
                ++a.tries;
                a.next=now+30000;
            }else tape.confirm=0;
        }
        bot.step(now,utc);
        if(d.exposed)a.filled=true;
        if(out)account(*out,local.symbol,utc,before,true);
    }
    void advance(bool eligible,uint64_t now,autom::Stamp utc,SqueezeAttempts &a,Status &out){
        advance(eligible,now,utc,a,&out);
    }
};
// Trial slots never participate in selection, pinning, account totals or UI history.
struct TrialSlot : Slot {
    autom::PullbackTrial rule;
    string tag;
    TrialSlot(int minimum, bool early) {
        rule.minimum=minimum;
        rule.early=early;
        bot.trial=&rule;
        tag="pb."+to_string(minimum)+(early?".early.":".standard.");
    }
};
// Record + Shadow only. One owner per ticker for the entire monitoring session.
// The two contenders warm independently on the same input. A pending entry
// reserves one pass at a time, but only a positive fill retires its rival.
struct Combined {
    enum Owner { None, Pullback, Squeeze } owner=None;
    static constexpr unsigned pullGate=1024, squeezeGate=2048;
    unique_ptr<Slot> pull;
    unique_ptr<SqueezeSlot> squeeze;
    SqueezeAttempts attempts;
    double lost=0;
    uint64_t cooldown=0;
    autom::Stamp resume=0;
    bool lastLost=false,unfinished=false;
    function<void(const string &,const string &)> emit;

    void begin(const recording::Feed &f,const autom::Config &cfg,uint64_t now,autom::Stamp utc){
        if(unfinished || owner==Squeeze)return;
        pull=make_unique<Slot>();
        auto &p=pull->bot;
        p.trace=[this](const string &k,const string &v){emit("pullback."+k,v);};
        p.ledger.lost=lost;
        p.cooldownUntil=cooldown;
        pull->attach(f,cfg,now,utc);
        p.resumeBar=resume;
        p.s.lastTradeLost=lastLost;
        if(owner==Pullback){
            emit("resume","Pullback");
            return;
        }
        squeeze=make_unique<SqueezeSlot>();
        squeeze->bot.trace=[this](const string &k,const string &v){emit("squeeze."+k,v);};
        squeeze->begin(f,cfg,now,utc);
    }
    void receive(const recording::Feed &f,int id,const string &data,wire::Msg &m,
                 uint64_t now,autom::Stamp utc,const Engine &shared){
        if(pull && (utc<pull->bot.session+19800 || pull->bot.d.exposed)){
            pull->local.halts.states[f.con]=shared.halts.get(f.con);
            pull->input(f,id,data,m,now,utc,&shared);
        }
        if(squeeze && (utc<squeeze->bot.session+19800 || squeeze->bot.d.exposed)){
            squeeze->local.halts.states[f.con]=shared.halts.get(f.con);
            squeeze->receive(f,id,data,m,now,utc,&shared);
        }
    }
    unsigned gates(bool allow,bool qualified,autom::Stamp utc)const{
        unsigned mask=0;
        if(pull && allow && utc<pull->bot.session+19800 &&
           pull->bot.ledger.lost<pull->bot.s.cfg.v[autom::kloss])mask|=pullGate;
        if(squeeze && qualified && utc<squeeze->bot.session+19800)mask|=squeezeGate;
        return mask;
    }
    void advance(unsigned mask,uint64_t now,autom::Stamp utc,const Engine &source,Status *out=nullptr){
        if(!pull && !squeeze)return;
        bool sqPending=squeeze && squeeze->bot.d.pendingBuy;
        if(pull){
            auto &p=*pull;
            p.local.halts.states[p.local.con]=source.halts.get(p.local.con);
            bool pending=p.bot.d.pendingBuy;
            int before=p.bot.d.stats().trades;
            p.cycle(!sqPending && (mask&pullGate),now,utc);
            if(out)p.account(*out,p.local.symbol,utc,before,false,true);
            if(owner==None && p.bot.d.stats().qty>0){
                owner=Pullback;
                squeeze.reset();
                emit("owner","Pullback");
            }
            // Never reuse a Squeeze print from a reserved or resolving pass.
            if(pending || p.bot.d.pendingBuy){
                if(squeeze)squeeze->tape.confirm=0;
                return;
            }
        }
        if(squeeze){
            auto &s=*squeeze;
            s.local.halts.states[s.local.con]=source.halts.get(s.local.con);
            int before=s.bot.d.stats().trades;
            s.advance(mask&squeezeGate,now,utc,attempts,nullptr);
            if(out)s.account(*out,s.local.symbol,utc,before,true,true);
            if(owner==None && s.bot.d.stats().qty>0){
                owner=Squeeze;
                pull.reset();
                emit("owner","Squeeze");
            }
        }
    }
    void detach(const string &reason){
        if(pull){
            auto &b=pull->bot;
            lost=b.ledger.lost;
            cooldown=b.cooldownUntil;
            resume=b.resumeBar;
            lastLost=b.s.lastTradeLost;
        }
        for(Slot *slot:{pull.get(),static_cast<Slot*>(squeeze.get())}){
            if(!slot)continue;
            auto &b=slot->bot;
            string name=slot==pull.get()?"Pullback":"Squeeze";
            if(b.d.stats().qty){
                unfinished=true;
                emit("unfinished",name+" shares="+to_string(b.d.stats().qty)+" "+reason);
            }else if(b.d.pendingBuy)emit("cancelled",name+" "+reason);
        }
        pull.reset();
        squeeze.reset();
    }
};

struct Monitor {
    Engine &source;
    recording::Recorder &rec;
    Status status;
    LightWatch watch;
    Update input;
    autom::Config cfg;
    string dir;
    map<string,unique_ptr<Slot>> slots;
    map<string,unique_ptr<SqueezeSlot>> comparisons;
    map<string,SqueezeAttempts> attempts;
    map<string,Combined> combined;
    map<string,vector<unique_ptr<TrialSlot>>> trials;
    map<pair<string,string>,pair<double,uint64_t>> trialHistory;
    void startTrials(const recording::Feed &f,uint64_t now,autom::Stamp utc){
        if(!status.shadow || utc>=autom::opening(utc)+19800)return;
        auto &pair=combined[f.symbol];
        pair.emit=[this,sym=f.symbol](const string &kind,const string &text){
            rec.scannerEvent(sym,"combined."+kind,text);
        };
        pair.begin(f,cfg,now,utc);
        if(!input.record)return;
        auto &group=trials[f.symbol];
        auto one=make_shared<autom::BuyingWindow>(),two=make_shared<autom::BuyingWindow>();
        for(int minimum:{0,10000,17500,25000})for(bool early:{false,true}){
            if(!minimum && !early)continue; // Primary Pullback is the control.
            auto &t=*group.emplace_back(make_unique<TrialSlot>(minimum,early));
            t.rule.flow=minimum>10000?two:one;
            t.bot.trace=[this,sym=f.symbol,tag=t.tag](const string &kind,const string &text){
                if(kind=="audit" || text.find("SIM ")==0)
                    rec.scannerEvent(sym,tag+kind,text);
            };
            auto saved=trialHistory[{f.symbol,t.tag}];
            t.bot.ledger.lost=saved.first;
            t.bot.cooldownUntil=saved.second;
            t.attach(f,cfg,now,utc);
        }
    }
    void dropComparison(const string &symbol,const string &reason){
        auto pair=combined.find(symbol);
        if(pair!=combined.end()){
            bool wasUnfinished=pair->second.unfinished;
            pair->second.detach(reason);
            if(!wasUnfinished && pair->second.unfinished)++status.combinedUnfinished;
        }
        auto group=trials.find(symbol);
        if(group!=trials.end()){
            for(auto &t:group->second){
                auto &b=t->bot;
                trialHistory[{symbol,t->tag}]={b.ledger.lost,b.cooldownUntil};
                if(b.d.exposed || b.d.pendingBuy)
                    rec.scannerEvent(symbol,t->tag+(b.d.exposed?"unfinished":"cancelled"),
                                     reason+" shares="+to_string(b.qty));
            }
            trials.erase(group);
        }
        auto it=comparisons.find(symbol);
        if(it==comparisons.end())return;
        if(it->second->bot.d.exposed){
            ++status.squeezeUnfinished;
            rec.scannerEvent(symbol,"squeeze.unfinished",reason);
        }
        comparisons.erase(it);
    }
    void endComparisons(const string &reason){
        for(auto &item:combined)if(item.second.pull || item.second.squeeze)dropComparison(item.first,reason);
        while(!trials.empty())dropComparison(trials.begin()->first,reason);
        while(!comparisons.empty())dropComparison(comparisons.begin()->first,reason);
    }
    uint64_t publishAt=0;
    bool owned=false,seenDashboard=false;
    uint64_t retryAt=0;
    int64_t stopAt=0;
    string lastSelection;
    vector<string> previousAlerts;
    int64_t loggedFrame=0;
    void toggleSkip(const string &symbol){
        if(symbol.empty())return;
        auto &list=status.vetoes;
        auto i=find(list.begin(),list.end(),symbol);
        bool skip=i==list.end();
        if(skip)list.push_back(symbol);else list.erase(i);
        if(status.active && owned && input.record)
            rec.scannerEvent(symbol,"veto",skip?"on":"off");
        publishAt=0;
    }
    void logFrame(){
        if(!input.record || !owned || loggedFrame==input.frame.stamp)return;
        loggedFrame=input.frame.stamp;
        const auto &rules=input.filters;
        auto describe=[&](const scanner::Row &r){
            auto reason=reservation(source,r.symbol,&status);
            if(status.skipped(r.symbol))reason="Skipped";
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
            if(r.rank<=rules.rank)rec.scannerEvent(r.symbol,"candidate",describe(r)+" turnoverBand="+
                to_string(status.bands.count(r.symbol)?status.bands.at(r.symbol):-1));
    }
    map<string,pair<double,uint64_t>> history;
    function<void(const autom::Controller &)> onEntry;
    Monitor(Engine &e,recording::Recorder &r):source(e),rec(r){}
    void start(const Update &u,autom::Config settings,string folder,int64_t wall=epochMs()){
        if(status.active || rec.d.busy || !source.ready() || !u.filters.valid())return;
        if(u.trade && (!onEntry || source.automation.active))return;
        settings.v[autom::kmode]=0;
        if((u.shadow||u.trade)&&!settings.valid())return;
        auto skips=std::move(status.vetoes);
        status={true,u.shadow,"Waiting for dashboard",{}};
        status.vetoes=std::move(skips);
        watch={};
        seenDashboard=false;
        retryAt=0;
        status.trading=u.trade;
        status.recording=u.record;
        status.combinedEnabled=u.shadow;
        publishAt=0;
        history.clear();
        trialHistory.clear();
        attempts.clear();
        combined.clear();
        loggedFrame=0;
        previousAlerts.clear();
        input=u;
        stopAt=nextStop(wall,u.filters.stopMinute);
        cfg=settings;
        dir=std::move(folder);
        rec.tap=[this](const recording::Feed &f,int id,const string &data,wire::Msg &m,uint64_t now){
            // Only accept a completed, unambiguous USD stock lookup. Defer
            // selection until cycle() so capture's feed iterator stays valid.
            if(id==52 && f.matches==1 && f.con>0 && f.nt){
                status.restricted[f.symbol]=f.nt;
                rec.scannerEvent(f.symbol,"restricted",f.nt.text);
                stonkerLog.add("Scanner "+f.symbol+" NT / "+f.nt.text);
                publishAt=0;
                return;
            }
            if((!status.shadow && !input.trade) || !f.book)return;
            auto it=slots.find(f.symbol);
            if(it==slots.end())return;
            auto &s=*it->second;
            auto utc=f.brokerMs/1000;
            if(!s.attached){
                s.bot.trace=[this,sym=f.symbol](const string &kind,const string &text){
                    rec.scannerEvent(sym,kind,text);
                };
                s.attach(f,cfg,now,utc);
                if(input.trade){
                    if(status.shadow){
                        s.broker=make_unique<Slot>();
                        s.broker->attach(f,cfg,now,utc);
                    }
                    auto &b=s.entrySlot().bot;
                    b.signalsOnly=true;
                    if(!f.venues.empty())b.accepted=onEntry;
                    else status.brokerStatus=f.symbol+" / missing broker routes";
                }
                startTrials(f,now,utc);
                if(status.shadow && !attempts[f.symbol].filled && utc<autom::opening(utc)+19800){
                    auto &other=comparisons[f.symbol];
                    other=make_unique<SqueezeSlot>();
                    other->bot.trace=[this,sym=f.symbol](const string &kind,const string &text){
                        rec.scannerEvent(sym,"squeeze."+kind,text);
                    };
                    other->begin(f,cfg,now,utc);
                }
                auto &saved=history[f.symbol];
                s.bot.ledger.lost=saved.first;
                s.bot.cooldownUntil=saved.second;
            }
            s.local.halts.states[f.con]=source.halts.get(f.con);
            // Keep the common book current even if the primary strategy has stopped.
            if(m.n(1)==f.book)Slot::bookUpdate(s.local,id,m,now);
            s.input(f,id,data,m,now,utc,&s.local);
            if(s.broker){
                s.broker->local.halts.states[f.con]=source.halts.get(f.con);
                s.broker->input(f,id,data,m,now,utc,&s.local);
            }
            auto cmp=comparisons.find(f.symbol);
            if(cmp!=comparisons.end()){
                cmp->second->local.halts.states[f.con]=source.halts.get(f.con);
                cmp->second->receive(f,id,data,m,now,utc,&s.local);
            }
            auto pair=combined.find(f.symbol);
            if(pair!=combined.end())pair->second.receive(f,id,data,m,now,utc,s.local);
            auto group=trials.find(f.symbol);
            if(group!=trials.end())for(auto &t:group->second){
                if(utc>=t->bot.session+19800 && !t->bot.d.exposed)continue;
                t->local.halts.states[f.con]=source.halts.get(f.con);
                t->input(f,id,data,m,now,utc,&s.local);
            }
        };
        stonkerLog.add(string("Scanner monitoring")+(u.record?" + recording":"")+(u.shadow?" + Shadow":""));
    }
    // Preserve filters, tap, loss limits and cooldowns across a transport gap.
    // A new subscription must warm up from scratch. Never carry simulated fills over a gap.
    void interrupted(uint64_t now){
        if(!status.active)return;
        endComparisons("disconnect");
        status.restricted.clear();
        retryAt=now+30000;
        status.message="IBKR disconnected / retrying every 30s";
        status.lines.clear();status.feedStates.clear();
        status.pinned.clear();
        watch={};status.bands.clear();
        for(auto &pair:slots){
            auto &s=*pair.second;
            if(s.attached)history[pair.first]={s.bot.ledger.lost,s.bot.cooldownUntil};
            if(s.bot.d.exposed){
                ++status.unfinished;
                rec.scannerEvent(pair.first,"unfinished","IBKR disconnected");
                stonkerLog.add("Scanner unfinished simulation "+pair.first);
            }
        }
        slots.clear();
        owned=false;
        input.frame={};
        loggedFrame=0;
        previousAlerts.clear();
        watch={};
        seenDashboard=false;
        publishAt=0;
        rec.stop("disconnect",false);
        stonkerLog.add("Scanner paused / retrying IBKR");
    }
    void stop(string why,bool connected=true){
        if(!status.active)return;
        retryAt=0;
        endComparisons(why);
        rec.tap={};
        if(owned)rec.stop(connected?"manual":why,connected);
        for(auto &p:slots)if(p.second->bot.d.exposed){
            ++status.unfinished;
            stonkerLog.add("Scanner unfinished simulation "+p.first);
        }
        slots.clear();
        owned=false;
        status.restricted.clear();
        status.trading=false;
        status.active=status.recording=status.shadow=false;
        status.vetoes.clear();
        status.pinned.clear();
        watch={};status.bands.clear();
        status.lines.clear();status.feedStates.clear();
        status.message=why;
        stonkerLog.add("Scanner "+why);
    }
    bool checkStop(int64_t wall){
        if(!status.active||!stopAt||wall<stopAt)return false;
        rec.scannerEvent("-","stop","Scheduled stop ET");
        stop("Scheduled stop ET",source.ready());
        return true;
    }
    bool needsFeed(const string &symbol) const {
        if(status.brokerSymbol==symbol)return true;
        bool skip=status.skipped(symbol);
        auto busy=[skip](const auto &slot){return slot && (slot->bot.d.exposed || (!skip && slot->bot.d.pendingBuy));};
        // Veto must never abandon a simulated exit, including recording-only trials.
        auto group=trials.find(symbol);
        if(skip && group!=trials.end())
            for(auto &t:group->second)if(t->bot.d.exposed)return true;
        auto s=comparisons.find(symbol);
        auto c=combined.find(symbol);
        return busy(slots.at(symbol)) || (s!=comparisons.end() && busy(s->second)) ||
            (c!=combined.end() && (busy(c->second.pull)||busy(c->second.squeeze)));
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
        if(!refresh)for(auto &p:slots)if(!reservation(source,p.first,&status).empty()){refresh=true;break;}
        if(refresh){
            vector<string> names;
            // Keep open simulations and their exits even when rank or browser changes.
            for(auto &p:slots)if(needsFeed(p.first) && reservation(source,p.first,&status).empty())names.push_back(p.first);
            status.pinned=names;
            watch.update(input.frame,input.filters,wall);
            status.bands=watch.bands;
            names=scanner::select(input.frame,input.filters,wall,std::move(names),reservations(source,input.frame,&status),status.bands);
            // Freeze the existing recorder on browser loss. Never admit new entries.
            if(!online)for(auto &f:rec.d.feeds)if(slots.count(f.symbol)&&!status.skipped(f.symbol)&&reservation(source,f.symbol,&status).empty()&&
                find(names.begin(),names.end(),f.symbol)==names.end())names.push_back(f.symbol);
            publishAt=now+250;
            for(auto it=slots.begin();it!=slots.end();)
                if(find(names.begin(),names.end(),it->first)==names.end()){
                    auto &s=*it->second;
                    if(s.attached)history[it->first]={s.bot.ledger.lost,s.bot.cooldownUntil};
                    auto why=reservation(source,it->first,&status);
                    if(why.empty() && status.skipped(it->first))why="Skipped";
                    if(s.bot.d.exposed){
                        ++status.unfinished;
                        rec.scannerEvent(it->first,"unfinished",why);
                        stonkerLog.add("Scanner unfinished simulation "+it->first+" / "+why);
                    }
                    rec.scannerEvent(it->first,"removed",why.empty()?"No longer selected":why);
                    dropComparison(it->first,why.empty()?"No longer selected":why);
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
                    for(auto &sym:status.vetoes)if(input.record)rec.scannerEvent(sym,"veto","on");
                    const auto &f=input.filters;
                    rec.scannerEvent("-","filters","rank="+to_string(f.rank)+" maxFeeds="+to_string(f.maxFeeds)+" min="+fmt(f.low,6)+
                        " minVolume="+fmt(f.minVolume,0)+" stopMinuteET="+to_string(f.stopMinute)+
                        " max="+fmt(f.high,6)+" float="+fmt(f.shares,0)+" dailyRVOL="+fmt(f.relative,6)+
                        " gain="+fmt(f.gain,6)+" news="+to_string(f.news)+" hodSec="+to_string(f.window)+
                        " shadow="+to_string(input.shadow)+" trade="+to_string(input.trade));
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
                    string why=reservation(source,r.symbol,&status);
                    if(status.skipped(r.symbol))why="Skipped";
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
            status.lines.clear();status.feedStates.clear();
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
                if(status.shadow || input.trade){
                    const Row *row=nullptr;
                    for(auto &r:input.frame.rows)if(r.symbol==f.symbol)row=&r;
                    bool gated=input.filters.hod;
                    string state;
                    if(bot.d.exposed)state="Holding "+to_string(bot.d.stats().qty)+" @ "+fmt(bot.d.stats().avg,4);
                    else if(status.skipped(f.symbol))state="Skipped / exits only";
                    else if(!f.issue.empty())state=f.issue;
                    else if(!online)state="Dashboard stale";
                    else if(!row||!input.filters.reject(*row).empty())state="Outside filters";
                    else if(gated&&!recent(*row,input.filters,wall))state="Waiting for HOD";
                    else {
                        if(gated)state=to_string((row->alert+1000LL*input.filters.window-wall+999)/1000)+"s left  ";
                        if(!s.attached||!bot.warm)state+="Warming up";
                        else if(!bot.d.active)state+=bot.d.status;
                        else if(source.halts.get(s.local.con).active())state+="Halted";
                        else if(!source.broker.fresh(now))state+="Broker clock stale";
                        else if(!s.local.liveBook())state+="Waiting for quotes";
                        else if(bot.ledger.lost>=cfg.v[autom::kloss])state+="Loss limit";
                        else if(bot.cooling(now))state+="Cooldown "+to_string((bot.cooldownUntil-now+999)/1000)+"s";
                        else state+=bot.d.status;
                    }
                    auto cmp=comparisons.find(f.symbol);
                    if(cmp!=comparisons.end() && cmp->second->bot.d.exposed){
                        auto &other=cmp->second->bot;
                        state="Squeeze "+to_string(other.qty)+" @ "+fmt(other.avg,4)+"  /  "+state;
                    }
                    if(!status.shadow){
                        status.lines.push_back(f.symbol+"   "+state+"   /   "+f.state());
                        continue;
                    }
                    auto &tot=status.totals[f.symbol];
                    status.feedStates.emplace_back(f.symbol,state+"   /   "+f.state());
                    line=f.symbol+"   "+to_string(tot.trades)+" trades   Net "+autom::money(tot.net)+
                        "   Last "+(tot.trades?autom::money(tot.last):"--")+"   "+state+"   /   "+f.state();
                }
                status.lines.push_back(line);
            }
        }
        if(online)logFrame();
        if(!status.shadow && !status.trading)return refresh;
        const auto brokerMs=source.broker.ms(now);
        const auto utc=brokerMs/1000;
        // One ordered barrier per worker pass, including timer-only passes.
        // Bits 0..8: primary, Squeeze and seven trial gates. Bit 9: halted. Bits 10 and 11: Combined.
        struct Step { Slot *slot; const string *symbol; unsigned gates; bool trade; };
        array<Step,10> steps{};
        size_t count=0;
        string detail;
        for(auto &[symbol,slot]:slots){
            if(!slot->attached)continue;
            auto &s=*slot;
            bool allow=false,qualified=false;
            if(!status.skipped(symbol)&&online&&source.broker.fresh(now))for(auto &r:input.frame.rows)
                if(r.symbol==symbol && input.filters.reject(r).empty()){
                    qualified=true;
                    allow=!input.filters.hod || recent(r,input.filters,wall);
                }
            bool halted=source.halts.get(s.local.con).active();
            unsigned gates=halted?512u:0u;
            if(status.shadow && allow && !halted && s.bot.ledger.lost<cfg.v[autom::kloss])gates|=1;
            if(qualified && !halted && comparisons.count(symbol) && utc<s.bot.session+19800)gates|=2;
            auto group=trials.find(symbol);
            if(group!=trials.end() && allow && !halted && utc<s.bot.session+19800){
                unsigned bit=4;
                for(auto &t:group->second){
                    if(t->bot.ledger.lost<cfg.v[autom::kloss])gates|=bit;
                    bit<<=1;
                }
            }
            auto pair=combined.find(symbol);
            if(!halted && pair!=combined.end())gates|=pair->second.gates(allow,qualified,utc);
            steps[count++]={&s,&symbol,gates,allow && !halted};
            if(input.record)detail+=" "+symbol+"="+to_string(gates);
        }
        if(count && input.record)rec.scannerStep(now,brokerMs,to_string(wall)+detail);
        for(size_t i=0;i<count;++i){
            auto &s=*steps[i].slot;
            auto &symbol=*steps[i].symbol;
            unsigned gates=steps[i].gates;
            auto &halt=source.halts.get(s.local.con);
            s.local.halts.states[s.local.con]=halt;
            if(input.trade){
                auto &entry=s.entrySlot();
                entry.local.halts.states[entry.local.con]=halt;
                entry.cycle(status.trading && steps[i].trade,now,utc);
            }
            if(!status.shadow)continue;
            int before=s.bot.d.stats().trades;
            s.cycle(gates&1,now,utc);
            s.account(status,symbol,utc,before);
            auto cmp=comparisons.find(symbol);
            if(cmp!=comparisons.end()){
                auto &other=*cmp->second;
                other.local.halts.states[other.local.con]=halt;
                other.advance(gates&2,now,utc,attempts[symbol],status);
            }
            auto group=trials.find(symbol);
            auto pair=combined.find(symbol);
            if(pair!=combined.end())pair->second.advance(gates,now,utc,source,&status);
            unsigned bit=4;
            if(group!=trials.end())for(auto &t:group->second){
                t->local.halts.states[t->local.con]=halt;
                t->cycle(gates&bit,now,utc);
                bit<<=1;
            }
        }
        return refresh;
    }
};
}
