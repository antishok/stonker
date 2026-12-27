#pragma once
#include "recorder.hpp"
#include <deque>
#include <optional>

namespace scan {
struct Options {
    string first,last,from,until,tickers;
    double lo,hi,gap,move,volume,rvol;
    int seconds,before,after;
    bool toOpen=false,cumulative=false,strictFloat=false;
    void validate() const {
        Job{"ABC",last,from,until}.validate();
        check(!toOpen || hm(until)<=hm("09:30"),"Set Until ET to 09:30 or earlier, or uncheck Record until 09:30 ET.");
        if(toOpen)Job{"ABC",last,from,"09:30"}.validate();
        check(day(first)<=day(last),"Check date range");
        check(lo>0 && hi>=lo && gap>=0 && move>0 && volume>=0 && rvol>=0,
              "Check prices, minimum gain, volume, RVOL and positive momentum");
        check(seconds>=1 && seconds<=600 && before>=0 && before<=180 && after>0 && after<=480,
              "Momentum period 1-600 seconds, context 0-180 minutes, after 1-480 minutes");
    }
};
inline string recordingEnd(const Job& job,I ns,bool toOpen,int after){
    I sec=ns/NS-job.zero();
    if(toOpen){
        check(sec<hm("09:30"),"This scan includes alerts at or after 09:30 ET. Uncheck Record until 09:30 ET.");
        return "09:30";
    }
    check(after>=1 && after<=480,"Post min must be 1 to 480.");
    string end=stamp(min<I>(72000,(sec/60+1+after)*60),"%H:%M");
    return job.zero()+hm(end)>time(nullptr)-900?job.to:end;
}
struct Hit {
    Job job;
    I ns;
    double price,gain,move,volume,rvol;
    I floatShares=0;
    string alert()const{
        return job.clock(ns/NS)+"."+to_string(1000+ns%NS/1000000).substr(1);
    }
    string id()const{
        return job.sym+"-"+job.date+"-"+job.from.substr(0,2)+job.from.substr(3)+"-"+job.to.substr(0,2)+job.to.substr(3);
    }
};
inline bool validTicker(string s){
    return !s.empty() && s.size()<=10 && s[0]>='A' && s[0]<='Z' &&
        s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.")==string::npos;
}
inline set<string> watch(string text){
    for(auto& c:text)c=c==','||c==';'?' ':char(toupper((unsigned char)c));
    set<string> symbols;
    istringstream in(text);string s;
    while(in>>s){check(validTicker(s),"Invalid symbol in watchlist");symbols.insert(s);}
    check(text.empty()||!symbols.empty(),"Check watchlist");return symbols;
}
inline set<string> assets(const string& json){
    set<string> out;
    Parser parser{json};check(parser.eat('['),"Bad assets response");
    if(!parser.eat(']')){
        do{
            auto x=parser.parse(1);
            string name=x.at("symbol").val;
            if(x.at("exchange").val!="OTC" && x.at("status").val=="active" && validTicker(name))out.insert(name);
        }while(parser.eat(','));
        check(parser.eat(']'));
    }
    check(!out.empty(),"No exchange-listed symbols from paper account");
    return out;
}
struct Candle { I t;double high,low,close,vol; };
using Bars=map<string,vector<Candle>>;
inline string batchName(const string& url){
    uint64_t hash=14695981039346656037ULL;
    for(unsigned char x:url)hash=(hash^x)*1099511628211ULL;
    return to_string(hash)+".bars";
}
// Cache only fully paginated historical bars. Validate the entire query on reuse.
struct Store {
    Api& api;
    fs::path root;
    int reused=0;
    Bars batch(string symbols,I start,I end,bool daily){
        string url="/v2/stocks/bars?symbols="+symbols+"&timeframe="+(daily?"1Day":"1Min")+
            "&feed=sip&adjustment=raw&asof=-&sort=asc&limit=10000&start="+encode(stamp(start))+"&end="+encode(stamp(end-1));
        auto path=root/batchName(url);
        Bars bars;
        ifstream file(path,ios::binary);
        string line,name;Candle b{};
        if(getline(file,line)&&line==url){
            while(file>>name){
                if(name=="END"){++reused;return bars;}
                if(!(file>>b.t>>b.high>>b.low>>b.close>>b.vol))break;
                bars[name].push_back(b);
            }
        }
        file.close();bars.clear();
        set<string> tokens;string token;
        auto requested=watch(symbols);
        do{
            auto body=api.request(url+(token.empty()?"":"&page_token="+encode(token)));
            auto page=Parser{body}.parse();
            const auto& data=page.at("bars");
            check(data.type=='{'||data.type=='n');
            for(auto& [symbol,items]:data.obj){
                check(requested.count(symbol) && (items.type=='['||items.type=='n'),"Unexpected symbol or bar array");
                auto& rows=bars[symbol];
                for(auto& r:items.list){
                    I t=timestamp(r.at("t").val)/NS;
                    check(t>=start && t<end && (rows.empty()||t>rows.back().t),"Out-of-order bars");
                    Candle bar{t,r.num("h"),r.num("l"),r.num("c"),r.num("v")};
                    if(bar.low>0 && bar.high>=bar.low && bar.close>0)rows.push_back(bar);
                }
            }
            token.clear();
            if(page.obj.count("next_page_token") && page.at("next_page_token").type!='n'){
                auto& v=page.at("next_page_token");token=v.val;
                check(v.type=='"' && token.size()<4096 && tokens.insert(token).second && tokens.size()<1000,"Bad page token");
            }
        }while(!token.empty());
        auto tmp=path;tmp+=".tmp";
        auto f=output(tmp);f<<url<<'\n';
        for(auto& [s,v]:bars)for(auto& x:v)
            f<<s<<' '<<x.t<<' '<<x.high<<' '<<x.low<<' '<<x.close<<' '<<x.vol<<'\n';
        f<<"END\n";f.close();
        fs::rename(tmp,path);
        return bars;
    }
    Bars fetch(const set<string>& syms,I start,I end,bool daily,Log info){
        Bars result;
        vector<string> all(syms.begin(),syms.end());
        for(size_t i=0;i<all.size();i+=100){
            api.pause(0);
            string group;
            for(size_t j=i;j<min(i+100,all.size());++j){
                if(j>i)group+=',';
                group+=all[j];
            }
            info(string(daily?"Prior daily closes  ":"Minute bars  ")+to_string(i+1)+" / "+to_string(all.size()));
            auto part=batch(group,start,end,daily);
            result.merge(part);
        }
        return result;
    }
};
// Use minute extremes only to rule out impossible windows. Actual detection runs on
// ordered trades, including size, without seeing a later price in the same minute.
using Span=pair<I,I>;
inline vector<Span> windows(const Options& o,const vector<Candle>& bars,double close){
    vector<Span> result;
    for(size_t i=0;i<bars.size();++i){
        auto& b=bars[i];double low=b.low,vol=0;
        for(int j=int(i);j>=0 && bars[j].t+60>b.t-o.seconds;--j){
            low=min(low,bars[j].low);vol+=bars[j].vol;
        }
        if(vol<o.volume || b.high<o.lo || b.low>o.hi || b.high<close*(1+o.gap/100.) ||
           b.high+1e-8<low*(1+o.move/100.))continue;
        I start=max(bars.front().t,b.t-o.seconds);
        if(!result.empty() && start<=result.back().second)result.back().second=b.t+60;
        else result.emplace_back(start,b.t+60);
    }
    return result;
}
struct Detector{
    deque<pair<I,double>> lows,sizes;
    double volume=0;
    bool add(const Options& o,I ns,double p,double v,double close,double& move){
        I cutoff=ns-o.seconds*NS;
        while(!sizes.empty()&&sizes.front().first<cutoff){volume-=sizes.front().second;sizes.pop_front();}
        while(!lows.empty()&&lows.front().first<cutoff)lows.pop_front();
        while(!lows.empty()&&lows.back().second>=p)lows.pop_back();
        lows.emplace_back(ns,p);sizes.emplace_back(ns,v);volume+=v;
        move=100*(p/lows.front().second-1);
        return p>=o.lo && p<=o.hi && volume>=o.volume && move+1e-8>=o.move &&
               (!o.gap || (close>0 && 100*(p/close-1)+1e-8>=o.gap));
    }
};
using Floats=map<pair<string,string>,I>;
inline Floats readFloats(istream& in){
    Floats out;string line;int n=0;
    while(getline(in,line)){
        ++n;if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(n==1 && line.rfind("\xef\xbb\xbf",0)==0)line.erase(0,3);
        if(line.empty() || (n==1 && line=="symbol,date,float_shares"))continue;
        istringstream row(line);string sym,dt,v;
        getline(row,sym,',');getline(row,dt,',');getline(row,v);
        for(char& c:sym)c=toupper((unsigned char)c);
        check(validTicker(sym)&&!v.empty()&&v.size()<=15&&v.find_first_not_of("0123456789")==string::npos,
              "Invalid floats.csv line "+to_string(n));
        day(dt);
        check(stoll(v)>0 && out.emplace(make_pair(sym,dt),stoll(v)).second,"Zero or duplicate float on line "+to_string(n));
    }
    return out;
}
inline bool passesFloat(I shares){return shares>0 && shares<10000000;}
struct Found{};
inline optional<Hit> detect(Store& store,const Options& o,Job job,const vector<Span>& spans,
                            const vector<Candle>& prior,const vector<Candle>& today){
    I zero=job.zero();
    double close=prior.empty()?0:prior.back().close;
    map<int,double> history;
    if(o.rvol){
        if(prior.empty())return {};
        for(int i=int(prior.size())-1;i>=max(0,int(prior.size())-5);--i){
            I past=midnight(stamp(prior[i].t,"%Y-%m-%d"));
            auto b=store.batch(job.sym,past+(o.cumulative?14400:hm(o.from)),past+hm(o.until),false);
            for(auto& x:b[job.sym])history[int(x.t-past)]+=x.vol/min(size_t(5),prior.size());
        }
    }
    // Index the volume completed before each minute. Only observed ticks count in the live minute.
    bool cumulative=o.cumulative && o.rvol>0;
    vector<double> baseline,completed;
    if(cumulative){
        baseline.resize(1441);completed.resize(1441);
        for(auto [t,x]:history)baseline.at(t/60+1)+=x;
        auto collect=[&](const vector<Candle>& list){
            for(auto& x:list)completed.at((x.t-zero)/60+1)+=x.vol;
        };
        if(hm(o.from)>14400){
            auto early=store.batch(job.sym,zero+14400,zero+hm(o.from),false);
            collect(early[job.sym]);
        }
        collect(today);
        for(int i=1;i<=1440;++i){baseline[i]+=baseline[i-1];completed[i]+=completed[i-1];}
    }
    optional<Hit> hit;
    for(auto span:spans){
        I lo=span.first,hi=span.second;
        Detector det;I minute=-1;double partial=0;
        try{
            store.api.pages(job.sym,"trades",cumulative?lo-lo%60:lo,hi,[&](const Json& r,I ns){
                double p=r.num("p"),v=r.num("s"),move=0;
                if(!p||!v||!eligible(conditions(r)))return;
                if(cumulative){
                    I k=(ns/NS-zero)/60;
                    if(k!=minute){minute=k;partial=0;}
                    partial+=v;
                }
                if(ns/NS<lo || !det.add(o,ns,p,v,close,move))return;
                I sec=ns/NS-zero;
                double relative=-1;
                if(cumulative){
                    double avg=baseline.at(minute)+(baseline.at(minute+1)-baseline.at(minute))*(ns%(60*NS))/(60.*NS);
                    if(avg<=0)return;
                    relative=(completed.at(minute)+partial)/avg;
                    if(relative<o.rvol)return;
                }else if(o.rvol){
                    // Mean volume of matching minute buckets across preceding sessions.
                    double avg=0;
                    for(auto [t,x]:history)if(t<=sec && t+60>sec-o.seconds)
                        avg+=x*max<I>(0,min<I>(t+60,sec)-max<I>(t,sec-o.seconds))/60.;
                    if(avg<=0 || det.volume/avg<o.rvol)return;
                    relative=det.volume/avg;
                }
                job.from=stamp(max<I>(14400,sec/60*60-o.before*60),"%H:%M");
                job.to=recordingEnd(job,ns,o.toOpen,o.after);
                hit=Hit{job,ns,p,close?100*(p/close-1):-999,move,det.volume,relative};
                throw Found{};
            });
        }catch(Found&){return hit;}
    }
    return {};
}
inline void search(Store& store,const Options& o,const set<string>& symbols,Log log,function<void(Hit)> add,const Floats& floats={}){
    o.validate();fs::create_directories(store.root);
    for(I date=day(o.first);date<=day(o.last);date+=86400){
        auto dow=calendar(date).tm_wday;if(!dow||dow==6)continue;
        string dt=stamp(date,"%Y-%m-%d");
        I z=midnight(dt);
        auto info=[&](string s){store.api.progress(dt+"  /  "+s);};
        auto data=store.fetch(symbols,z+hm(o.from),z+hm(o.until),false,info);
        set<string> candidates;
        for(auto& [s,b]:data)if(!windows(o,b,0).empty())candidates.insert(s);
        if(o.strictFloat){
            int unknown=0,large=0;
            for(auto it=candidates.begin();it!=candidates.end();){
                auto f=floats.find({*it,dt});
                if(f==floats.end())++unknown;
                else if(!passesFloat(f->second))++large;
                else{++it;continue;}
                it=candidates.erase(it);
            }
            log(dt+" / float exclusions: "+to_string(unknown)+" unknown, "+to_string(large)+" at or above 10M");
        }
        auto prior=store.fetch(candidates,midnight(stamp(date-14*86400,"%Y-%m-%d")),z,true,info);
        log(dt+"  /  "+to_string(data.size())+" symbols with bars, "+to_string(candidates.size())+" to verify");
        int hits=0,missing=0;
        for(auto& s:candidates){
            store.api.pause(0);
            auto& prev=prior[s];
            if(prev.empty()){++missing;if(o.gap||o.rvol)continue;}
            auto spans=windows(o,data[s],prev.empty()?0:prev.back().close);
            if(spans.empty())continue;
            auto hit=detect(store,o,Job{s,dt,o.from,o.until},spans,prev,data[s]);
            if(hit){
                auto f=floats.find({s,dt});if(f!=floats.end())hit->floatShares=f->second;
                add(*hit);++hits;
            }
        }
        log(dt+"  /  "+to_string(hits)+" alerts, "+to_string(missing)+" missing prior close");
    }
}
}

