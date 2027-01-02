// Included by recorder.cpp. Scanner trades use the Automation controller.
#include "scanner/bridge.hpp"
#include "ui/scanner_layout.hpp"
static scanui::Layout scannerLayout(HWND window){
    RECT r{};
    GetClientRect(window,&r);
    return {int(r.right),int(r.bottom)};
}
string StonkerWindow::scanHelp(POINT pt){
    const auto layout=scannerLayout(scanWin);
    if(pt.x>=layout.column(870) && pt.x<layout.column(924) && pt.y>=layout.gainY()+26 && pt.y<layout.statusY())
        return "Skip this symbol until monitoring stops. Cancels pending Scanner buys and keeps open exits running. Click again to allow it. Manual trading and separate Automation are unaffected.";
    int i=layout.fieldAt(pt.x,pt.y);
    if(i>=0)return scanui::tips[i];
    if(scanTrades && layout.inTable(pt.x,pt.y))return "Combined / Pullback or Combined / Squeeze identifies the owner. The same trade can appear in separate simulations. Average sell includes partial exits. Net includes fees.";
    if(pt.y>=layout.hodHeader && pt.y<layout.hodRows){
        if(pt.x>=layout.column(568))return "Each HOD row is an event. History was already visible when connected. Late means the timestamp missed the freshness check. Expired means the priority window ended. The current Top Gainers values decide eligibility.";
        if(pt.x>=layout.column(215) && pt.x<layout.column(286))return "Gainers position when this HOD row was first seen. A dash means it was absent from the ranking.";
        if(pt.x>=layout.column(370) && pt.x<layout.column(464))return "Daily relative volume from the HOD row. It can differ from the current value in Top Gainers.";
    }
    if(!scanTrades && pt.x>=layout.column(656) && pt.y>=layout.gainY()+48 && pt.y<layout.statusY()){
        int rank=1+(pt.y-layout.gainY()-48)/layout.rowHeight();
        for(const auto &r:scanFrame.rows)if(r.rank==rank){
            auto it=view.scan.restricted.find(r.symbol);
            if(it!=view.scan.restricted.end())return r.symbol+" / "+it->second.text;
        }
    }
    if(pt.y>=layout.gainY()+26 && pt.y<layout.gainY()+48){
        if(pt.x>=layout.column(352) && pt.x<layout.column(426))return "Cumulative volume from Top Gainers, in millions of shares.";
        if(pt.x>=layout.column(576) && pt.x<layout.column(656))
            return "Seconds since a new, timely HOD alert. A dash means no qualifying alert was observed. Initial rows use the displayed Eastern time, assuming today.";
        if(pt.x>=layout.column(656))
            return "Shows the first failed filter using current Top Gainers values. A fresh HOD alert only prioritizes stocks that pass all filters. Light watch uses dashboard data only. After fresh HODs, estimated 30s turnover ($500k, then $100k) precedes rank.";
    }
    if(pt.y>=layout.statusY() && pt.y<layout.statusY()+27)return "Closed net P&L after fees. * indicates unfinished positions. Combined runs with Record + Shadow. Each simulation has its own total. Per-symbol stats below are Pullback only.";
    if(pt.y>=layout.statusY()+27 && pt.y<layout.statusY()+127 && pt.x>=27 && pt.x<layout.w-27){
        const auto &lines=view.scan.lines;
        int column=(lines.size()>5 && pt.x>=27+(layout.w-44)/2)?1:0;
        int row=(pt.y-layout.statusY()-27)/20+5*column;
        if(row<int(lines.size()))return lines[row];
    }
    if(pt.y>=layout.buttonY() && pt.y<layout.buttonY()+36 && pt.x>=20){
        static const char *help[]={
            "Save market data and scanner decisions under Recordings beside stonker.exe. Turn off to monitor without writing a session.",
            "Compare Pullback and Squeeze. Enable Record too for premarket Combined. Trade history shows simulations only. Trade controls broker orders separately.",
            "Send Pullback orders to the connected account. One position at a time via Automation. Includes Record and Shadow. Resets after Start.",
            "Stop new entries and cancel pending buys. Automation continues managing any open broker position.",
            "Open the recording folder for this session.",
            "Monitor qualifying stocks up to Max feeds. Set Record and Shadow before starting. You can start before the dashboard is online. Monitoring continues with this window closed. Stop cancels automatic broker retries."
        };
        int button=(pt.x-20)/layout.buttonStep();
        if(button<6)return help[button];
    }
    return {};
}
void StonkerWindow::scrollScan(int pos){
    if(!scanBar)return;
    auto layout=scannerLayout(scanWin);
    int total=int(scanTrades?view.scan.trades.size():scanFrame.alerts.size());
    scanScroll=layout.scroll(pos,total);
    SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL,0,max(0,total-1),
                  UINT(layout.visible()),scanScroll,0};
    SetScrollInfo(scanBar,SB_CTL,&si,TRUE);
    InvalidateRect(scanWin,nullptr,FALSE);
}
void StonkerWindow::resizeScan(){
    if(!scanBar || IsIconic(scanWin))return;
    auto layout=scannerLayout(scanWin);
    for(int i=0;i<16;++i){
        bool input=i<11;
        int step=input?layout.inputStep():layout.buttonStep();
        MoveWindow(GetDlgItem(scanWin,400+i),20+step*(input?i:i-11+(i>=13)),input?73:layout.buttonY(),
                   step-(input?12:10),input?28:36,TRUE);
    }
    MoveWindow(GetDlgItem(scanWin,417),20+2*layout.buttonStep(),layout.buttonY(),layout.buttonStep()-10,36,TRUE);
    MoveWindow(GetDlgItem(scanWin,416),layout.w-174,105,154,24,TRUE);
    int width=GetSystemMetrics(SM_CXVSCROLL);
    MoveWindow(scanBar,layout.w-16-width,layout.hodRows,width,layout.bottom()-layout.hodRows,TRUE);
    scrollScan(scanScroll);
}
static const char *scanKeys[]={"rank","min","max","floatM","rvol","minVolM","gain","hodSec","news","maxFeeds","stopET"};
static const char *scanDefaults[]={"5","2","20","10","5","0","10","60","0","4",""};
static string scanValue(HWND h,int i){
    char b[40]{};
    GetDlgItemTextA(h,400+i,b,sizeof b);
    return b;
}
static scanner::Filters scanRules(HWND h){
    double v[10]{};
    scanner::Filters f;
    f.rank=0;
    for(int i=0;i<10;++i){
        auto s=scanValue(h,i);
        char *end=nullptr;
        v[i]=strtod(s.c_str(),&end);
        if(s.empty()||*end||!isfinite(v[i])||v[i]<0||v[i]>1e8||
           ((i==0||i>=7)&&v[i]!=floor(v[i])))return f;
    }
    if(v[8]>1)return f;
    f.minVolume=v[5]*1e6;
    f.stopMinute=scanner::Filters::parseStop(scanValue(h,10));
    f.rank=int(v[0]); f.low=v[1]; f.high=v[2]; f.shares=v[3]*1e6;
    f.relative=v[4]; f.gain=v[6]; f.window=int(v[7]); f.hod=f.window>0; f.news=v[8]>0; f.maxFeeds=int(v[9]);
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
        RECT r{0,0,1100,754};
        DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
        AdjustWindowRect(&r,style,FALSE);
        scanWin=CreateWindowA(wc.lpszClassName,"stonker   /   Scanner",style,CW_USEDEFAULT,CW_USEDEFAULT,
            r.right-r.left,r.bottom-r.top,nullptr,nullptr,wc.hInstance,this);
        if(!scanWin)return;
        for(int i=0;i<16;++i){
            bool edit=i<11;
            const char *buttons[]={"Record: Off","Shadow: Off","Stop","Open folder","Start monitoring"};
            auto title=edit?readIni(string("scanner.")+scanKeys[i],scanDefaults[i]):string(buttons[i-11]);
            // Move the former five-feed default to four once. Respect later edits.
            if(i==9 && title=="5" && readIni("scanner.lightWatch","0")=="0")title="4";
            auto child=CreateWindowA(edit?"EDIT":"BUTTON",title.c_str(),
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|(edit?WS_BORDER|ES_AUTOHSCROLL:BS_OWNERDRAW),
                edit?20+114*i:20+182*(i-11),edit?73:673,edit?102:172,edit?28:36,
                scanWin,(HMENU)(INT_PTR)(400+i),wc.hInstance,nullptr);
            SendMessage(child,WM_SETFONT,(WPARAM)fonts[1],0);
            if(edit)SendMessage(child,EM_SETLIMITTEXT,12,0);
        }
        auto trade=CreateWindowA("BUTTON","Trade OFF",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            0,0,154,36,scanWin,(HMENU)(INT_PTR)417,wc.hInstance,nullptr);
        SendMessage(trade,WM_SETFONT,(WPARAM)fonts[1],0);
        scanTrade=false;
        auto history=CreateWindowA("BUTTON","Trade history",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            0,0,154,24,scanWin,(HMENU)(INT_PTR)416,wc.hInstance,nullptr);
        SendMessage(history,WM_SETFONT,(WPARAM)fonts[1],0);
        scanBar=CreateWindowA("SCROLLBAR","",WS_CHILD|WS_VISIBLE|SBS_VERT,0,0,0,0,
                              scanWin,(HMENU)(INT_PTR)420,wc.hInstance,nullptr);
        resizeScan();
        scanRecord=readIni("scanner.record","0")=="1";
        scanShadow=readIni("scanner.shadow","0")=="1";
        SetTimer(scanWin,1,200,nullptr);
    }
    ShowWindow(scanWin,IsIconic(scanWin)?SW_RESTORE:SW_SHOW);
    pollScan();
    SetForegroundWindow(scanWin);
}
void StonkerWindow::scanAction(int id){
    if(id==416){
        scanTrades=!scanTrades;
        SetDlgItemTextA(scanWin,416,scanTrades?"HOD alerts":"Trade history");
        scrollScan(0);
        return;
    }
    if(id==413){submit(Command(Op::ScanStop));return;}
    if(id==414){recAction(103);return;}
    if(view.scan.active)return;
    if(id==417){scanTrade=!scanTrade;pollScan();return;}
    if(id==411 || id==412){
        if(scanTrade)return;
        bool &flag=id==411?scanRecord:scanShadow;
        flag=!flag;
        pollScan();
        return;
    }
    if(id!=415 || !e.ready() || view.recordingInfo.busy)return;
    Command c(Op::ScanStart);
    c.scan.filters=scanRules(scanWin);
    if(!c.scan.filters.valid())return;
    for(int i=0;i<11;++i)saveIni(string("scanner.")+scanKeys[i],scanValue(scanWin,i));
    c.scan.frame=scanFrame;
    c.scan.trade=scanTrade;
    c.scan.record=scanTrade||scanRecord;
    c.scan.shadow=scanTrade||scanShadow;
    saveIni("scanner.lightWatch","1");
    saveIni("scanner.record",scanRecord?"1":"0");
    saveIni("scanner.shadow",scanShadow?"1":"0");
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
    if(c.scan.trade){
        auto session=view.session;
        c.account=e.account;
        c.live=e.live;
        c.route=routeChoice;
        string details=string("Send ")+(c.live?"LIVE":"PAPER")+" Pullback orders on "+c.account+
            " via "+c.route+"?\n"+(c.config.stopAfterTrade?"Stop entries after one order attempt.":
            "Continue taking signals, one broker position at a time.")+
            "\nRisk $"+fmt(c.config.v[autom::krisk])+" / Daily loss cap $"+fmt(c.config.v[autom::kloss])+
            "\nShadow comparisons run separately. Stops are managed by stonker.";
        if(MessageBoxA(scanWin,details.c_str(),"Start Scanner trading",MB_YESNO|MB_DEFBUTTON2|
            (c.live?MB_ICONWARNING:MB_ICONQUESTION))!=IDYES)return;
        if(view.session!=session || e.live!=c.live || e.account!=c.account || !e.ready())return;
        c.pressed=GetTickCount64();
        scanTrade=false;
    }
    submit(std::move(c));
}
void StonkerWindow::pollScan(){
    static scanner::Bridge bridge;
    auto wall=scanner::epochMs();
    auto count=scanFrame.alerts.size();
    scanFrame=scanner::parse(bridge.read(),wall);
    scanner::applyHistory(scanFrame,scanObserved);
    if(scanTrades || count!=scanFrame.alerts.size())scrollScan(scanScroll);
    const auto &status=view.scan;
    if(status.active){
        Command c(Op::ScanUpdate);
        c.scan.frame=scanFrame;
        c.session=view.session;
        service.channel.push(std::move(c)); // A dropped heartbeat expires without affecting the main ticket.
    }
    if(!IsWindowVisible(scanWin))return;
    for(int i=0;i<11;++i)EnableWindow(GetDlgItem(scanWin,400+i),!status.active);
    bool ready=!status.active&&!view.recordingInfo.busy&&e.ready()&&scanRules(scanWin).valid();
    auto toggle=[&](int id,string title,bool on){
        HWND h=GetDlgItem(scanWin,id);
        title+=on?"   ON":"   OFF";
        char before[48]{}; GetWindowTextA(h,before,sizeof before);
        if(before!=title)SetWindowTextA(h,title.c_str());
        EnableWindow(h,!status.active);
    };
    bool trade=status.active?status.trading:scanTrade;
    toggle(411,"Record",status.active?status.recording:scanRecord||trade);
    toggle(412,"Shadow",status.active?status.shadow:scanShadow||trade);
    toggle(417,trade?(e.live?"Trade LIVE":"Trade Paper"):"Trade",trade);
    if(trade){
        EnableWindow(GetDlgItem(scanWin,411),FALSE);
        EnableWindow(GetDlgItem(scanWin,412),FALSE);
        ready=ready && !e.automation.active && !service.channel.automating;
    }
    SetDlgItemTextA(scanWin,415,trade?"Start trading":"Start monitoring");
    EnableWindow(GetDlgItem(scanWin,415),ready);
    EnableWindow(GetDlgItem(scanWin,414),!view.recordingInfo.folder.empty());
    EnableWindow(GetDlgItem(scanWin,413),status.active);
    InvalidateRect(scanWin,nullptr,FALSE);
}
void StonkerWindow::paintScan(){
    PAINTSTRUCT ps{};
    HDC out=BeginPaint(scanWin,&ps),prev=dc;
    dc=CreateCompatibleDC(out);
    auto layout=scannerLayout(scanWin);
    const int width=layout.w,height=layout.h,rows=layout.visible(),rh=layout.rowHeight();
    const int gain=layout.gainY(),statusY=layout.statusY();
    auto bitmap=CreateCompatibleBitmap(out,width,height);
    auto old=SelectObject(dc,bitmap);
    SetBkMode(dc,TRANSPARENT);
    box(0,0,width,height,bg);
    const auto &st=view.scan;
    auto rules=scanRules(scanWin);
    auto now=scanner::epochMs();
    bool online=scanFrame.fresh(now);
    label(20,10,210,34,"Scanner",white,3);
    label(220,10,411,34,online?"Firefox connected":"Waiting for dashboard",online?mint:gold,1);
    string mode=st.active?string("Monitoring")+(st.recording?" + Record":"")+(st.shadow?" + Shadow":""):"Preview";
    bool sending=st.active?st.trading:scanTrade;
    if(sending || !st.brokerSymbol.empty())
        mode=string(sending?"Trade ":"Exits only ")+(e.live?"LIVE  ":"Paper  ")+e.account+"   /   Record + Shadow";
    label(435,10,width-455,34,mode,sending&&e.live?red:mint,1,DT_RIGHT);
    const char *names[]={"Top N","Min $","Max $","Float M","Min RVOL","Min Vol M","Gain %","HOD sec","News 0/1","Max feeds","Stop ET"};
    for(int i=0;i<11;++i)label(20+layout.inputStep()*i,45,layout.inputStep()-6,26,names[i],muted,0);
    bool missingVolumeFeed=online && !scanFrame.hasVolume && rules.minVolume>0;
    auto selected=scanner::select(scanFrame,rules,now,st.pinned,scanner::reservations(e,scanFrame,&st),st.bands);
    auto chosen=[&](const string &name){
        return find(selected.begin(),selected.end(),name)!=selected.end();
    };
    auto watching=[&](const string &name){
        if(st.active && view.recordingInfo.running)
            for(const auto &f:view.recordingInfo.feeds)if(f.symbol==name)return true;
        return false;
    };
    auto row=[&](int y,const int *x,const string *values,int n,COLORREF accent,bool heading=false){
        for(int j=0;j<n;++j)
            label(layout.column(x[j]),y,layout.column(x[j+1])-layout.column(x[j])-4,heading?22:rh,values[j],heading?muted:j==n-1?accent:white,heading?0:1);
    };
    if(scanTrades){
        int cell=(width-200)/(st.combinedEnabled?3:2);
        auto result=[&](int index,string name,int count,double net,int unfinished){
            string line=name+"   "+to_string(count)+" closed   "+autom::money(net);
            if(unfinished)line+="  *"+to_string(unfinished);
            label(20+index*cell,layout.hodTitle,cell-6,26,line,net<0?red:mint,1);
        };
        result(0,"Pullback",st.pullbackCount(),st.net,st.unfinished);
        result(1,"Squeeze",st.squeeze.trades,st.squeeze.net,st.squeezeUnfinished);
        if(st.combinedEnabled)result(2,"Combined",st.combined.trades,st.combined.net,st.combinedUnfinished);
        const int x[]={23,201,292,383,464,537,650,763,892};
        const string h[]={"Strategy","Buy ET","Sell ET","Ticker","Shares","Avg buy","Avg sell","Net"};
        row(layout.hodHeader,x,h,8,muted,true);
        if(st.trades.empty())label(23,layout.hodRows,width-60,rh,"No closed trades this session",muted,1);
        for(int j=0;j<rows && j+scanScroll<int(st.trades.size());++j){
            const auto &t=st.trades[st.trades.size()-1-j-scanScroll];
            string v[]={t.strategy(),scanner::timeET(t.entered),scanner::timeET(t.exited),t.symbol,to_string(t.shares),
                        fmt(t.entry,4),fmt(t.exit,4),autom::money(t.net)};
            int y=layout.hodRows+rh*j;
            if(!(j%2))box(16,y,width-54,rh,panel);
            row(y,x,v,8,t.net<0?red:mint);
        }
    }else{
    label(20,layout.hodTitle,365,26,"High of Day Momentum",mint,2);
    const auto &alerts=scanFrame.alerts;
    int total=int(alerts.size());

    string detail=!online?"Waiting for dashboard":!scanFrame.hasAlerts?"Update Firefox extension to 0.4":
        !total?"Waiting for alerts":to_string(scanScroll+1)+"-"+to_string(min(total,scanScroll+rows))+" of "+to_string(total);
    label(376,layout.hodTitle,width-566,26,detail,muted,0,DT_RIGHT);
    const int ax[]={23,119,215,286,370,464,568,892};
    const string ah[]={"Time ET","Ticker","Rank","Price","Daily RVOL","Float M","HOD decision"};
    row(layout.hodHeader,ax,ah,7,muted,true);
    for(int j=0;j<rows && j+scanScroll<total;++j){
        auto &a=alerts[j+scanScroll];
        char clock[20];
        snprintf(clock,sizeof clock,"%02d:%02d:%02d",a.secondsET/3600,a.secondsET/60%60,a.secondsET%60);
        auto current=find_if(scanFrame.rows.begin(),scanFrame.rows.end(),[&](const auto &r){return a.symbol==r.symbol;});
        string reason;
        if(a.kind==0&&!scanner::recent(a,rules,now))reason="History";
        else if(a.kind==2)reason="Late / ignored";
        else if(!scanner::recent(a,rules,now))reason="Expired";
        else if(current==scanFrame.rows.end())reason="Outside top 10";
        else if(auto use=scanner::reservation(e,a.symbol,&st);!use.empty())reason=use;
        else if(st.skipped(a.symbol))reason="Skipped";
        else if(auto fail=rules.explain(*current);!fail.empty())reason="Now: "+fail;
        else if(!scanner::recent(*current,rules,now))reason="No active HOD priority";
        else reason=watching(a.symbol)?"Monitoring":chosen(a.symbol)?"Priority":st.active && online?"Light watch":"Waitlist";
        if(!a.kind && a.alert && scanner::recent(a,rules,now))reason+=" (history)";
        string av[]={clock,a.symbol,a.rank?to_string(a.rank):"--",fmt(a.price),a.relative<0?"--":fmt(a.relative),a.shares>0?fmt(a.shares/1e6):"--",reason};
        int y=layout.hodRows+rh*j;
        if(!(j%2))box(16,y,width-32,rh,panel);
        row(y,ax,av,7,reason=="Priority"||reason=="Monitoring"?mint:muted);
    }
    }
    label(20,gain,330,26,"Top Gainers",mint,2);
    label(370,gain,width-390,26,"Up to "+to_string(rules.maxFeeds)+" full feeds",muted,0,DT_RIGHT);
    const int gx[]={23,55,132,207,278,352,426,518,576,656,870};
    const string gh[]={"#","Ticker","Gain %","Price","Float M","Vol M","Daily RVOL","News","Last HOD","Selection"};
    row(gain+26,gx,gh,10,muted,true);
    label(layout.column(870),gain+26,layout.column(924)-layout.column(870),22,"Skip",muted,0,DT_CENTER);
    paintedGainers.fill(string{});
    for(const auto &r:scanFrame.rows){
        if(r.rank<1 || r.rank>10)continue;
        paintedGainers[r.rank-1]=r.symbol;
        bool priority=scanner::recent(r,rules,now);
        string reason=scanner::reservation(e,r.symbol,&st);
        if(reason.empty())reason=rules.explain(r);
        if(watching(r.symbol)){
            bool held=find(st.pinned.begin(),st.pinned.end(),r.symbol)!=st.pinned.end();
            reason=held?"Managing trade":!online?"Dashboard stale":!rules.hod?"Monitoring":
                priority?"HOD   "+to_string((r.alert+rules.window*1000LL-now+999)/1000)+"s left":"Waiting for HOD";
        }
        else if(reason.empty())reason=chosen(r.symbol)?(priority?"Priority":"Warm-up"):st.active && online?"Light watch":"Waitlist";
        bool skip=st.skipped(r.symbol);
        if(skip)reason=watching(r.symbol)?"Skipped / exits only":"Skipped";
        string vals[]={to_string(r.rank),r.symbol,fmt(r.gain),price(r.price),r.shares>0?fmt(r.shares/1e6):"--",
            r.volume>=0?fmt(r.volume/1e6,3):"--",r.relative>=0?fmt(r.relative):"--",r.news?"Yes":"--",
            r.alert?to_string(max<int64_t>(0,now-r.alert)/1000)+"s":"--",reason};
        int y=gain+48+rh*(r.rank-1);
        if(r.rank%2)box(16,y,width-32,rh,panel);
        row(y,gx,vals,10,skip?gold:st.restricted.count(r.symbol)?red:chosen(r.symbol)?mint:muted);
        int x=(layout.column(870)+layout.column(924))/2-8,top=y+(rh-16)/2;
        box(x,top,16,16,skip?gold:muted);
        box(x+1,top+1,14,14,skip?gold:field);
        if(skip){
            auto pen=CreatePen(PS_SOLID,2,bg);
            auto oldPen=SelectObject(dc,pen);
            MoveToEx(dc,x+3,top+8,nullptr);LineTo(dc,x+7,top+12);LineTo(dc,x+13,top+4);
            SelectObject(dc,oldPen);DeleteObject(pen);
        }
    }
    box(16,statusY,width-32,131,panel);
    string msg=st.active?st.message:!e.ready()?"Connect to TWS or Gateway to monitor.":
        view.recordingInfo.busy?"Recorder busy.":st.message.empty()?"Set Record and Shadow independently, then start monitoring.":st.message;
    if(!st.brokerStatus.empty() && (st.active || !st.brokerSymbol.empty()))msg=st.brokerStatus;
    if(!st.active && scanTrade && e.automation.active)msg="Automation busy. Stop it before starting Trade.";
    if(!rules.valid())msg="Check scanner settings. Stop ET accepts 9:30 or 09:30, or leave blank.";
    else if(missingVolumeFeed)msg="Volume unavailable. Update Firefox extension to 0.4.4 or set Min Vol M to 0.";
    bool totals=st.shadow || !st.trades.empty() || st.unfinished || st.squeezeUnfinished || st.combinedUnfinished;
    int right=width-24;
    if(totals){
        auto amount=[&](string name,double net,int unfinished){
            string line=name+" "+autom::money(net)+(unfinished?" *":"");
            int cell=172;
            label(right-cell,statusY+4,cell,24,line,net<0?red:mint,1,DT_RIGHT);
            right-=cell+8;
        };
        if(st.combinedEnabled)amount("Combined",st.combined.net,st.combinedUnfinished);
        amount("Squeeze",st.squeeze.net,st.squeezeUnfinished);
        amount("Pullback",st.net,st.unfinished);
    }
    label(27,statusY+4,right-30,24,msg,!rules.valid()||missingVolumeFeed?gold:white,1);
    int colWidth=(width-44)/(st.lines.size()>5?2:1);
    for(int i=0;i<int(st.lines.size());++i){
        int left=27+(i/5)*colWidth,y=statusY+27+(i%5)*20;
        if(i>=int(st.feedStates.size())){
            label(left,y,colWidth-10,20,st.lines[i],mint,1);
            continue;
        }
        const auto &[sym,state]=st.feedStates[i];
        auto &t=st.totals.at(sym);
        bool compact=colWidth<710;
        int sw=compact?63:100, detail=compact?225:311;
        auto tint=[&](double x){return x<0?red:x>0?mint:muted;};
        label(left,y,sw-3,20,sym,white,1);
        int stats=left+colWidth-detail;
        label(left+sw,y,stats-left-sw-6,20,state,state.find("Waiting for HOD")==0?gold:white,compact?0:1);
        int cw=compact?55:85,nw=compact?86:110;
        label(stats,y,cw,20,to_string(t.trades)+(compact?" tr":t.trades==1?" trade":" trades"),muted,0);
        label(stats+cw,y,nw,20,"Net "+autom::money(t.net),tint(t.net),0);
        label(stats+cw+nw,y,detail-cw-nw-4,20,"Last "+(t.trades?autom::money(t.last):"--"),tint(t.last),0);
    }
    BitBlt(out,0,0,width,height,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);dc=prev;
    EndPaint(scanWin,&ps);
}
LRESULT CALLBACK StonkerWindow::scanProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtr(h,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)l)->lpCreateParams);
    auto p=(StonkerWindow*)GetWindowLongPtr(h,GWLP_USERDATA);
    if(!p)return DefWindowProcA(h,m,w,l);
    switch(m){
        case WM_GETMINMAXINFO:{
            RECT r{0,0,scanui::Layout::minWidth,scanui::Layout::minHeight};
            AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,FALSE);
            ((MINMAXINFO*)l)->ptMinTrackSize={r.right-r.left,r.bottom-r.top};
            return 0;
        }
        case WM_SIZE:if(w!=SIZE_MINIMIZED)p->resizeScan();return 0;
        case WM_CLOSE:p->hideHelp();ShowWindow(h,SW_HIDE);return 0;
        case WM_TIMER:p->pollScan();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:p->paintScan();return 0;
        case WM_COMMAND:if(HIWORD(w)==BN_CLICKED)p->scanAction(LOWORD(w));return 0;
        case WM_LBUTTONDOWN:{
            // Target the symbol the user saw, even if a newer frame is waiting to paint.
            int i=scannerLayout(h).skipRow(short(LOWORD(l)),short(HIWORD(l)));
            if(i>=0 && !p->paintedGainers[i].empty()){
                Command c(Op::ScanSkip);
                c.symbols.push_back(p->paintedGainers[i]);
                p->submit(std::move(c));
            }
            return 0;
        }
        case WM_MOUSEWHEEL:{
            POINT pt{short(LOWORD(l)),short(HIWORD(l))};
            ScreenToClient(h,&pt);
            if(!scannerLayout(h).inTable(pt.x,pt.y))return 0;
            p->scanWheel+=GET_WHEEL_DELTA_WPARAM(w);
            int steps=p->scanWheel/WHEEL_DELTA;
            p->scanWheel%=WHEEL_DELTA;
            if(steps)p->scrollScan(p->scanScroll-steps);
            return 0;
        }
        case WM_VSCROLL:{
            if((HWND)l!=p->scanBar)return 0;
            int pos=p->scanScroll,page=scannerLayout(h).visible();
            switch(LOWORD(w)){
                case SB_LINEUP:--pos;break;
                case SB_LINEDOWN:++pos;break;
                case SB_PAGEUP:pos-=page;break;
                case SB_PAGEDOWN:pos+=page;break;
                case SB_TOP:pos=0;break;
                case SB_BOTTOM:pos=int(p->scanTrades?p->view.scan.trades.size():p->scanFrame.alerts.size());break;
                case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=HIWORD(w);break;
                default:return 0;
            }
            p->scrollScan(pos);
            return 0;
        }
        case WM_DRAWITEM:{
            auto item=(DRAWITEMSTRUCT*)l;
            auto prev=p->dc;
            p->dc=item->hDC;
            SetBkMode(p->dc,TRANSPARENT);
            char title[48]{};
            GetWindowTextA(item->hwndItem,title,sizeof title);
            auto id=item->CtlID;
            bool on=(id==411||id==412||id==417)&&string(title).find(" ON")!=string::npos;
            auto color=on?(id==417&&p->e.live?red:mint):item->itemState&ODS_DISABLED?muted:id==413?red:id==415?mint:white;
            p->box(0,0,item->rcItem.right,item->rcItem.bottom,item->itemState&ODS_SELECTED?line:field);
            p->label(0,0,item->rcItem.right,item->rcItem.bottom,title,color,1,DT_CENTER);
            p->dc=prev;
            return TRUE;
        }
        case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:return recProc(h,m,w,l);
    }
    return DefWindowProcA(h,m,w,l);
}
