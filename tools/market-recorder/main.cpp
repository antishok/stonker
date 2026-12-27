#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlobj.h>
#include <memory>
#include <thread>
#include <atomic>
#include "recorder.hpp"

namespace {
HWND window,keyBox,secretBox,symbolBox,dateBox,startBox,endBox,statusBox,consoleBox;
HFONT normal,titleFont,codeFont;
fs::path basePath;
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
        if(ms<=0)return;
        Sleep(min(ms,100));ms-=100;
    }
}
struct Handle {
    HINTERNET h;
    ~Handle(){if(h)WinHttpCloseHandle(h);}
};
struct Client {
    Handle session{WinHttpOpen(L"stonkerMarketRecorder/1.1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    Handle server{session.h?WinHttpConnect(session.h,L"data.alpaca.markets",443,0):nullptr};
    wstring headers;
    Client(const string& id,const string& secret){
        check(server.h && WinHttpSetTimeouts(session.h,10000,12000,15000,30000),"Cannot initialize Windows HTTPS");
        headers=L"APCA-API-KEY-ID: "+wide(id)+L"\r\nAPCA-API-SECRET-KEY: "+wide(secret)+L"\r\nAccept: application/json\r\n";
    }
    ~Client(){SecureZeroMemory(headers.data(),headers.size()*sizeof(wchar_t));}
    Reply get(const string& path){
        Handle r{WinHttpOpenRequest(server.h,L"GET",wide(path).c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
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
void work(string id,string secret,Job job,int mode){
    string result="Finished";
    try{
        Client client(id,secret);
        Api api{[&](string p){return client.get(p);},waitFor,[](string s){send(Progress,s);}};
        auto folder=basePath/stamp(time(nullptr),"%Y%m%d-%H%M%SZ");
        check(fs::create_directories(folder),"Output folder exists. Retry in a second.");
        auto file=output(folder/"diagnostic.txt");
        auto log=[&](string s){file<<s<<"\r\n"<<flush;send(Line,s);};
        log("stonkerMarketRecorder 1.1 | Alpaca historical SIP | ET | end exclusive");
        log("Output: "+folder.filename().string()+"  /  diagnostic.txt");
        vector<Job> jobs{job};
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
        int saved=0;
        try{
            I probe=midnight("2025-06-10")+hm("10:00");int nt=0,nq=0;
            api.pages("AAPL","trades",probe,probe+1,[&](const Json& r,I){if(r.num("p")>0)++nt;});
            api.pages("AAPL","quotes",probe,probe+1,[&](const Json& r,I){if(r.num("bp")>0)++nq;});
            log("AAPL SIP HTTP 200 | 1s control trades "+to_string(nt)+" quotes "+to_string(nq));
            for(auto& j:jobs){
                waitFor(0);
                auto begin=Clock::now();int calls=api.calls;I bytes=api.bytes;
                try{
                    if(record(api,j,folder/(j.sym+"-"+j.date),mode==Scan,log))++saved;
                }catch(const runtime_error& e){
                    if(cancelled || string(e.what()).find("Authorization")==0)throw;
                    log(j.sym+" failed: "+e.what());
                }
                log("Requests "+to_string(api.calls-calls)+" | decoded bytes "+to_string(api.bytes-bytes)+" | ms "+to_string(chrono::duration_cast<chrono::milliseconds>(Clock::now()-begin).count()));
            }
        }catch(const runtime_error& e){log(string("Stopped: ")+e.what());result="Stopped";}
        log("Total requests "+to_string(api.calls)+" | HTTP 429 "+to_string(api.limited)+" | retries "+to_string(api.retries)+
            " | elapsed ms "+to_string(chrono::duration_cast<chrono::milliseconds>(Clock::now()-before).count()));
        log("Replay exports: "+to_string(saved)+" / "+to_string(jobs.size()));
        file.close();
        if(saved!=jobs.size() && result=="Finished")result="Partial results";
        result+="   /   Open output and share diagnostic.txt";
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
void busy(bool on){
    running=on;
    for(int i=Diagnostic;i<=Scan;++i)EnableWindow(GetDlgItem(window,i),!on);
    for(auto box:{keyBox,secretBox,symbolBox,dateBox,startBox,endBox})EnableWindow(box,!on);
    EnableWindow(GetDlgItem(window,Cancel),on);
}
void start(int mode){
    if(running)return;
    try{
        string key=readField(keyBox),secret=readField(secretBox);
        for(auto* s:{&key,&secret})
            check(s->size()>=8 && s->find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-/=")==string::npos,"Enter the API key ID and secret key from Alpaca.");
        Job job{readField(symbolBox),readField(dateBox),readField(startBox),readField(endBox)};
        for(char& c:job.sym)c=toupper((unsigned char)c);
        if(mode!=Diagnostic)job.validate();
        SetWindowTextW(consoleBox,L"");cancelled=false;busy(true);
        thread(work,std::move(key),std::move(secret),job,mode).detach();
    }catch(const exception& e){busy(false);MessageBoxA(window,e.what(),"stonkerMarketRecorder",MB_ICONWARNING);}
}
int dpi;
int px(int x){return MulDiv(x,dpi,96);}
HWND item(const wchar_t* kind,const wchar_t* text,int x,int y,int w,int h,DWORD style,int id=0,HFONT font=nullptr){
    auto b=CreateWindowExW(0,kind,text,WS_VISIBLE|WS_CHILD|style,px(x),px(y),px(w),px(h),window,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
    SendMessageW(b,WM_SETFONT,(WPARAM)(font?font:normal),TRUE);return b;
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_CREATE:{
        window=h;
        auto label=[](const wchar_t* s,int x,int y,int len){item(L"STATIC",s,x,y,len,22,0);};
        auto field=[](const wchar_t* s,int x,int y,int len,bool mask=false){
            auto b=item(L"EDIT",s,x,y,len,26,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL|(mask?ES_PASSWORD:0));
            SendMessageW(b,EM_SETLIMITTEXT,140,0);return b;
        };
        auto button=[](int id,const wchar_t* s,int x,int y,int len){item(L"BUTTON",s,x,y,len,32,WS_TABSTOP|BS_PUSHBUTTON,id);};
        item(L"STATIC",L"stonkerMarketRecorder",20,14,370,32,0,0,titleFont);
        label(L"ALPACA   /   Historical SIP   /   v1.1",443,22,270);
        label(L"Paper API key ID",20,58,270);label(L"Secret key   (kept in memory only)",327,58,370);
        keyBox=field(L"",20,80,290,true);secretBox=field(L"",327,80,370,true);
        button(Diagnostic,L"Run diagnostics",20,122,168);
        label(L"JUNS, MI, SVRE, DKI and HKIT   /   No orders or TWS connection",206,129,495);
        item(L"STATIC",L"",20,168,677,2,SS_ETCHEDHORZ);
        label(L"Symbol",20,181,100);label(L"Date (YYYY-MM-DD)",133,181,160);
        label(L"From ET",310,181,96);label(L"Until ET",415,181,96);
        symbolBox=field(L"JUNS",20,205,96);dateBox=field(L"2026-12-18",133,205,160);
        startBox=field(L"07:58",310,205,88);endBox=field(L"08:45",415,205,88);
        button(Custom,L"Record window",522,201,175);
        button(Scan,L"Find move + record",20,246,168);
        label(L"First +8% high from minute open with 10k shares in the window",206,253,492);
        statusBox=item(L"STATIC",L"Ready   /   Choose Run diagnostics for the first test",20,297,677,24,0);
        consoleBox=item(L"EDIT",L"",20,325,677,220,WS_BORDER|WS_VSCROLL|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL,0,codeFont);
        button(Open,L"Open output",20,561,150);button(Cancel,L"Cancel",572,561,125);
        busy(false);SetFocus(keyBox);return 0;
    }
    case WM_COMMAND:
        if(HIWORD(w)!=BN_CLICKED)return 0;
        switch(LOWORD(w)){
        case Diagnostic:case Custom:case Scan:start(LOWORD(w));break;
        case Cancel:cancelled=true;SetWindowTextW(statusBox,L"Stopping after current operation...");break;
        case Open:{
            error_code ec;fs::create_directories(basePath,ec);
            if(ec || (INT_PTR)ShellExecuteW(h,L"open",basePath.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                MessageBoxW(h,L"Cannot open Recordings beside the EXE. Check folder permissions.",L"stonkerMarketRecorder",MB_ICONWARNING);
            break;
        }}
        return 0;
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
        MessageBoxW(nullptr, L"Cannot locate the recorder executable.", L"stonkerMarketRecorder", MB_ICONERROR);
        return 1;
    }
    basePath = fs::path(path).parent_path() / L"Recordings";
    auto dc=GetDC(nullptr);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    auto font=[](int height,int weight,const wchar_t* name){return CreateFontW(-px(height),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,name);};
    normal=font(15,400,L"Segoe UI");titleFont=font(24,600,L"Segoe UI");codeFont=font(13,400,L"Consolas");
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    wc.lpszClassName=L"stonkerMarketRecorder";wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&wc);
    RECT r{0,0,px(718),px(610)};DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    AdjustWindowRect(&r,style,FALSE);
    if(!CreateWindowW(wc.lpszClassName,wc.lpszClassName,style|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr))return 1;
    MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0)if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}
