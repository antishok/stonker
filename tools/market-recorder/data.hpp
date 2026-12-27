#pragma once
#include "../../src/ibkr/wire.hpp"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <iomanip>
#include <cctype>
namespace fs=std::filesystem;
using I=long long;
constexpr I NS=1000000000;
using Log=function<void(string)>;
inline void check(bool ok,string msg="Invalid Alpaca response"){if(!ok)throw runtime_error(msg);}
inline int digits(const string& s,size_t pos,int n){
    int x=0;
    while(n--){check(pos<s.size() && isdigit((unsigned char)s[pos]),"Invalid date or time");x=10*x+s[pos++]-48;}
    return x;
}
inline I utc(tm d){
#ifdef _WIN32
    return _mkgmtime64(&d);
#else
    return timegm(&d);
#endif
}
inline tm calendar(I t){
    time_t u=t;tm d{};
#ifdef _WIN32
    gmtime_s(&d,&u);
#else
    gmtime_r(&u,&d);
#endif
    return d;
}
inline I day(const string& s){
    check(s.size()==10 && s[4]=='-' && s[7]=='-',"Use YYYY-MM-DD");
    tm d{};d.tm_year=digits(s,0,4)-1900;d.tm_mon=digits(s,5,2)-1;d.tm_mday=digits(s,8,2);
    check(d.tm_year>=116 && d.tm_year<=199 && d.tm_mon>=0 && d.tm_mon<12 && d.tm_mday>=1 && d.tm_mday<=31,"Invalid date");
    I t=utc(d);check(calendar(t).tm_mday==d.tm_mday,"Invalid date");return t;
}
inline I midnight(const string& s){
    auto t=day(s);auto d=calendar(t);
    int sun=d.tm_mday-d.tm_wday;
    bool dst=(d.tm_mon>2 && d.tm_mon<10)||(d.tm_mon==2 && sun>=8)||(d.tm_mon==10 && sun<1);
    return t+(dst?4:5)*3600;
}
inline int hm(const string& s){
    check(s.size()==5 && s[2]==':',"Use HH:MM");
    int h=digits(s,0,2),m=digits(s,3,2);check(h<24 && m<60,"Invalid clock");return h*3600+m*60;
}
inline string stamp(I t,const char* format="%Y-%m-%dT%H:%M:%SZ"){
    auto d=calendar(t);char buf[64];strftime(buf,sizeof buf,format,&d);return buf;
}
inline I timestamp(const string& s){
    check(s.size()>=20 && s.size()<=30 && s[10]=='T' && s[13]==':' && s[16]==':' && s.back()=='Z');
    int h=digits(s,11,2),m=digits(s,14,2),sec=digits(s,17,2);check(h<24 && m<60 && sec<60);
    I z=0;if(s.size()>20){
        check(s[19]=='.' && s.size()>21);
        int n=int(s.size())-21;z=digits(s,20,n);while(n++<9)z*=10;
    }
    return (day(s.substr(0,10))+3600*h+60*m+sec)*NS+z;
}
// Bounded parser for the ASCII stock feed. No API response strings are included in errors.
struct Json {
    string val;
    map<string,Json> obj;
    vector<Json> list;
    char type=0;
    const Json& at(const string& name)const{
        auto i=obj.find(name);check(i!=obj.end(),"Missing field "+name);return i->second;
    }
    double num(string name)const{
        auto& x=at(name);char* end=nullptr;double v=strtod(x.val.c_str(),&end);
        check(x.type=='#' && end!=x.val.c_str() && !*end && isfinite(v) && v>=0 && v<1e16,"Bad numeric field "+name);
        return v;
    }
};
struct Parser {
    const string& b;size_t i=0;
    void ws(){while(i<b.size() && isspace((unsigned char)b[i]))++i;}
    char peek(){ws();check(i<b.size());return b[i];}
    bool eat(char c){if(peek()!=c)return false;++i;return true;}
    string str(){
        check(eat('"'));string s;
        while(i<b.size()){
            char c=b[i++];if(c=='"')return s;
            if(c==92){
                check(i<b.size());c=b[i++];
                if(c=='u'){
                    int n=0;
                    for(int j=0;j<4;++j){check(i<b.size()&&isxdigit((unsigned char)b[i]));int x=tolower((unsigned char)b[i++]);n=16*n+(x>='a'?x-'a'+10:x-'0');}
                    c=n<=127?char(n):'?';
                }else if(string("bfnrt").find(c)!=string::npos)c=32; else check(c=='"'||c==92||c=='/');
            }
            check((unsigned char)c>=32);s+=c;
        }
        throw runtime_error("Broken JSON");
    }
    Json parse(int depth=0){
        check(depth<12);Json r;r.type=peek();
        if(eat('{')){
            if(!eat('}')){
                do{auto k=str();check(eat(':'));check(r.obj.emplace(k,parse(depth+1)).second);}while(eat(','));
                check(eat('}'));
            }
        }else if(eat('[')){
            if(!eat(']')){
                do{r.list.push_back(parse(depth+1));}while(eat(','));
                check(eat(']'));
            }
        }else if(r.type=='"')r.val=str();
        else{
            size_t j=i;while(i<b.size() && !isspace((unsigned char)b[i]) && b[i]!=',' && b[i]!=']' && b[i]!='}')++i;
            check(i>j);r.val=b.substr(j,i-j);
            if(r.val!="null" && r.val!="true" && r.val!="false"){check(isdigit((unsigned char)r.type)||r.type=='-');r.type='#';}
        }
        if(!depth){ws();check(i==b.size());}
        return r;
    }
};
inline string encode(const string& s){
    string o;for(unsigned char c:s){
        if(isalnum(c)||c=='-'||c=='_'||c=='.')o+=c;
        else{char a[5];snprintf(a,sizeof a,"%%%02X",c);o+=a;}
    }return o;
}
struct Job{
    string sym,date,from,to;
    I zero()const{return midnight(date);}
    string clock(I sec)const{return stamp(sec-zero()+86400,"%H:%M:%S");}
    void validate()const{
        check(!sym.empty() && sym.size()<=10 && sym[0]>='A' && sym[0]<='Z' && sym.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.")==string::npos,"Check ticker");
        check(hm(from)>=14400 && hm(from)<hm(to) && hm(to)<=72000,"Use 04:00 to 20:00 ET, start before end");
        check(zero()+hm(to)<=time(nullptr)-900,"End must be at least 15 minutes ago");
    }
};
struct Reply{int status;string body;int wait=0;};
struct Api{
    function<Reply(string)> get;
    function<void(int)> pause;
    Log progress;
    int calls=0,limited=0,retries=0;
    I bytes=0;
    string request(string path){
        for(int i=0;;++i){
            pause(340);++calls;
            auto r=get(path);bytes+=r.body.size();
            if(r.status==200)return std::move(r.body);
            if(r.status==401||r.status==403)throw runtime_error("Authorization HTTP "+to_string(r.status)+" - check paper keys and SIP access");
            if(r.status==429)++limited;
            if(i>=3 || (r.status && r.status!=429 && r.status<500))throw runtime_error("HTTP "+to_string(r.status)+(r.status?" request failed":" network or TLS error"));
            ++retries;
            int sec=r.status==429?(r.wait>0?min(r.wait,120):61):(2<<i);
            progress("Retry after "+to_string(sec)+"s (HTTP "+to_string(r.status)+")");pause(sec*1000);
        }
    }
    void pages(string sym,string kind,I lo,I hi,function<void(const Json&,I)> row){
        string path="/v2/stocks/"+kind+"?symbols="+sym+"&feed=sip&asof=-&limit=10000&sort=asc&start="+encode(stamp(lo))+"&end="+encode(stamp(hi-1,"%Y-%m-%dT%H:%M:%S")+".999999999Z");
        if(kind=="bars")path+="&timeframe=1Min&adjustment=raw";
        string token;set<string> used;I prev=0;
        for(int n=1;;++n){
            check(n<=1000,"Page safety limit");
            progress(sym+"  /  "+kind+"  /  page "+to_string(n));
            auto body=request(path+(token.empty()?"":"&page_token="+encode(token)));
            auto root=Parser{body}.parse();auto& data=root.at(kind);
            check(data.type=='{'||data.type=='n');
            if(data.obj.count(sym)){
                auto& values=data.at(sym);check(values.type=='['||values.type=='n');
                for(auto& x:values.list){
                    I t=timestamp(x.at("t").val);
                    check(t>=lo*NS && t<hi*NS && t>=prev,"Timestamp out of range or out of order");
                    prev=t;row(x,t);
                }
            }
            if(!root.obj.count("next_page_token")||root.at("next_page_token").type=='n')break;
            auto& v=root.at("next_page_token");check(v.type=='"');token=v.val;
            if(token.empty())break;
            check(token.size()<4096 && used.insert(token).second,"Repeated or invalid page token");
        }
    }
};
