#include "scanner.hpp"
#include <cassert>
#include <iostream>
using namespace scan;
int main(int argc,char** argv){
    auto nop=[](auto){};
    auto u=assets(R"([{"symbol":"JUNS","name":"Jupiter \u00e2","exchange":"NASDAQ","status":"active"},{"symbol":"ZZ","exchange":"OTC","status":"active"},{"symbol":"YY","exchange":"NYSE","status":"inactive"}])");
    assert(u==set<string>{"JUNS"});
    assert(watch("juns, MI; SVRE").size()==3);
    Options o{"2026-10-05","2026-10-05","08:10","08:50","ABC",.5,20,15,8,10000,0,60,3,30};
    I t=midnight(o.first)+hm(o.from);
    Detector det;double move=0;
    assert(!det.add(o,0,1,5000,1,move));
    assert(!det.add(o,60*NS+1,1.2,5000,1,move));
    assert(det.add(o,61*NS,1.4,5000,1,move));
    int trades=0;
    Api api{[&](string path)->Reply{
        if(path.find("/trades?")!=string::npos){
            ++trades;
            return {200,R"({"trades":{"ABC":[{"t":"2026-10-05T12:10:59Z","p":1,"s":6000},{"t":"2026-10-05T12:11:00.123456789Z","p":1.16,"s":4000},{"t":"2026-10-05T12:11:30Z","p":1.8,"s":9000}]},"next_page_token":null})"};
        }
        if(path.find("timeframe=1Day")!=string::npos)
            return {200,R"({"bars":{"ABC":[{"t":"2026-10-02T04:00:00Z","l":1,"h":1.2,"c":1,"v":9000}]}})"};
        if(path.find("2026-10-02")!=string::npos)
            return {200,R"({"bars":{"ABC":[{"t":"2026-10-02T12:10:00Z","l":1,"h":1.2,"c":1,"v":5000}]}})"};
        if(path.find("page_token=")!=string::npos)
            return {200,R"({"bars":{"ABC":[{"t":"2026-10-05T12:11:00Z","l":1.16,"h":1.8,"c":1.8,"v":13000}]}})"};
        return {200,R"({"bars":{"ABC":[{"t":"2026-10-05T12:10:00Z","l":1,"h":1.01,"c":1,"v":6000}]},"next_page_token":"more"})"};
    },nop,nop};
    fs::path tmp=fs::temp_directory_path()/("scanner-test-"+to_string(chrono::steady_clock::now().time_since_epoch().count()));
    Store store{api,tmp};vector<Hit> hits;
    auto test=[&](){search(store,o,{"ABC"},nop,[&](Hit h){hits.push_back(h);});};
    test();assert(hits.size()==1 && hits[0].ns==(t+60)*NS+123456789);
    assert(hits[0].job.from=="08:08" && hits[0].job.to=="08:42" && hits[0].price==1.16);
    test();assert(trades==2 && store.reused==2);
    o.rvol=2;test();assert(hits.size()==3 && hits.back().rvol==2);
    o.gap=100;test();assert(hits.size()==3 && trades==3);
    istringstream table("symbol,date,alert_et,alert_utc_ns,price,gain_pct,move_pct,volume,rvol,from_et,until_et\nABC,2026-10-05,08:11:00.123,1791202260123456789,1.16,16,16,10000,,08:08,08:42\n");
    auto restored=readTable(table);
    assert(restored.size()==1 && restored[0].ns==hits[0].ns && restored[0].id()==hits[0].id());
    o.toOpen=true;o.gap=15;o.validate();test();
    assert(hits.size()==4 && hits.back().job.from=="08:08" && hits.back().job.to=="09:30");
    auto& old=restored.front();
    old.job.to=recordingEnd(old.job,old.ns,true,30);
    assert(old.id()==hits.back().id() && old.id()!=hits.front().id());
    for(string date:{"2026-10-05","2026-12-18"}){
        Job j{"ABC",date,"04:00","09:30"};
        auto open=(j.zero()+hm("09:30"))*NS;
        assert(recordingEnd(j,(j.zero()+hm("04:00"))*NS,true,30)=="09:30");
        assert(recordingEnd(j,open-1,true,30)=="09:30");
        assert(recordingEnd(j,open-1,false,30)=="10:00");
        bool rejected=false;
        try{recordingEnd(j,open,true,30);}catch(const runtime_error&){rejected=true;}
        assert(rejected);
    }
    o.until="09:31";bool rejected=false;
    try{o.validate();}catch(const runtime_error&){rejected=true;}
    assert(rejected);
    o.until="08:50";o.toOpen=false;o.gap=100;
    istringstream csv("symbol,date,float_shares\nabc,2026-10-05,9999999\n");
    auto floats=readFloats(csv);
    assert(!passesFloat(0)&&!passesFloat(10000000)&&passesFloat(9999999));
    o.gap=15;o.strictFloat=true;o.cumulative=true;o.from="04:00";o.rvol=2;
    hits.clear();test();assert(hits.empty());
    auto strict=[&](){search(store,o,{"ABC"},nop,[&](Hit h){hits.push_back(h);},floats);};
    strict();assert(hits.size()==1 && hits.back().floatShares==9999999 && hits.back().rvol==2);
    // Prior 5,000 shares, plus today's completed 6,000 and 4,000 observed so far.
    // The later 9,000 shares in the same minute must not cause an early hit.
    o.rvol=3;strict();assert(hits.size()==2 && hits.back().ns==(t+90)*NS);
    floats.begin()->second=10000000;strict();assert(hits.size()==2);
    istringstream dated("symbol,date,alert_et,alert_utc_ns,price,gain_pct,move_pct,volume,rvol,from_et,until_et,float_shares\nABC,2026-10-05,08:11:00.123,1791202260123456789,1.16,16,16,10000,2,08:08,08:42,9999999\n");
    assert(readTable(dated).at(0).floatShares==9999999);
    fs::remove_all(tmp);cout<<"Scanner checks passed\n";
    // Optional local raw fixtures: run the candidate sieve and rolling detector on recorded SIP trades.
    for(int i=1;i<argc;i++){
        fs::path folder=argv[i];string name=folder.filename().string();
        Job j{name.substr(0,name.find('-')),name.substr(name.size()-10),"04:00","09:30"};
        auto start=j.zero();o.gap=o.rvol=0;
        ifstream bars(folder/"minutes.tsv"),ticks(folder/"trades.tsv");
        string line;getline(bars,line);vector<Candle> series;
        while(getline(bars,line)){
            istringstream ss(line);I when;double open;Candle b;
            ss>>when>>open>>b.high>>b.low>>b.close>>b.vol;
            b.t=when/NS;if(b.t>=start+14400)series.push_back(b);
        }
        auto spans=windows(o,series,0);
        getline(ticks,line);Detector stream;
        while(getline(ticks,line)){
            istringstream ss(line);I ns;double price,sz;ss>>ns>>price>>sz;
            if(line.back()!='1'||ns/NS<start+14400)continue;
            if(stream.add(o,ns,price,sz,0,move)){
                bool found=false;
                for(auto [a,b]:spans)found|=ns/NS>=a&&ns/NS<b;
                assert(found);
                cout<<j.sym<<" "<<j.clock(ns/NS)<<" "<<price<<" "<<move<<"% "<<stream.volume<<" shares\n";
                break;
            }
        }
    }
}
