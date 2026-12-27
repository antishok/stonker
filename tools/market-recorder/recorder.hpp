#pragma once
#include "data.hpp"
struct Bar {
    double o=0,h=0,l=0,c=0,v=0,w=0;
    void add(double p,double size){
        if(!v)o=h=l=p;
        h=max(h,p);l=min(l,p);c=p;w=(w*v+p*size)/(v+size);v+=size;
    }
};
struct Tick {I ns;double p,q;int a,b;};
struct Stats {
    I count=0,first=0,last=0,gap=0,sub=0,nano=0;
    void add(I ns){
        if(last)gap=max(gap,ns-last);else first=ns;
        last=ns;++count;sub+=ns%NS!=0;nano+=ns%1000!=0;
    }
    string summary(const Job& job){
        if(!count)return "0";
        ostringstream o;
        o<<count<<" | "<<job.clock(first/NS)<<" - "<<job.clock(last/NS)<<" ET | subsecond "<<sub
         <<" | finer than us "<<nano<<" | longest gap "<<gap/1e9<<"s";
        return o.str();
    }
};
inline ofstream output(fs::path p){
    ofstream f;f.exceptions(ios::failbit|ios::badbit);f.open(p,ios::binary);
    f<<setprecision(15);return f;
}
inline string hexBody(const string& data){
    const char* a="0123456789abcdef";string o;o.reserve(2*data.size());
    for(unsigned char c:data){o+=a[c>>4];o+=a[c&15];}return o;
}
inline string numberText(double x){ostringstream o;o<<setprecision(15)<<x;return o.str();}
// Only the legacy adapter buckets timestamps to seconds. Keep exact timestamps in the source TSVs.
inline void exportReplay(const fs::path& dir,const Job& job,I start,I end,
                         const map<I,Bar>& minutes,const map<I,Bar>& fine,
                         const vector<Tick>& trades,const vector<Tick>& quotes){
    using namespace wire;
    fs::create_directory(dir);
    auto f=output(dir/"market.tsv");I seq=0;
    f<<"seq\telapsed_us\tsymbol\tstream\tmessage_id\tprotobuf_hex\n";
    auto emit=[&](I t,string kind,int id,const string& body){
        f<<++seq<<'\t'<<(t-start)*1000000<<'\t'<<job.sym<<'\t'<<kind<<'\t'<<id<<'\t'<<hexBody(body)<<'\n';
    };
    emit(start,"contract",10,s(3,s(2,"0.0001")));
    int nm=0;
    auto history=[&](string name,int id,const map<I,Bar>& data){
        string buf=i(1,id);
        for(auto& [t,b]:data)if(t<start){
            if(id==21)++nm;
            buf+=s(2,s(1,to_string(t))+d(2,b.o)+d(3,b.h)+d(4,b.l)+d(5,b.c)+s(6,numberText(b.v))+s(7,numberText(b.w)));
        }
        emit(start,name,17,buf);emit(start,name,108,i(1,id));
    };
    history("1min",21,minutes);history("5sec",22,fine);
    size_t x=0,y=0;
    while(x<trades.size()||y<quotes.size()){
        if(y<quotes.size() && (x==trades.size() || quotes[y].ns/NS<=trades[x].ns/NS)){
            auto& q=quotes[y++];
            for(int j=0;j<2;j++){
                string sz=to_string(j?q.b:q.a);
                emit(q.ns/NS,"l1",1,i(1,23)+i(2,1+j)+d(3,j?q.q:q.p)+s(4,sz));
                emit(q.ns/NS,"l1",2,i(1,23)+i(2,j?3:0)+s(3,sz));
            }
        }else{
            auto& t=trades[x++];I sec=t.ns/NS;
            emit(sec,"last",99,i(1,24)+i(2,1)+s(3,i(1,sec)+s(2,i(1,0)+i(2,0))+d(3,t.p)+s(4,numberText(t.q))));
        }
    }
    f.close();
    auto m=output(dir/"session.txt");
    m<<"version=2\nmode=historical\napi=228\nsource=alpaca_sip\nclock_source=alpaca_sec\nsynthetic_l1=1\nignore_size_only=0\nsame_second=quotes_before_trades\nsymbols="<<job.sym
     <<"\nstart_utc_us="<<start*1000000<<"\nend_exclusive_utc_us="<<end*1000000
     <<"\ntrades="<<x<<"\nquotes="<<y<<"\nminute_bars="<<nm<<"\nfive_second_bars="<<fine.size()
     <<"\nevents="<<seq<<"\nend=Saved historical data for "<<job.sym<<"\n";m.close();
}
inline string conditions(const Json& r){
    string result;
    if(r.obj.count("c"))for(auto& c:r.at("c").list){
        check(c.val.size()<=8 && c.val.find_first_of("\t\r\n")==string::npos);
        if(!result.empty())result+=',';
        result+=c.val;
    }
    return result;
}
inline bool eligible(const string& c){
    // Approximate Last eligibility. Extended hours T and odd lots remain eligible.
    istringstream in(c);string code;
    while(getline(in,code,','))if(code=="Z"||code=="U"||code=="V"||code=="P"||code=="W"||code=="B"||code=="C"||code=="G"||code=="H"||code=="M"||code=="Q"||code=="7")return false;
    return true;
}
inline bool record(Api& api,Job job,fs::path dir,bool automatic,Log log){
    job.validate();fs::create_directory(dir);
    I zero=job.zero(), start=zero+hm(job.from),end=zero+hm(job.to);
    log(job.sym+"  "+job.date+"  "+job.from+"-"+job.to+" ET");
    map<I,Bar> bars,fine;
    auto barsOut=output(dir/"minutes.tsv");
    barsOut<<"utc_ns\topen\thigh\tlow\tclose\tvolume\tvwap\n";
    api.pages(job.sym,"bars",zero-5*86400,end,[&](const Json& r,I ns){
        Bar b{r.num("o"),r.num("h"),r.num("l"),r.num("c"),r.num("v"),r.num("vw")};
        check(b.l>0 && b.h>=max(b.o,b.c) && b.l<=min(b.o,b.c) && ns%(60*NS)==0,"Invalid minute bar");
        bars[ns/NS]=b;
        barsOut<<ns<<'\t'<<b.o<<'\t'<<b.h<<'\t'<<b.l<<'\t'<<b.c<<'\t'<<b.v<<'\t'<<b.w<<'\n';
    });
    barsOut.close();
    I alert=0;double high=0,low=1e12;
    for(auto& [t,b]:bars)if(t>=start && t<end){
        high=max(high,b.h);low=min(low,b.l);
        if(!alert && b.h>=1.08*b.o && b.v>=10000)alert=t+60;
    }
    log("Minute bars incl. history: "+to_string(bars.size())+" | window low/high: "+(high?numberText(low)+" / "+numberText(high):"no bars"));
    if(alert)log("First completed minute with high >= open +8% and volume >=10k: "+job.clock(alert)+" ET");
    if(automatic){
        if(!alert||alert>=end){log("No usable alert in window. Try manual recording.");return false;}
        start=max(start,alert-180);end=min(end,alert+1800);
        log("Selected "+job.clock(start)+" - "+job.clock(end)+" ET, context included");
    }
    I pre=max(zero+14400,start-900);
    vector<Tick> trades,quotes;Stats ts,qs;I invalid=0,excluded=0,locked=0;
    auto tf=output(dir/"trades.tsv");
    tf<<"utc_ns\tprice\tshares\tconditions\teligible\n";
    api.pages(job.sym,"trades",pre,end,[&](const Json& r,I ns){
        auto p=r.num("p"),size=r.num("s");auto c=conditions(r);bool ok=p>0 && size>0 && eligible(c);
        tf<<ns<<'\t'<<p<<'\t'<<size<<'\t'<<c<<'\t'<<ok<<'\n';
        if(ns<start*NS){if(ok)fine[ns/NS/5*5].add(p,size);return;}
        ts.add(ns);if(!ok){++excluded;return;}
        trades.push_back({ns,p,size,0,0});
    });
    tf.close();log("Trades: "+ts.summary(job)+" | excluded "+to_string(excluded));
    auto qf=output(dir/"quotes.tsv");
    qf<<"utc_ns\tbid\task\tbid_size_raw\task_size_raw\tconditions\n";
    int scale=job.date<"2025-11-03"?100:1;
    api.pages(job.sym,"quotes",start,end,[&](const Json& r,I ns){
        double b=r.num("bp"),a=r.num("ap"),bs=r.num("bs"),as=r.num("as");
        qs.add(ns);
        qf<<ns<<'\t'<<b<<'\t'<<a<<'\t'<<bs<<'\t'<<as<<'\t'<<conditions(r)<<'\n';
        if(b<=0||a<b||bs<=0||as<=0||bs*scale>2147483647||as*scale>2147483647){++invalid;return;}
        if(a==b)++locked;
        quotes.push_back({ns,b,a,int(bs*scale),int(as*scale)});
    });
    qf.close();log("Quotes: "+qs.summary(job)+" | filtered "+to_string(invalid)+" | locked "+to_string(locked));
    if(!trades.empty())log("Eligible first/last trade price: "+numberText(trades.front().p)+" / "+numberText(trades.back().p));
    if(!quotes.empty())log("First usable bid/ask: "+numberText(quotes.front().p)+" / "+numberText(quotes.front().q));
    if(trades.empty()||quotes.empty()){log("Missing usable trades or quotes. No replay.");return false;}
    // Thin premarkets often have no trades at all immediately before news.
    // Seed the fine stream from the last active minute without inventing ticks.
    if(fine.empty() && !bars.empty() && bars.begin()->first<pre){
        auto it=bars.lower_bound(pre);--it;
        I prior=it->first;
        log("Quiet warm-up. Fetching prior active minute "+stamp(prior));
        api.pages(job.sym,"trades",prior,prior+60,[&](const Json& r,I ns){
            double p=r.num("p"),size=r.num("s");
            if(p>0 && size>0 && eligible(conditions(r)))fine[ns/NS/5*5].add(p,size);
        });
    }
    if(fine.empty()||bars.empty()||bars.begin()->first>=pre){
        log("Source ticks saved. Insufficient historical warm-up for replay.");return false;
    }
    api.pause(0);api.progress("Writing replay for "+job.sym);
    exportReplay(dir/"replay",job,start,end,bars,fine,trades,quotes);
    log("Replay written | "+to_string(trades.size())+" trades | "+to_string(quotes.size())+" quotes | "+to_string(fine.size())+" warm-up 5s bars");
    return true;
}
