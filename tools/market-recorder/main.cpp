#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlobj.h>
#include <memory>
#include <thread>
#include <atomic>
#include <wincrypt.h>
#include <commctrl.h>
#include "scanner.hpp"

namespace {
HWND window,keyBox,secretBox,symbolBox,dateBox,startBox,endBox,statusBox,consoleBox;
HFONT normal,titleFont,codeFont;
fs::path basePath,iniPath,cachePath;
HWND cumulativeBox,floatBox,toOpenBox,results,remember,tabScan,tabManual;
vector<HWND> scanUI,manualUI;
vector<scan::Hit> hits;
bool scanner=true;
atomic<bool> paused{false};
constexpr UINT AddHit=WM_APP+4;
enum {Search=150,RecordSelected,RecordAll,Save,Pause,SwitchScan,SwitchManual,LastScan,ToOpen,Pillars,Cumulative,StrictFloat};

atomic<bool> cancelled{false};
bool running=false;
enum {Diagnostic=101,Custom,Scan,Cancel,Open};
constexpr UINT Line=WM_APP+1,Progress=WM_APP+2,Finished=WM_APP+3;
wstring wide(const string& text){return wstring(text.begin(),text.end());}
void send(UINT id,string text){
    auto p=new string(std::move(text));
    if(!PostMessageW(window,id,0,(LPARAM)p))delete p;
}
void waitFor(int ms){
    for(;;){
        check(!cancelled,"Cancelled");
        if(paused){Sleep(100);continue;}
        if(ms<=0)return;
        Sleep(min(ms,100));ms-=100;
    }
}
struct Handle {
    HINTERNET h;
    ~Handle(){if(h)WinHttpCloseHandle(h);}
};
struct Client {
    Handle session{WinHttpOpen(L"market-recorder/1.4",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    Handle server{session.h?WinHttpConnect(session.h,L"data.alpaca.markets",443,0):nullptr};
    Handle paper{session.h?WinHttpConnect(session.h,L"paper-api.alpaca.markets",443,0):nullptr};
    wstring headers;
    Client(const string& id,const string& secret){
        check(server.h && WinHttpSetTimeouts(session.h,10000,12000,15000,30000),"Cannot initialize Windows HTTPS");
        headers=L"APCA-API-KEY-ID: "+wide(id)+L"\r\nAPCA-API-SECRET-KEY: "+wide(secret)+L"\r\nAccept: application/json\r\n";
    }
    ~Client(){SecureZeroMemory(headers.data(),headers.size()*sizeof(wchar_t));}
    Reply get(const string& path){
        Handle r{WinHttpOpenRequest(path=="/v2/assets?status=active&asset_class=us_equity"?paper.h:server.h,L"GET",wide(path).c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
        DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        check(r.h && WinHttpSetOption(r.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy),"HTTPS setup failed");
        DWORD zip=WINHTTP_DECOMPRESSION_FLAG_GZIP|WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
        WinHttpSetOption(r.h,WINHTTP_OPTION_DECOMPRESSION,&zip,sizeof zip);
        if(!WinHttpSendRequest(r.h,headers.c_str(),DWORD(headers.size()),WINHTTP_NO_REQUEST_DATA,0,0,0) ||
           !WinHttpReceiveResponse(r.h,nullptr))return {0,{}};
        DWORD code=0,len=sizeof code;
        if(!WinHttpQueryHeaders(r.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&len,nullptr))return {0,{}};
        if(code!=200){
            DWORD retry=0;len=sizeof retry;
            if(code==429)WinHttpQueryHeaders(r.h,WINHTTP_QUERY_RETRY_AFTER|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&retry,&len,nullptr);
            return {int(code),{},int(retry)};
        }
        string body;char buf[32768];DWORD got;
        while(true){
            waitFor(0);
            if(!WinHttpReadData(r.h,buf,sizeof buf,&got))return {0,{}};
            if(!got)break;
            body.append(buf,got);check(body.size()<32*1024*1024,"Response exceeds page limit");
        }
        return {200,std::move(body)};
    }
};
void work(string id,string secret,Job job,int mode,scan::Options opts,vector<scan::Hit> batch){
    string result="Finished";
    try{
        Client client(id,secret);
        Api api{[&](string p){return client.get(p);},waitFor,[](string s){send(Progress,s);}};
        auto folder=basePath/stamp(time(nullptr),"%Y%m%d-%H%M%SZ");
        check(fs::create_directories(folder),"Output folder exists. Retry in a second.");
        auto file=output(folder/"diagnostic.txt");
        auto log=[&](string s){file<<s<<"\r\n"<<flush;send(Line,s);};
        log("market-recorder 1.4 | Alpaca historical SIP | ET | end exclusive");
        log("Output: "+folder.filename().string()+"  /  diagnostic.txt");
        vector<Job> jobs{job};
        if(!batch.empty()){jobs.clear();for(auto& hit:batch)jobs.push_back(hit.job);}
        if(mode==Diagnostic){
            jobs={{"JUNS","2026-12-18","07:58","08:45"},{"MI","2026-10-05","08:10","08:50"},
                  {"SVRE","2026-11-18","04:30","05:10"},{"DKI","2026-10-08","06:30","08:15"},
                  {"HKIT","2026-10-08","07:00","09:30"}};
            log("IBKR reference trades/quotes: MI 137791/35508, SVRE 77392/38008");
            log("DKI: prior empty IBKR window. HKIT: sample date only.");
        }
        // A liquid symbol distinguishes account or feed errors from missing small-cap history.
        using Clock=chrono::steady_clock;
        auto before=Clock::now();
        int saved=0,skipped=0;
        try{
            I probe=midnight("2025-06-10")+hm("10:00");int nt=0,nq=0;
            api.pages("AAPL","trades",probe,probe+1,[&](const Json& r,I){if(r.num("p")>0)++nt;});
            api.pages("AAPL","quotes",probe,probe+1,[&](const Json& r,I){if(r.num("bp")>0)++nq;});
            log("AAPL SIP HTTP 200 | 1s control trades "+to_string(nt)+" quotes "+to_string(nq));
            if(mode==Search){
                log("Scan "+opts.first+" to "+opts.last+" | "+opts.from+"-"+opts.until+" ET | price "+numberText(opts.lo)+"-"+numberText(opts.hi)+
                    " | gain "+numberText(opts.gap)+"% | move "+numberText(opts.move)+"% / "+to_string(opts.seconds)+
                    "s | shares "+numberText(opts.volume)+" | RVOL "+numberText(opts.rvol));
                scan::Floats floats;
                auto floatFile=iniPath.parent_path()/"floats.csv";
                if(fs::exists(floatFile)){
                    ifstream input(floatFile);check(bool(input),"Could not open floats.csv");
                    floats=scan::readFloats(input);
                }
                check(!opts.strictFloat||!floats.empty(),"Add dated floats.csv beside market-recorder.exe or uncheck Require float < 10M.");
                log(string("RVOL mode: ")+(opts.cumulative?"cumulative from 04:00 ET":"rolling")+" / dated floats: "+to_string(floats.size())+(opts.strictFloat?" / require <10M":" / optional"));
                auto universe=scan::watch(opts.tickers);
                if(universe.empty()){
                    api.progress("Loading active US equities from Alpaca paper...");
                    universe=scan::assets(api.request("/v2/assets?status=active&asset_class=us_equity"));
                }
                log("Universe: "+to_string(universe.size())+" symbols");
                scan::Store store{api,cachePath};
                auto table=output(folder/"alerts.csv");
                table<<"symbol,date,alert_et,alert_utc_ns,price,gain_pct,move_pct,volume,rvol,from_et,until_et,float_shares\n";
                scan::search(store,opts,universe,log,[&](scan::Hit hit){
                    auto& j=hit.job;
                    table<<j.sym<<','<<j.date<<','<<hit.alert()<<','<<hit.ns<<','<<hit.price<<','
                         <<(hit.gain==-999?"":numberText(hit.gain))<<','<<hit.move<<','<<hit.volume<<','
                         <<(hit.rvol<0?"":numberText(hit.rvol))<<','<<j.from<<','<<j.to<<','<<(hit.floatShares?to_string(hit.floatShares):"unknown")<<'\n'<<flush;
                    auto p=new scan::Hit(hit);
                    if(!PostMessageW(window,AddHit,0,(LPARAM)p))delete p;
                    ++saved;
                },floats);
                log("Reused "+to_string(store.reused)+" cached bar batches");
                jobs.clear();
            }
            size_t index=0;
            for(auto& j:jobs){
                waitFor(0);
                auto begin=Clock::now();int calls=api.calls;I bytes=api.bytes;
                try{
                    auto dest=folder/(j.sym+"-"+j.date);
                    if(!batch.empty()){
                        auto& hit=batch.at(index++);
                        auto mark=basePath/"Completed"/(hit.id()+"-"+to_string(hit.ns)+".txt");
                        string existing;ifstream previous(mark);
                        if(getline(previous,existing) && existing.size()==16 && existing.find_first_not_of("0123456789-Z")==string::npos &&
                           fs::exists(basePath/existing/dest.filename()/"replay"/"session.txt")){
                            ++skipped;log("Already recorded "+hit.id()+" in "+existing);continue;
                        }
                        previous.close();
                        log("Queue "+to_string(index)+" / "+to_string(batch.size()));
                        if(record(api,j,dest,false,log)){
                            auto meta=output(dest/"alert.txt");
                            meta<<"alert_utc_ns="<<hit.ns<<"\nalert_et="<<hit.alert()<<"\n";meta.close();
                            fs::create_directories(mark.parent_path());
                            auto done=output(mark);done<<folder.filename().string()<<'\n';done.close();++saved;
                        }
                    }else if(record(api,j,dest,mode==Scan,log))++saved;
                }catch(const runtime_error& e){
                    if(cancelled || string(e.what()).find("Authorization")==0)throw;
                    log(j.sym+" failed: "+e.what());
                }
                log("Requests "+to_string(api.calls-calls)+" | decoded bytes "+to_string(api.bytes-bytes)+" | ms "+to_string(chrono::duration_cast<chrono::milliseconds>(Clock::now()-begin).count()));
            }
        }catch(const runtime_error& e){log(string("Stopped: ")+e.what());result=string("Stopped: ")+e.what();}
        log("Total requests "+to_string(api.calls)+" | HTTP 429 "+to_string(api.limited)+" | retries "+to_string(api.retries)+
            " | elapsed ms "+to_string(chrono::duration_cast<chrono::milliseconds>(Clock::now()-before).count()));
        if(mode==Search)log("Alerts found: "+to_string(saved));
        else log("Replay exports: "+to_string(saved)+" / "+to_string(jobs.size())+" | skipped "+to_string(skipped));
        file.close();
        if(mode!=Search && saved+skipped!=jobs.size() && result=="Finished")result="Partial results";
        if(mode==Search)result+="   /   "+to_string(saved)+" alerts   /   "+to_string(api.calls)+" requests   /   "+to_string(api.limited)+" throttled";
        else result+="   /   "+to_string(saved)+" saved   /   "+to_string(skipped)+" skipped   /   Open output for diagnostic.txt";
    }catch(...){result="Cannot initialize or write output. Check write access beside the EXE and disk space.";}
    SecureZeroMemory(id.data(),id.size());SecureZeroMemory(secret.data(),secret.size());
    send(Finished,result);
}
string readField(HWND box){
    wchar_t tmp[160]={};GetWindowTextW(box,tmp,160);
    string s;for(auto c:tmp){if(!c)break;s+=c<=127?char(c):'?';}
    SecureZeroMemory(tmp,sizeof tmp);
    while(!s.empty()&&isspace((unsigned char)s.back()))s.pop_back();
    return s.substr(min(s.size(),s.find_first_not_of(" \t")));
}
int dpi;
int px(int x){return MulDiv(x,dpi,96);}
HWND item(const wchar_t* kind,const wchar_t* text,int x,int y,int w,int h,DWORD style,int id=0,HFONT font=nullptr){
    auto b=CreateWindowExW(0,kind,text,WS_VISIBLE|WS_CHILD|style,px(x),px(y),px(w),px(h),window,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
    SendMessageW(b,WM_SETFONT,(WPARAM)(font?font:normal),TRUE);return b;
}
struct Field {const char* name;const wchar_t* label;const char* initial;HWND h=nullptr;};
Field fields[]={
    {"first",L"First date","2026-12-18"},{"last",L"Last date","2026-12-18"},
    {"from",L"From ET","04:00"},{"until",L"Until ET","09:30"},
    {"watch",L"Symbols  /  blank scans active US listings",""},
    {"low",L"Min $","0.50"},{"high",L"Max $","20"},{"gap",L"Gain %","15"},
    {"move",L"Move %","8"},{"period",L"Seconds","60"},{"shares",L"Min shares","10000"},
    {"rvol",L"RVOL x","0"},{"before",L"Pre min","3"},{"after",L"Post min","30"}
};
string protect(const string& text){
    if(text.empty())return {};
    DATA_BLOB in{DWORD(text.size()),(BYTE*)text.data()},out{};
    check(CryptProtectData(&in,L"market-recorder",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out),"Windows could not protect keys");
    string result=hexBody(string((char*)out.pbData,out.cbData));LocalFree(out.pbData);return result;
}
string unprotect(string hex){
    if(hex.empty())return {};
    check(hex.size()%2==0 && hex.size()<8192 && hex.find_first_not_of("0123456789abcdef")==string::npos,"Invalid saved credentials");
    string bytes;
    for(size_t i=0;i<hex.size();i+=2)bytes+=char(stoi(hex.substr(i,2),nullptr,16));
    DATA_BLOB in{DWORD(bytes.size()),(BYTE*)bytes.data()},out{};
    check(CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out),"Could not unlock keys on this Windows profile");
    string result((char*)out.pbData,out.cbData);SecureZeroMemory(out.pbData,out.cbData);LocalFree(out.pbData);return result;
}
bool checked(HWND h){return SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;}
bool toOpen(){return SendMessageW(toOpenBox,BM_GETCHECK,0,0)==BST_CHECKED;}
void saveIni(){
    bool keep=SendMessageW(remember,BM_GETCHECK,0,0)==BST_CHECKED;
    auto k=keep?protect(readField(keyBox)):"",s=keep?protect(readField(secretBox)):"";
    auto tmp=iniPath;tmp+=L".tmp";
    auto f=output(tmp);
    f<<"[Alpaca]\r\nremember="<<keep<<"\r\nkey_dpapi="<<k<<"\r\nsecret_dpapi="<<s<<"\r\n\r\n[Scanner]\r\n";
    f<<"cumulative="<<checked(cumulativeBox)<<"\r\nstrictFloat="<<checked(floatBox)<<"\r\n";
    f<<"toOpen="<<toOpen()<<"\r\n";
    for(auto& x:fields)f<<x.name<<"="<<readField(x.h)<<"\r\n";
    f.close();
    check(MoveFileExW(tmp.c_str(),iniPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Cannot save market-recorder.ini beside the executable");
}
void loadIni(){
    ifstream f(iniPath);map<string,string> cfg;string line;
    while(getline(f,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        auto i=line.find('=');if(i!=string::npos)cfg[line.substr(0,i)]=line.substr(i+1);
    }
    for(auto& x:fields)if(cfg.count(x.name))SetWindowTextW(x.h,wide(cfg[x.name]).c_str());
    SendMessageW(cumulativeBox,BM_SETCHECK,cfg["cumulative"]=="1"?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(floatBox,BM_SETCHECK,cfg["strictFloat"]=="1"?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(toOpenBox,BM_SETCHECK,cfg["toOpen"]=="0"?BST_UNCHECKED:BST_CHECKED,0);
    bool keep=cfg["remember"]!="0";
    SendMessageW(remember,BM_SETCHECK,keep?BST_CHECKED:BST_UNCHECKED,0);
    if(keep)try{
        SetWindowTextW(keyBox,wide(unprotect(cfg["key_dpapi"])).c_str());
        SetWindowTextW(secretBox,wide(unprotect(cfg["secret_dpapi"])).c_str());
    }catch(...){SetWindowTextW(statusBox,L"Cannot unlock saved keys. Re-enter both fields and click Save.");}
}
scan::Options options(){
    auto text=[](int i){return readField(fields[i].h);};
    auto num=[&](int i){
        auto str=text(i);char* p=nullptr;double n=strtod(str.c_str(),&p);
        check(!str.empty() && !*p && isfinite(n) && n>=0 && n<=1e12,"Check "+string(fields[i].name));
        return n;
    };
    auto whole=[&](int i){double v=num(i);check(v==floor(v)&&v<=10000,"Use whole numbers for time fields");return int(v);};
    scan::Options o{text(0),text(1),text(2),text(3),text(4),num(5),num(6),num(7),num(8),num(10),num(11),whole(9),whole(12),toOpen()?30:whole(13),toOpen(),checked(cumulativeBox),checked(floatBox)};
    o.validate();scan::watch(o.tickers);return o;
}
void busy(bool on){
    running=on;
    for(int i:initializer_list<int>{Diagnostic,Custom,Scan,Search,Save,SwitchScan,SwitchManual,LastScan})EnableWindow(GetDlgItem(window,i),!on);
    for(int i:{RecordSelected,RecordAll})EnableWindow(GetDlgItem(window,i),!on&&!hits.empty());
    for(auto box:{keyBox,secretBox,symbolBox,dateBox,startBox,endBox,remember})EnableWindow(box,!on);
    for(auto& f:fields)EnableWindow(f.h,!on);
    for(HWND h:{toOpenBox,cumulativeBox,floatBox,GetDlgItem(window,Pillars)})EnableWindow(h,!on);
    EnableWindow(fields[13].h,!on&&!toOpen());
    EnableWindow(GetDlgItem(window,Cancel),on);EnableWindow(GetDlgItem(window,Pause),on);
    paused=false;SetWindowTextW(GetDlgItem(window,Pause),L"Pause");
}
void showTab(bool scan){
    scanner=scan;
    for(auto h:manualUI)ShowWindow(h,scan?SW_HIDE:SW_SHOW);
    for(auto h:scanUI)ShowWindow(h,scan?SW_SHOW:SW_HIDE);
    SendMessageW(tabScan,BM_SETCHECK,scan?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(tabManual,BM_SETCHECK,!scan?BST_CHECKED:BST_UNCHECKED,0);
}
void updateEnds(vector<scan::Hit>& rows){
    int after=0;
    if(!toOpen()){
        auto value=readField(fields[13].h);
        check(!value.empty() && value.size()<=3 && value.find_first_not_of("0123456789")==string::npos,"Post min must be 1 to 480.");
        after=stoi(value);
    }
    for(auto& hit:rows){
        hit.job.to=scan::recordingEnd(hit.job,hit.ns,toOpen(),after);
        hit.job.validate();
    }
}
void refreshEnds(){
    auto rows=hits;
    updateEnds(rows);
    hits.swap(rows);
    for(int i=0;i<int(hits.size());++i){
        auto& j=hits[i].job;
        auto value=wide(j.from+" - "+j.to);
        LVITEMW item{};item.iSubItem=8;item.pszText=value.data();
        SendMessageW(results,LVM_SETITEMTEXTW,i,(LPARAM)&item);
    }
}
void start(int mode){
    if(running)return;
    try{
        saveIni();
        if(mode==Save){SetWindowTextW(statusBox,L"Saved market-recorder.ini beside the executable.");return;}
        string key=readField(keyBox),secret=readField(secretBox);
        for(auto* s:{&key,&secret})
            check(s->size()>=8 && s->find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-/=")==string::npos,"Enter the API key ID and secret key from Alpaca.");
        Job job{readField(symbolBox),readField(dateBox),readField(startBox),readField(endBox)};
        for(char& c:job.sym)c=toupper((unsigned char)c);
        scan::Options opts{};vector<scan::Hit> batch;
        if(mode==Search){
            opts=options();hits.clear();ListView_DeleteAllItems(results);
        }else if(mode==RecordAll||mode==RecordSelected){
            refreshEnds();
            for(int i=0;i<int(hits.size());++i)
                if(mode==RecordAll || ListView_GetItemState(results,i,LVIS_SELECTED))batch.push_back(hits[i]);
            check(!batch.empty(),"Select one or more rows with Ctrl or Shift.");
        }else if(mode!=Diagnostic)job.validate();
        SetWindowTextW(consoleBox,L"");cancelled=false;busy(true);
        thread(work,std::move(key),std::move(secret),job,mode,opts,std::move(batch)).detach();
    }catch(const exception& e){busy(false);MessageBoxA(window,e.what(),"market-recorder",MB_ICONWARNING);}
}
void addRow(scan::Hit& hit){
    auto& j=hit.job;
    auto fmt=[](double v,int n){ostringstream s;s<<fixed<<setprecision(n)<<v;return s.str();};
    string columns[]={j.sym,j.date,hit.alert(),fmt(hit.price,4),hit.gain==-999?"-":fmt(hit.gain,1),
        fmt(hit.move,1),fmt(hit.volume,0),hit.rvol<0?"off":fmt(hit.rvol,1),j.from+" - "+j.to,hit.floatShares?to_string(hit.floatShares):"?"};
    LVITEMW it{};it.mask=LVIF_TEXT;it.iItem=int(hits.size());
    for(int i=0;i<10;++i){
        wstring val=wide(columns[i]);it.pszText=val.data();it.iSubItem=i;
        SendMessageW(results,i?LVM_SETITEMTEXTW:LVM_INSERTITEMW,it.iItem,(LPARAM)&it);
    }
    hits.push_back(hit);
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_CREATE:{
        window=h;
        vector<HWND>* group=nullptr;
        auto track=[&](HWND box){if(group)group->push_back(box);return box;};
        auto label=[&](const wchar_t* s,int x,int y,int len){track(item(L"STATIC",s,x,y,len,21,0));};
        auto field=[&](const wchar_t* s,int x,int y,int len,bool mask=false){
            auto b=track(item(L"EDIT",s,x,y,len,25,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL|(mask?ES_PASSWORD:0)));
            SendMessageW(b,EM_SETLIMITTEXT,140,0);return b;
        };
        auto button=[&](int id,const wchar_t* s,int x,int y,int len,DWORD style=0){
            return track(item(L"BUTTON",s,x,y,len,30,WS_TABSTOP|style,id));};
        item(L"STATIC",L"market-recorder",16,9,244,32,0,0,titleFont);
        tabScan=button(SwitchScan,L"Historical scanner",286,10,170,BS_PUSHLIKE|BS_CHECKBOX);
        tabManual=button(SwitchManual,L"Single / diagnostics",460,10,178,BS_PUSHLIKE|BS_CHECKBOX);
        label(L"ALPACA   /   SIP   /   1.4",697,16,175);
        label(L"Paper API key ID",16,49,235);label(L"Secret key",268,49,224);
        keyBox=field(L"",16,69,240,true);secretBox=field(L"",268,69,290,true);
        remember=item(L"BUTTON",L"Remember on this PC",574,68,183,26,WS_TABSTOP|BS_AUTOCHECKBOX);
        button(Save,L"Save",764,66,100);
        group=&manualUI;
        button(Diagnostic,L"Run diagnostics",16,117,175);
        label(L"JUNS, MI, SVRE, DKI and HKIT   /   Uses preset dates and times",208,124,630);
        label(L"Symbol",16,165,112);label(L"Date (YYYY-MM-DD)",146,165,160);
        label(L"From ET",318,165,90);label(L"Until ET",420,165,90);
        symbolBox=field(L"JUNS",16,185,118);dateBox=field(L"2026-12-18",146,185,160);
        startBox=field(L"07:58",318,185,90);endBox=field(L"08:45",420,185,90);
        button(Custom,L"Record window",522,182,155);
        button(Scan,L"Find move + record",687,182,177);
        label(L"Find move uses the first completed minute with a high 8% above its open and at least 10,000 shares.",16,226,848);
        group=&scanUI;
        int widths[]={124,124,77,77,406,75,75,75,75,82,113,78,93,94};
        for(int i=0,x=16;i<14;++i){
            if(i==5)x=16;
            int y=i<5?106:161;
            auto& f=fields[i];label(f.label,x,y,widths[i]);
            f.h=field(wide(f.initial).c_str(),x,y+20,widths[i]);x+=widths[i]+10;
        }
        button(Search,L"Scan",16,218,120);
        button(LastScan,L"Load last scan",146,218,145);
        toOpenBox=button(ToOpen,L"Record until 09:30 ET",305,218,218,BS_AUTOCHECKBOX);
        button(RecordSelected,L"Record selected",532,218,162);button(RecordAll,L"Record all",705,218,159);
        button(Pillars,L"Ross preset",16,254,142);
        cumulativeBox=button(Cumulative,L"Cumulative RVOL from 04:00 ET",177,254,270,BS_AUTOCHECKBOX);
        floatBox=button(StrictFloat,L"Require float < 10M (dated floats.csv)",464,254,395,BS_AUTOCHECKBOX);
        results=track(item(WC_LISTVIEWW,L"",16,291,848,183,WS_BORDER|WS_TABSTOP|LVS_REPORT|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER));
        ListView_SetExtendedListViewStyle(results,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_GRIDLINES);
        const wchar_t* names[]={L"Symbol",L"Date",L"Alert ET",L"Price",L"Gain %",L"Move %",L"Shares",L"RVOL",L"Record ET",L"Float"};
        int sizes[]={64,96,103,65,66,67,80,62,121,93};
        for(int i=0;i<10;++i){
            LVCOLUMNW col{};col.mask=LVCF_TEXT|LVCF_WIDTH;col.cx=px(sizes[i]);col.pszText=(LPWSTR)names[i];
            SendMessageW(results,LVM_INSERTCOLUMNW,i,(LPARAM)&col);
        }
        group=nullptr;
        statusBox=item(L"STATIC",L"Ready   /   Blank symbols loads active US listings. RVOL 0 disables the relative volume filter.",16,483,848,22,0);
        consoleBox=item(L"EDIT",L"",16,510,848,95,WS_BORDER|WS_VSCROLL|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL,0,codeFont);
        SendMessageW(consoleBox,EM_SETLIMITTEXT,2000000,0);
        button(Open,L"Open output",16,616,148);button(Pause,L"Pause",610,616,120);button(Cancel,L"Cancel",744,616,120);
        loadIni();showTab(true);busy(false);SetFocus(keyBox);return 0;
    }
    case WM_COMMAND:
        if(HIWORD(w)==EN_KILLFOCUS && (HWND)l==fields[13].h && !running && !hits.empty()){
            try{refreshEnds();}catch(const exception& e){SetWindowTextW(statusBox,wide(e.what()).c_str());}
        }
        if(HIWORD(w)!=BN_CLICKED)return 0;
        switch(LOWORD(w)){
        case Pillars:
            SetWindowTextW(fields[5].h,L"2");SetWindowTextW(fields[6].h,L"20");
            SetWindowTextW(fields[7].h,L"10");SetWindowTextW(fields[11].h,L"5");
            SendMessageW(cumulativeBox,BM_SETCHECK,BST_CHECKED,0);
            SetWindowTextW(statusBox,L"Preset set. Float is separate. Click Scan to apply filters to new results.");break;
        case StrictFloat:case Cumulative:
            SetWindowTextW(statusBox,L"Click Scan to apply filters. Loaded alerts keep their original selection.");break;
        case ToOpen:
            try{if(!hits.empty())refreshEnds();}
            catch(const exception& e){
                SendMessageW(toOpenBox,BM_SETCHECK,toOpen()?BST_UNCHECKED:BST_CHECKED,0);
                MessageBoxA(h,e.what(),"market-recorder",MB_ICONWARNING);
            }
            EnableWindow(fields[13].h,!toOpen());
            break;
        case LastScan:
            if(!running)try{
                fs::path latest;
                if(fs::exists(basePath))for(auto& dir:fs::directory_iterator(basePath)){
                    auto name=dir.path().filename().wstring();
                    if(name.size()!=16 || name.find_first_not_of(L"0123456789-Z")!=wstring::npos)continue;
                    auto f=dir.path()/"alerts.csv";
                    if(f>latest && fs::is_regular_file(f) && fs::file_size(f)>120)latest=f;
                }
                check(!latest.empty(),"No previous scan with results in Recordings.");
                ifstream in(latest);auto previous=scan::readTable(in);updateEnds(previous);
                hits.clear();ListView_DeleteAllItems(results);
                for(auto& hit:previous)addRow(hit);
                busy(false);
                SetWindowTextW(statusBox,wide("Loaded "+to_string(hits.size())+" rows from "+latest.parent_path().filename().string()+"  /  Using current recording end").c_str());
            }catch(const exception& e){MessageBoxA(h,e.what(),"market-recorder",MB_ICONWARNING);}
            break;
        case SwitchScan:case SwitchManual:if(!running)showTab(LOWORD(w)==SwitchScan);break;
        case Search:case RecordAll:case RecordSelected:case Save:
        case Diagnostic:case Custom:case Scan:start(LOWORD(w));break;
        case Pause:paused=!paused;SetWindowTextW(GetDlgItem(h,Pause),paused?L"Resume":L"Pause");break;
        case Cancel:cancelled=true;SetWindowTextW(statusBox,L"Stopping after current operation...");break;
        case Open:{
            error_code ec;fs::create_directories(basePath,ec);
            if(ec || (INT_PTR)ShellExecuteW(h,L"open",basePath.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                MessageBoxW(h,L"Cannot open Recordings beside the EXE. Check folder permissions.",L"market-recorder",MB_ICONWARNING);
            break;
        }}
        return 0;
    case AddHit:{
        unique_ptr<scan::Hit> hit((scan::Hit*)l);addRow(*hit);return 0;
    }
    case Line:case Progress:case Finished:{
        unique_ptr<string> s((string*)l);
        if(m==Line){
            SendMessageW(consoleBox,EM_SETSEL,-1,-1);
            SendMessageW(consoleBox,EM_REPLACESEL,FALSE,(LPARAM)wide(*s+"\r\n").c_str());
        }else if(m==Finished||!cancelled)SetWindowTextW(statusBox,wide(*s).c_str());
        if(m==Finished)busy(false);return 0;
    }
    case WM_CLOSE:
        if(running){cancelled=true;SetWindowTextW(statusBox,L"Cancelling... close again when stopped.");return 0;}
        DestroyWindow(h);return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int){
    SetProcessDPIAware();
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768) {
        MessageBoxW(nullptr, L"Cannot locate the recorder executable.", L"market-recorder", MB_ICONERROR);
        return 1;
    }
    basePath = fs::path(path).parent_path() / L"Recordings";
    iniPath=basePath.parent_path()/L"market-recorder.ini";cachePath=basePath.parent_path()/L"Cache";
    INITCOMMONCONTROLSEX controls{sizeof(INITCOMMONCONTROLSEX),ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&controls);
    auto dc=GetDC(nullptr);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    RECT workArea{};if(SystemParametersInfoW(SPI_GETWORKAREA,0,&workArea,0))
        dpi=min(dpi,max(60,int(min((workArea.bottom-workArea.top-50)*96/660,(workArea.right-workArea.left-30)*96/880))));
    auto font=[](int height,int weight,const wchar_t* name){return CreateFontW(-px(height),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,name);};
    normal=font(15,400,L"Segoe UI");titleFont=font(24,600,L"Segoe UI");codeFont=font(13,400,L"Consolas");
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    wc.lpszClassName=L"market-recorder";wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&wc);
    RECT r{0,0,px(880),px(660)};DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    AdjustWindowRect(&r,style,FALSE);
    if(!CreateWindowW(wc.lpszClassName,wc.lpszClassName,style|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr))return 1;
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0)if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
