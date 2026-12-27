#include "recorder.hpp"
#include <cassert>
#include <iostream>
template<class F> void fails(F fn){
    bool caught=false;
    try{fn();}catch(const runtime_error&){caught=true;}
    assert(caught);
}
int main(int argc,char** argv){
    if(argc!=2 || fs::exists(argv[1]))return 2;
    Job j{"ABC","2026-10-05","08:10","08:50"};
    assert(j.zero()+hm(j.from)==1791202200);
    assert(midnight("2026-11-18")+hm("04:30")==1794994200);
    assert(timestamp("2026-10-05T12:10:00.123456789Z")==1791202200123456789LL);
    fails([]{day("2026-02-29");});
    fails([]{hm("10:70");});
    fails([]{Parser{"[{}, "}.parse();});
    fails([]{Job{"../BAD","2026-10-05","08:10","08:50"}.validate();});
    auto nop=[](auto){};
    int step=0;
    Api a{[&](string url)->Reply{
        assert(url.find("feed=sip&asof=-&limit=10000")!=string::npos);
        switch(++step){
        case 1:return {429,"",1};
        case 2:return {503,""};
        case 3:
            assert(url.find("adjustment=raw")!=string::npos);
            return {200,R"({"bars":{"ABC":[{"t":"2026-10-02T15:10:00Z","o":2,"h":2,"l":2,"c":2,"v":1000,"vw":2},{"t":"2026-10-05T12:10:00Z","o":2,"h":2.3,"l":2,"c":2.2,"v":15000,"vw":2.1}]},"next_page_token":null})"};
        case 4:
            assert(url.find("/trades?")!=string::npos);
            return {200,R"({"trades":{"ABC":[{"t":"2026-10-05T12:09:12Z","p":2,"s":50,"c":["T"]},{"t":"2026-10-05T12:10:00.123456789Z","p":2,"s":50,"c":["T"]}]},"next_page_token":"x+/="})"};
        case 5:
            assert(url.find("page_token=x%2B%2F%3D")!=string::npos);
            return {200,R"({"trades":{"ABC":[{"t":"2026-10-05T12:10:01Z","p":2,"s":100,"c":["Z"]}]},"next_page_token":null})"};
        case 6:
            assert(url.find("/quotes?")!=string::npos);
            return {200,R"({"quotes":{"ABC":[{"t":"2026-10-05T12:10:00.01Z","bp":2.01,"ap":2,"bs":100,"as":100},{"t":"2026-10-05T12:10:00.02Z","bp":2,"ap":2.01,"bs":500,"as":600}]},"next_page_token":null})"};
        default:throw runtime_error("extra call");
        }
    },nop,nop};
    fs::path out=argv[1];
    assert(record(a,j,out,true,[](string s){cout<<s<<endl;}));
    assert(a.limited==1 && a.retries==2 && step==6);
    ifstream t(out/"trades.tsv");string raw((istreambuf_iterator<char>(t)),{});
    assert(raw.find("1791202200123456789")!=string::npos);
    Api b{[](string){return Reply{403,"sensitive"};},nop,nop};
    fails([&]{b.request("");});assert(b.calls==1);
    Api c{[](string){return Reply{200,R"({"bars":{},"next_page_token":"again"})"};},nop,nop};
    fails([&]{c.pages("ABC","bars",1,2,[](auto&,I){});});
    Api empty{[](string){return Reply{200,R"({"bars":{},"trades":null,"quotes":{}})"};},nop,nop};
    assert(!record(empty,j,out/"empty",false,nop));
    assert(!fs::exists(out/"empty"/"replay"/"session.txt"));
    cout<<"Offline checks passed"<<endl;
}