namespace scan {
// Reopen only rows produced by this recorder. Never interpret a CSV field as a path.
inline vector<Hit> readTable(istream& in){
    string line;
    check(bool(getline(in,line)) && line.find("symbol,date,alert_et,alert_utc_ns,")==0,"Invalid alerts header");
    vector<Hit> rows;set<pair<string,string>> seen;
    while(getline(in,line)){
        if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.empty())continue;
        istringstream row(line);vector<string> a;
        for(string col;getline(row,col,',');)a.push_back(col);
        check(a.size()==11 || a.size()==12,"Incomplete alerts row");
        Job job{a[0],a[1],a[9],a[10]};job.validate();
        check(seen.emplace(job.date,job.sym).second,"Duplicate alert");
        I t=stoll(a[3]);
        check(t/NS>=job.zero()+hm(job.from) && t/NS<job.zero()+hm(job.to),"Invalid alert time");
        Hit h{job,t,stod(a[4]),a[5].empty()?-999:stod(a[5]),stod(a[6]),stod(a[7]),a[8].empty()?-1:stod(a[8])};
        if(a.size()==12 && a[11]!="unknown")h.floatShares=stoll(a[11]);
        check(h.alert()==a[2],"Alert timestamp mismatch");rows.push_back(h);
    }
    return rows;
}
}
