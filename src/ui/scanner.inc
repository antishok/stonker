// Included by recorder.cpp. Scanner uses the recorder slots, never the ticket.
#include "scanner/bridge.hpp"
static const char *scanKeys[]={"rank","min","max","floatM","rvol","gain","hodSec","news"};
static const char *scanDefaults[]={"5","2","20","10","5","10","60","0"};
static string scanValue(HWND h,int i){
    char b[40]{};
    GetDlgItemTextA(h,400+i,b,sizeof b);
    return b;
}
static scanner::Filters scanRules(HWND h){
    double v[8]{};
    scanner::Filters f;
    f.rank=0;
    for(int i=0;i<8;++i){
        auto s=scanValue(h,i);
        char *end=nullptr;
        v[i]=strtod(s.c_str(),&end);
        if(s.empty()||*end||!isfinite(v[i])||v[i]<0||v[i]>1e8||
           ((i==0||i>=6)&&v[i]!=floor(v[i])))return f;
    }
    if(v[7]>1)return f;
    f.rank=int(v[0]); f.low=v[1]; f.high=v[2]; f.shares=v[3]*1e6;
    f.relative=v[4]; f.gain=v[5]; f.window=int(v[6]); f.hod=f.window>0; f.news=v[7]>0;
    return f;
}
void StonkerWindow::showScan(){
    if(!scanWin){
        WNDCLASSA wc{};
        wc.lpfnWndProc=scanProc;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.hInstance=GetModuleHandle(nullptr);
        wc.lpszClassName="stonkerScanner";
        wc.hIcon=appIcon(32);
        RegisterClassA(&wc);
        RECT r{0,0,880,633};
        DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
        AdjustWindowRect(&r,style,FALSE);
        scanWin=CreateWindowA(wc.lpszClassName,"stonker   /   Scanner",style,CW_USEDEFAULT,CW_USEDEFAULT,
            r.right-r.left,r.bottom-r.top,nullptr,nullptr,wc.hInstance,this);
        if(!scanWin)return;
        for(int i=0;i<12;++i){
            bool edit=i<8;
            const char *buttons[]={"Record","Record + Shadow","Stop","Open folder"};
            auto title=edit?readIni(string("scanner.")+scanKeys[i],scanDefaults[i]):string(buttons[i-8]);
            auto child=CreateWindowA(edit?"EDIT":"BUTTON",title.c_str(),
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|(edit?WS_BORDER|ES_AUTOHSCROLL:BS_OWNERDRAW),
                edit?20+106*i:20+212*(i-8),edit?83:578,edit?95:204,edit?28:36,
                scanWin,(HMENU)(INT_PTR)(400+i),wc.hInstance,nullptr);
            SendMessage(child,WM_SETFONT,(WPARAM)fonts[1],0);
            if(edit)SendMessage(child,EM_SETLIMITTEXT,12,0);
        }
        SetTimer(scanWin,1,200,nullptr);
    }
    ShowWindow(scanWin,SW_RESTORE);
    SetForegroundWindow(scanWin);
}
void StonkerWindow::scanAction(int id){
    if(id==410){submit(Command(Op::ScanStop));return;}
    if(id==411){recAction(103);return;}
    if(id!=408&&id!=409)return;
    Command c(Op::ScanStart);
    c.scan.filters=scanRules(scanWin);
    if(!c.scan.filters.valid()||!scanFrame.fresh(scanner::epochMs()))return;
    for(int i=0;i<8;++i)saveIni(string("scanner.")+scanKeys[i],scanValue(scanWin,i));
    c.scan.frame=scanFrame;
    c.scan.shadow=id==409;
    c.directory=ini.substr(0,ini.find_last_of("\\/")+1);
    if(c.scan.shadow){
        using namespace autom;
        bool valid=true;
        for(int i=0;i<autom::tabs[4];++i){
            auto &f=autom::fields[i];
            auto saved=readIni("auto."+string(f.name),i==ktimeout?"":fmt(f.initial,8));
            if(!(i==ktimeout?c.config.loadWatch(saved,readIni("auto.timeout","0")):c.config.set(i,saved)))valid=false;
        }
        if(!valid||!c.config.valid()){
            MessageBoxA(scanWin,"Check saved Automation settings.","Scanner",MB_OK);return;
        }
        c.config.v[kmode]=0;
        c.config.stopAfterTrade=prefs.stopAfterTrade;
    }
    submit(std::move(c));
}
void StonkerWindow::pollScan(){
    static scanner::Bridge bridge;
    auto wall=scanner::epochMs();
    scanFrame=scanner::parse(bridge.read(),wall);
    const auto &status=view.scan;
    if(status.active){
        Command c(Op::ScanUpdate);
        c.scan.frame=scanFrame;
        c.session=view.session;
        service.channel.push(std::move(c)); // A dropped heartbeat expires without affecting the main ticket.
    }
    if(!IsWindowVisible(scanWin))return;
    for(int i=0;i<8;++i)EnableWindow(GetDlgItem(scanWin,400+i),!status.active);
    bool ready=!status.active&&!view.recordingInfo.busy&&e.ready()&&scanFrame.fresh(wall)&&scanRules(scanWin).valid();
    for(int i:{408,409})EnableWindow(GetDlgItem(scanWin,i),ready);
    EnableWindow(GetDlgItem(scanWin,410),status.active);
    InvalidateRect(scanWin,nullptr,FALSE);
}
void StonkerWindow::paintScan(){
    PAINTSTRUCT ps{};
    HDC out=BeginPaint(scanWin,&ps),prev=dc;
    dc=CreateCompatibleDC(out);
    auto bitmap=CreateCompatibleBitmap(out,880,633);
    auto old=SelectObject(dc,bitmap);
    SetBkMode(dc,TRANSPARENT);
    box(0,0,880,633,bg);
    const auto &st=view.scan;
    auto rules=scanRules(scanWin);
    auto now=scanner::epochMs();
    bool online=scanFrame.fresh(now);
    label(20,10,210,34,"Scanner",white,3);
    label(220,10,410,34,online?"Firefox connected":"Waiting for dashboard",online?mint:gold,1);
    label(640,10,220,34,st.active?(st.shadow?"Recording + Shadow":"Recording"):"Preview",mint,1,DT_RIGHT);
    const char *names[]={"Top N","Min $","Max $","Float M","Min RVOL","Gain %","HOD sec","News 0/1"};
    for(int i=0;i<8;++i)label(20+106*i,51,104,28,names[i],muted,0);
    label(20,115,840,24,rules.valid()?"HOD seconds gate Shadow entries only.  0 disables the gate.  News 1 requires a flame.":
        "Check filters. Top 1-10, HOD 0-3600 seconds, news 0 or 1.",rules.valid()?muted:gold,0);
    int x[]={22,64,161,250,342,432,525,607,685,862};
    const char *heads[]={"#","Ticker","Price","Float M","RVOL","Gain %","News","HOD","Selection"};
    for(int i=0;i<9;++i)label(x[i],145,x[i+1]-x[i],26,heads[i],muted,0);
    int y=171,accepted=0;
    for(auto &r:scanFrame.rows){
        auto why=rules.reject(r);
        if(why.empty()&&++accepted>3)why="Waitlist";
        bool active=false;
        if(st.active&&view.recordingInfo.running)
            for(auto &f:view.recordingInfo.feeds)if(f.symbol==r.symbol)active=true;
        string vals[]={to_string(r.rank),r.symbol,fmt(r.price),r.shares>0?fmt(r.shares/1e6):"--",
            r.relative>=0?fmt(r.relative):"--",fmt(r.gain),r.news?"Yes":"--",
            r.alert?to_string((now-r.alert)/1000)+"s":"--",active?"Monitoring":why.empty()?"Qualified":why};
        if(r.rank%2)box(16,y,848,25,panel);
        for(int i=0;i<9;++i)label(x[i],y,x[i+1]-x[i]-3,25,vals[i],i==8?(active||why.empty()?mint:muted):white,1);
        y+=25;
    }
    box(16,430,848,130,panel);
    string msg=st.active?st.message:!e.ready()?"Connect to TWS or Gateway to start recording.":
        view.recordingInfo.busy?"Recorder busy.":st.message.empty()?"Up to 3 simultaneous feeds. Scanner cannot send orders.":st.message;
    label(27,436,826,27,msg,white,1);
    y=466;
    for(auto &s:st.lines){label(27,y,825,27,s,mint,1);y+=28;}
    BitBlt(out,0,0,880,633,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);dc=prev;
    EndPaint(scanWin,&ps);
}
LRESULT CALLBACK StonkerWindow::scanProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtr(h,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)l)->lpCreateParams);
    auto p=(StonkerWindow*)GetWindowLongPtr(h,GWLP_USERDATA);
    if(!p)return DefWindowProcA(h,m,w,l);
    switch(m){
        case WM_CLOSE:ShowWindow(h,SW_HIDE);return 0;
        case WM_TIMER:p->pollScan();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:p->paintScan();return 0;
        case WM_COMMAND:if(HIWORD(w)==BN_CLICKED)p->scanAction(LOWORD(w));return 0;
        case WM_DRAWITEM:case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:return recProc(h,m,w,l);
    }
    return DefWindowProcA(h,m,w,l);
}
