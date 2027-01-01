#pragma once
#include <algorithm>
#include <deque>
#include <map>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>
namespace scanner {
// Receive only typed market observations. There is no command channel.
struct Row {
    std::string symbol;
    int rank=0;
    double price=0, shares=0, relative=0, gain=0;
    int news=0;
    double volume=-1;
    int64_t alert=0; // UTC milliseconds when a new HOD row was observed
};
struct Alert : Row {
    int secondsET=0, kind=0; // initial history, timely arrival, late arrival
    std::string strategy;
};
struct Filters {
    int rank=5, window=60, maxFeeds=4;
    double low=2, high=20, shares=10000000, relative=5, gain=10;
    bool news=false, hod=true;
    double minVolume=0;
    int stopMinute=-1;
    static int parseStop(const std::string &s){
        if(s.empty())return -1;
        auto pos=s.find(':');
        if((pos!=1&&pos!=2)||s.size()!=pos+3||s.find_first_not_of("0123456789")!=pos||
           s.find_first_not_of("0123456789",pos+1)!=std::string::npos)return -2;
        int h=std::stoi(s.substr(0,pos)),m=std::stoi(s.substr(pos+1));
        return h<24 && m<60 ? h*60+m : -2;
    }
    bool valid() const {
        return stopMinute>=-1 && stopMinute<1440 && minVolume>=0 && minVolume<=1e14 && maxFeeds>=1 && maxFeeds<=10 && window>=0 && window<=3600 && rank>=1 && rank<=10 && low>0 && high>=low && high<=100000 &&
            shares>0 && shares<=1e12 && relative>=0 && relative<=1e9 && gain>=0 && gain<=1e9;
    }
    std::string reject(const Row &r) const {
        if (!r.rank) return "Not ranked";
        if (r.rank>rank) return "Rank";
        if (r.price<low || r.price>high) return "Price";
        if (r.shares<=0) return "Float unknown";
        if (r.shares>shares) return "Float";
        if (minVolume>0 && r.volume<0) return "Volume unknown";
        if (minVolume>0 && r.volume<minVolume) return "Volume";
        if (r.relative<0) return "RVOL unknown";
        if (r.relative<relative) return "RVOL";
        if (r.gain<gain) return "Gain";
        if (news && !r.news) return "No news flag";
        return "";
    }
    // Supply the actual threshold rather than a bare column name.
    std::string explain(const Row &r) const {
        auto number=[](double x){
            std::ostringstream out;
            out.precision(9);
            out<<x;
            return out.str();
        };
        auto reason=reject(r);
        if(reason=="Rank")return "Rank "+std::to_string(r.rank)+" > "+std::to_string(rank);
        if(reason=="Price")return "Price $"+number(r.price)+(r.price<low?" < $"+number(low):" > $"+number(high));
        if(reason=="Float")return "Float "+number(r.shares/1e6)+"M > "+number(shares/1e6)+"M";
        if(reason=="Volume")return "Vol "+number(r.volume/1e6)+"M < "+number(minVolume/1e6)+"M";
        if(reason=="RVOL")return "Daily RVOL "+number(r.relative)+" < "+number(relative);
        if(reason=="Gain")return "Gain "+number(r.gain)+"% < "+number(gain)+"%";
        return reason;
    }

};
struct Frame {
    int64_t stamp=0;
    std::vector<Row> rows;
    std::vector<Alert> alerts;
    bool hasAlerts=false, hasVolume=false;
    bool fresh(int64_t now) const {return stamp>0 && stamp<=now+500 && now-stamp<=4000;}
};
inline Frame parse(std::string packet,int64_t now) {
    if(packet.size()>4096 || packet.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.- +e")!=std::string::npos) return {};
    std::istringstream input(packet);
    Frame f;
    std::string tag;
    int count;
    if(!(input>>tag>>f.stamp>>count) || (tag!="S1" && tag!="S2" && tag!="S3") || !f.fresh(now) || count<1 || count>10) return {};
    f.hasVolume=tag=="S3";
    for(int i=1;i<=count;++i) {
        Row r;
        r.rank=i;
        if(!(input>>r.symbol>>r.price>>r.shares>>r.relative>>r.gain>>r.news>>r.alert) ||
            r.symbol.size()>12 || r.symbol.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.")!=std::string::npos ||
            r.symbol.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos ||
            !(r.price>0 && r.price<=1e8 && r.shares>=-1 && r.shares<=1e14 &&
              r.relative>=-1 && r.relative<=1e12 && r.gain>=-100 && r.gain<=1e10) ||
            r.news<0 || r.news>1 || r.alert<0 || r.alert>f.stamp) return {};
        if(f.hasVolume && (!(input>>r.volume)||r.volume< -1||r.volume>1e14))return {};
        for(auto &prev:f.rows) if(prev.symbol==r.symbol || prev.gain<r.gain) return {};
        f.rows.push_back(r);
    }
    if(tag=="S2"||f.hasVolume){
        f.hasAlerts=true;
        int n=0;
        if(!(input>>n)||n<0||n>12)return {};
        for(int i=0;i<n;++i){
            Alert a;
            std::string hex;
            if(!(input>>a.symbol>>a.price>>a.shares>>a.relative>>a.gain>>a.news>>a.rank
                >>a.secondsET>>a.kind>>a.alert>>hex))return {};
            if(f.hasVolume && (!(input>>a.volume)||a.volume< -1||a.volume>1e14))return {};
            if(a.symbol.size()>12 || a.symbol.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.")!=std::string::npos ||
               a.rank<0 || a.rank>10000 || a.kind<0 || a.kind>2 || a.secondsET<0 || a.secondsET>=86400 ||
               a.price<=0 || a.price>1e8 || a.shares< -1 || a.shares>1e14 || a.relative< -1 || a.relative>1e12 ||
               a.gain< -101 || a.gain>1e10 || a.news<0 || a.news>1 || a.alert<0 || a.alert>f.stamp ||
               hex.size()>96 || hex.size()%2)return {};
            const std::string digits="0123456789ABCDEF";
            for(size_t j=0;j<hex.size();j+=2){
                auto hi=digits.find(hex[j]),lo=digits.find(hex[j+1]);
                if(hi>=16 || lo>=16)return {};
                int c=int(hi*16+lo);
                if(c<32||c>126)return {};
                a.strategy+=char(c);
            }
            f.alerts.push_back(a);
        }
    }
    if(input>>tag) return {};
    return f;
}

// A disabled HOD entry gate leaves one minute of selection priority.
inline bool recent(const Row &r,const Filters &rules,int64_t now){
    return r.alert>0 && r.alert<=now && now-r.alert<=1000LL*(rules.window?rules.window:60);
}
// Only the dashboard is needed while a symbol waits for a full IBKR slot.
struct LightWatch {
    using Bands=std::map<std::string,int>;
    using Samples=std::deque<std::pair<int64_t,double>>;
    std::map<std::string,Samples> history;
    int64_t stamp=0;
    Bands bands;
    void update(const Frame &frame,const Filters &rules,int64_t now){
        if(!frame.fresh(now)){*this={};return;}
        if(frame.stamp==stamp)return;
        if(frame.stamp<stamp || frame.stamp-stamp>4000)history.clear();
        stamp=frame.stamp;
        bands.clear();
        for(const auto &r:frame.rows){
            if(!rules.reject(r).empty() || r.volume<0)continue;
            auto &q=history[r.symbol];
            if(!q.empty() && r.volume<q.back().second)q.clear();
            q.emplace_back(stamp,r.volume);
            while(q.size()>1 && q[1].first<=stamp-30000)q.pop_front();
            int64_t age=stamp-q.front().first;
            double dollars=age>=30000 && age<=34000 ? (r.volume-q.front().second)*r.price : 0;
            bands[r.symbol]=dollars>=500000?2:dollars>=100000?1:0;
        }
        for(auto it=history.begin();it!=history.end();)
            if(!bands.count(it->first))it=history.erase(it);else ++it;
    }
};
inline std::vector<std::string> select(const Frame &frame,const Filters &rules,int64_t now,
                                       std::vector<std::string> pinned={},const std::vector<std::string> &reserved={},
                                       const LightWatch::Bands &bands={}){
    if(!frame.fresh(now))return pinned;
    std::vector<const Row*> eligible;
    for(const auto &r:frame.rows)
        if(std::find(reserved.begin(),reserved.end(),r.symbol)==reserved.end() && rules.reject(r).empty())eligible.push_back(&r);
    std::stable_sort(eligible.begin(),eligible.end(),[&](auto a,auto b){
        auto priority=[&](auto r){return recent(*r,rules,now)?r->alert:int64_t(0);};
        if(priority(a) || priority(b))return priority(a)>priority(b);
        auto band=[&](auto r){auto i=bands.find(r->symbol);return i==bands.end()?0:i->second;};
        return band(a)>band(b);
    });
    for(auto r:eligible){
        if(pinned.size()>=size_t(rules.maxFeeds))break;
        if(std::find(pinned.begin(),pinned.end(),r->symbol)==pinned.end())pinned.push_back(r->symbol);
    }
    return pinned;
}
}
