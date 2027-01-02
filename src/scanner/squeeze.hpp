#pragma once
#include "automation/controller.hpp"

namespace scanner {
// Times are monotonic receipt milliseconds. Last reports only whole exchange seconds.
struct SqueezeTape {
    struct Print { uint64_t ms; double price, dollars, buying; };
    struct Book { uint64_t ms; double bid, ask; };
    deque<Print> tape;
    deque<Book> quotes;
    deque<pair<uint64_t,double>> highs;
    deque<uint64_t> legs;
    double low=0, top=0, peak=0, confirm=0;
    bool rising=false;
    enum Warning { Fade=1, WeakBid=2, Absorption=4, Shrinking=8, Repeated=16 };

    void quote(uint64_t now,double bid,double ask){
        if(!(bid>0 && ask>=bid))return;
        quotes.push_back({now,bid,ask});
        while(quotes.size()>1 && quotes[1].ms+1000<=now)quotes.pop_front();
    }
    void print(uint64_t now,double px,double size){
        bool bought=!quotes.empty() && now<=quotes.back().ms+500 &&
                    px>(quotes.back().bid+quotes.back().ask)*.5+1e-8;
        tape.push_back({now,px,px*size,bought?px*size:0.});
        while(tape.front().ms+30000<now)tape.pop_front();
        peak=max(peak,px);
        if(size>=100)confirm=max(confirm,px);
        if(!low)low=top=px;
        if(!rising){
            low=min(low,px);
            if(px>=low*1.02){rising=true;top=px;}
        }else{
            top=max(top,px);
            if(px<=top*.98){
                if(top>=low*1.05)legs.push_back(now);
                if(highs.empty()||top>highs.back().second)highs.emplace_back(now,top);
                rising=false;
                low=px;
            }
        }
        while(!legs.empty() && legs.front()+600000<now)legs.pop_front();
        while(!highs.empty() && highs.front().first+600000<now)highs.pop_front();
    }
    struct Signal {
        double level=0, price=0, turnover=0, gain=0;
        int warnings=0;
        bool blocked() const {return (warnings & (warnings-1))!=0;}
    };
    // A confirmation is consumed once, even if the dashboard is ineligible.
    Signal take(uint64_t now,double bid,double ask){
        double printed=confirm;
        confirm=0;
        // Both caps apply at the signal only. A rejected print stays consumed.
        if(!printed || quotes.empty() || !bid || ask<bid ||
           ask>bid*1.01+1e-8 || ask-bid>.01+1e-8 ||
           now>quotes.back().ms+500 || tape.empty() || tape.back().ms+500<now)return {};
        double px=tape.back().price;
        if(px<.90 || px>20 || px<peak*.98 || ask>px*1.01 || ask>20)return {};
        auto ago=upper_bound(tape.begin(),tape.end(),now,[](uint64_t t,const Print &p){return t<p.ms+5000;});
        if(ago==tape.begin())return {};
        --ago;
        if(now>ago->ms+7500 || px<ago->price*1.02)return {};
        double ref=0, dollars[2]={}, buys[2]={}, first[2]={};
        int count=0;
        for(auto &p:tape){
            auto age=now-p.ms;
            if(age>30000)continue;
            if(p.price*.995>px)return {};
            if(age>=1000){
                ref=max(ref,p.price);
                if(ref>bid || ref+.009999>min(printed,min(px,ask)))return {};
            }
            if(age>=4000)continue;
            int i=age>=2000;
            if(!i)++count;
            dollars[i]+=p.dollars;
            buys[i]+=p.buying;
            if(!first[i])first[i]=p.price;
        }
        if(!ref || count<10 || dollars[0]<100000)return {};
        int flags=0;
        if(dollars[1]>0){
            if(buys[0]/dollars[0]+.10<buys[1]/dollars[1])flags|=Fade;
            if(dollars[0]>=2*dollars[1] && px/first[0]-1<max(.0025,first[0]/first[1]-1))
                flags|=Absorption;
        }
        auto q=quotes.begin();
        while(q+1!=quotes.end() && (q+1)->ms+1000<=now)++q;
        double db=bid-q->bid;
        if(now<q->ms+1000 || now>q->ms+2000 || db<=0 || db<.7*(ask-q->ask)-1e-8)flags|=WeakBid;
        size_t n=highs.size();
        if(n>=3 && highs[n-1].second/highs[n-2].second<highs[n-2].second/highs[n-3].second)
            flags|=Shrinking;
        if(legs.size()>=2)flags|=Repeated;
        return {ref+.01,px,dollars[0],100*(px/ago->price-1),flags};
    }
};

struct SqueezeAttempts {
    int tries=0;
    uint64_t next=0;
    bool filled=false;
    bool ready(uint64_t now)const{return !filled && tries<3 && now>=next;}
};

inline autom::Plan squeezePlan(const SqueezeTape::Signal &signal,const autom::Config &cfg,double tick){
    using namespace autom;
    Plan p;
    if(!signal.level || signal.blocked() || !(tick>0))return p;
    auto down=[&](double x){double step=max(tick,x>=1?.01:.0001);return floor(x/step+1e-8)*step;};
    p.trigger=signal.level;
    p.stop=p.low=down(signal.price*.97);
    p.limit=down(signal.price*1.01);
    if(p.stop<=0 || p.limit<=p.stop)return p;
    auto &v=cfg.v;
    p.budget=min(v[krisk],v[kloss]);
    p.exitAllowance=cfg.offset(kslip,p.stop);
    double risk=p.limit-p.stop+p.exitAllowance;
    p.byRisk=max(0.,floor(min(p.budget/(risk+2*v[kfeeCents]/100),(p.budget-2*v[kfeeMin])/risk)+1e-9));
    p.byValue=floor(v[kvalue]/p.limit);
    p.qty=int(min({p.byRisk,p.byValue,v[kshares]}));
    p.perShare=risk+cfg.costsPerShare(p.qty,p.qty);
    if(p.qty)p.reason.clear();
    return p;
}
}
