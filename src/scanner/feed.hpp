#pragma once
#include <algorithm>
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
    int64_t alert=0; // UTC milliseconds when a new HOD row was observed
};
struct Filters {
    int rank=5, window=60;
    double low=2, high=20, shares=10000000, relative=5, gain=10;
    bool news=false, hod=true;
    bool valid() const {
        return window>=0 && window<=3600 && rank>=1 && rank<=10 && low>0 && high>=low && high<=100000 &&
            shares>0 && shares<=1e12 && relative>=0 && relative<=1e9 && gain>=0 && gain<=1e9;
    }
    std::string reject(const Row &r) const {
        if (r.rank>rank) return "Rank";
        if (r.price<low || r.price>high) return "Price";
        if (r.shares<=0) return "Float unknown";
        if (r.shares>shares) return "Float";
        if (r.relative<0) return "RVOL unknown";
        if (r.relative<relative) return "RVOL";
        if (r.gain<gain) return "Gain";
        if (news && !r.news) return "No news flag";
        return "";
    }
};
struct Frame {
    int64_t stamp=0;
    std::vector<Row> rows;
    bool fresh(int64_t now) const {return stamp>0 && stamp<=now+500 && now-stamp<=4000;}
};
inline Frame parse(std::string packet,int64_t now) {
    if(packet.size()>4096 || packet.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.- +e")!=std::string::npos) return {};
    std::istringstream input(packet);
    Frame f;
    std::string tag;
    int count;
    if(!(input>>tag>>f.stamp>>count) || tag!="S1" || !f.fresh(now) || count<1 || count>10) return {};
    for(int i=1;i<=count;++i) {
        Row r;
        r.rank=i;
        if(!(input>>r.symbol>>r.price>>r.shares>>r.relative>>r.gain>>r.news>>r.alert) ||
            r.symbol.size()>12 || r.symbol.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.")!=std::string::npos ||
            r.symbol.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos ||
            !(r.price>0 && r.price<=1e8 && r.shares>=-1 && r.shares<=1e14 &&
              r.relative>=-1 && r.relative<=1e12 && r.gain>=-100 && r.gain<=1e10) ||
            r.news<0 || r.news>1 || r.alert<0 || r.alert>f.stamp) return {};
        for(auto &prev:f.rows) if(prev.symbol==r.symbol || prev.gain<r.gain) return {};
        f.rows.push_back(r);
    }
    if(input>>tag) return {};
    return f;
}
}
