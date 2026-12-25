#include "ui/window.hpp"
using namespace autom;
static string numberText(double n) {
    string x = fmt(n, 4);
    while (x.back() == '0')
        x.pop_back();
    if (x.back() == '.')
        x.pop_back();
    return x;
}
void StonkerWindow::resetAuto() {
    autoLoading = true;
    for (int i = 0; i < 40; ++i) {
        if (*autom::fields[i].choices)
            SendMessage(autoFields[i], CB_SETCURSEL, int(autoConfig.v[i]), 0);
        else
            SetWindowTextA(autoFields[i], numberText(autoConfig.v[i]).c_str());
    }
    autoLoading = autoDirty = false;
    autoError.clear();
}
void StonkerWindow::showAuto() {
    if (!autoWin) {
        WNDCLASSA wc{};
        wc.lpfnWndProc = autoProc;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "stonkerAuto";
        wc.hIcon = appIcon(32);
        RegisterClassA(&wc);
        RECT r{0, 0, 658, 548};
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
        AdjustWindowRect(&r, style, FALSE);
        autoWin = CreateWindowA(wc.lpszClassName, "stonker   /   Pullback automation", style,
                                CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, win,
                                nullptr, wc.hInstance, this);
        if (!autoWin) {
            note = "Cannot open automation.";
            return;
        }
        auto control = [&](const char *type, string title, int id, int x, int y, int w, int h,
                           DWORD flags) {
            HWND child = CreateWindowExA(0, type, title.c_str(), WS_CHILD | flags, x, y, w, h, autoWin,
                                         (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            SendMessage(child, WM_SETFONT, (WPARAM)fonts[1], 0);
            return child;
        };
        decisionScroll = control("SCROLLBAR", "", 112, 622, 300, 17, 150, SBS_VERT);
        const char *titles[] = {"Monitor", "Entry",    "Filters",   "Risk", "Exit",    "Start  /  F6",
                                "Buy now", "Exit all", "Take over", "Save", "Discard", "Acknowledge"};
        for (int j = 0; j < 12; j++) {
            int x = j < 5     ? 18 + j * 125
                    : j < 9   ? 18 + (j - 5) * 155
                    : j == 9  ? 365
                    : j == 10 ? 505
                              : 18;
            autoButtons[j] = control("BUTTON", titles[j], 100 + j, x, j < 5 ? 14 : 493,
                                     j < 5 ? 119 : 135, 36, WS_TABSTOP | BS_OWNERDRAW);
        }
        for (int tab = 0; tab < 4; tab++)
            for (int i = tabs[tab]; i < tabs[tab + 1]; ++i) {
                auto f = autom::fields[i];
                int y = 88 + 33 * (i - tabs[tab]);
                autoLabels[i] = control("STATIC", f.title, 300 + i, 25, y, 300, 26, SS_CENTERIMAGE);
                bool choice = *f.choices;
                autoFields[i] = control(
                    choice ? "COMBOBOX" : "EDIT", "", 200 + i, 335, y, 295, choice ? 240 : 25,
                    WS_TABSTOP | (choice ? CBS_DROPDOWNLIST | WS_VSCROLL : ES_AUTOHSCROLL | WS_BORDER));
                if (choice) {
                    istringstream items(f.choices);
                    string item;
                    while (getline(items, item, '|'))
                        SendMessageA(autoFields[i], CB_ADDSTRING, 0, (LPARAM)item.c_str());
                }
                auto saved = readIni("auto." + string(f.name), i == ktimeout ? "" : numberText(f.initial));
                if (!(i == ktimeout ? autoConfig.loadWatch(saved, readIni("auto.timeout", "0"))
                                    : autoConfig.set(i, saved)))
                    autoConfig.v[kmode] = 0;
            }
        resetAuto();
        autoPage(0);
    }
    if (e.automation.active || e.automation.alarm)
        autoPage(0);
    ShowWindow(autoWin, SW_SHOW);
    SetForegroundWindow(autoWin);
}
void StonkerWindow::autoPage(int page) {
    autoTab = page;
    ShowWindow(decisionScroll, page ? SW_HIDE : SW_SHOW);
    for (int i = 0; i < 40; i++) {
        bool visible = page && i >= tabs[page - 1] && i < tabs[page];
        ShowWindow(autoLabels[i], visible ? SW_SHOW : SW_HIDE);
        ShowWindow(autoFields[i], visible ? SW_SHOW : SW_HIDE);
    }
    auto &d = e.automation;
    for (int i = 0; i < 12; i++) {
        bool visible = i < 5 || (page ? i == 9 || i == 10 : i >= 5 && i <= 8);
        if (i == 11)
            visible = !page && !d.active && d.status.find("Unresolved") == 0;
        if (i == 5 && d.status.find("Unresolved") == 0)
            visible = false;
        ShowWindow(autoButtons[i], visible ? SW_SHOW : SW_HIDE);
        EnableWindow(autoButtons[i], i < 5              ? (!d.active || !i)
                                     : i == 6           ? d.active && !d.exposed
                                     : i == 7 || i == 8 ? d.exposed
                                                        : true);
        InvalidateRect(autoButtons[i], nullptr, TRUE);
    }
    SetWindowTextA(autoButtons[5], !d.active   ? "Start  /  F6"
                                   : d.exposed ? "Stop buying"
                                               : "Stop  /  F6");
    InvalidateRect(autoWin, nullptr, FALSE);
}
void StonkerWindow::autoToggle() {
    if (settings)
        return;
    showAuto();
    if (!autoWin)
        return;
    autoPage(0);
    autoError.clear();
    if (e.automation.active || service.channel.automating) {
        submit(Command(Op::Unwatch));
        return;
    }
    if (autoDirty) {
        autoError = "Save or discard your automation edits first.";
        return;
    }
    if (!e.ready() || !e.subscribed || typingTicker || value(0) != e.symbol ||
        e.selection != service.channel.selection.load()) {
        autoError = "Load the ticker and wait for connection first.";
        return;
    }
    const auto expectedSession = view.session;
    const auto expectedSymbol = e.symbol;
    const auto expectedAccount = e.account;
    if (autoConfig.v[kmode] && e.live &&
        MessageBoxA(autoWin,
                    ("Send LIVE orders for " + e.symbol + " on " + e.account + " via " + routeChoice +
                     "?\nStops run only while stonker and its IBKR feeds work.")
                        .c_str(),
                    "Start live automation", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
        return;
    if (view.session != expectedSession || expectedSymbol != e.symbol || expectedAccount != e.account ||
        !e.ready()) {
        autoError = "Connection changed. Review and start again.";
        return;
    }
    Command c(Op::Watch);
    c.directory = ini.substr(0, ini.find_last_of("\\/") + 1);
    c.config = autoConfig;
    c.account = e.account;
    c.live = e.live;
    c.symbol = e.symbol;
    c.route = routeChoice;
    c.pressed = GetTickCount64();
    submit(std::move(c));
}
void StonkerWindow::autoAction(int id) {
    if (id < 100 || id > 111)
        return;
    autoError.clear();
    if (id < 105) {
        autoPage(id - 100);
        return;
    }
    if (id == 105) {
        autoToggle();
        return;
    }
    if (id == 106 || id == 107) {
        Command c(id == 106 ? Op::BuyNow : Op::AutoExit);
        c.pressed = inputTime();
        submit(std::move(c));
        return;
    }
    if (id == 108 || id == 111) {
        if (MessageBoxA(autoWin,
                        id == 108 ? "Disable local management? Existing broker orders remain active. "
                                    "Manage them in TWS."
                                  : "Have you reconciled the account, positions and orders in TWS? The "
                                    "risk reservation will remain charged.",
                        "Manual control", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
            Command c(id == 108 ? Op::Release : Op::Acknowledge);
            c.account = e.account;
            submit(std::move(c));
        }
        return;
    }
    if (id == 110) {
        resetAuto();
        autoPage(0);
        return;
    }
    Config next;
    for (int i = 0; i < 40; i++) {
        auto f = autom::fields[i];
        char raw[100]{};
        GetWindowTextA(autoFields[i], raw, 100);
        if (!next.set(i, *f.choices ? to_string(SendMessage(autoFields[i], CB_GETCURSEL, 0, 0))
                                    : string(raw))) {
            autoError = string(f.title) + " must be " + numberText(f.lo) + " to " + numberText(f.hi) +
                        (f.integer ? " (whole number)" : "");
            return;
        }
    }
    if (!next.valid()) {
        autoError = "Check bar min/max and use at least one candle of run lookback.";
        return;
    }
    for (int i = 0; i < 40; i++)
        if (!WritePrivateProfileStringA("stonker", ("auto." + string(autom::fields[i].name)).c_str(),
                                        numberText(next.v[i]).c_str(), ini.c_str())) {
            autoError = "Cannot save stonker.ini";
            return;
        }
    autoConfig = next;
    resetAuto();
    autoPage(0);
}
void StonkerWindow::scrollDecisions(int top) {
    const auto &log = e.automation.log;
    decisionAnchor = top >= log.bottom() ? 0 : log.total - log.lines->size() + max(0, top) + 1;
    hideHelp();
    InvalidateRect(autoWin, nullptr, FALSE);
}
void StonkerWindow::paintAuto() {
    PAINTSTRUCT ps;
    auto out = BeginPaint(autoWin, &ps);
    auto oldDC = dc;
    dc = CreateCompatibleDC(out);
    auto bmp = CreateCompatibleBitmap(out, 658, 548);
    auto old = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    box(0, 0, 658, 548, bg);
    auto &d = e.automation;
    if (!autoTab) {
        bool shadow = d.active ? d.shadow : !autoConfig.v[kmode];
        label(20, 60, 620, 35,
              (e.symbol.empty() ? "No ticker" : e.symbol) + "   /   " +
                  (shadow   ? "SHADOW"
                   : e.live ? "LIVE"
                            : "PAPER") +
                  "   /   " + routeChoice + "   /   " + to_string(autoConfig.seconds()) + "s",
              shadow   ? blue
              : e.live ? red
                       : gold,
              3);
        box(16, 103, 626, 165, panel, 12);
        label(28, 110, 602, 32, d.status, d.alarm ? red : d.active ? mint : white,
              d.status.size() > 46 ? 1 : 2);
        label(28, 149, 602, 24,
              d.metrics.empty() ? "Extended hours   /   1-minute trend   /   One entry per activation"
                                : d.metrics,
              white, 0);
        label(28, 178, 602, 24, d.filters, muted, 0);
        label(28, 207, 602, 24, d.feed.empty() ? d.plan : d.feed, gold, 0);
        label(28, 235, 602, 24, d.watch.empty() ? d.position : d.watch, mint, 1);
        const auto &log = d.log;
        int top = log.top(decisionAnchor);
        int behind = log.bottom() - top;
        if (!behind)
            decisionAnchor = 0;
        SCROLLINFO si{sizeof(SCROLLINFO), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL,
                      0, max(0, int(log.lines->size()) - 1), 6, top};
        SetScrollInfo(decisionScroll, SB_CTL, &si, TRUE);
        label(20, 275, 300, 22, behind ? "DECISION LOG   /   " + to_string(behind) + " newer"
                                       : "DECISION LOG   /   LOCAL TIME", behind ? gold : muted, 0);
        auto now = GetTickCount64();
        label(325, 275, 307, 22, e.ready() ? e.broker.label(now) : "Offline",
              e.broker.fresh(now) ? mint : gold, 0, DT_RIGHT);
        for (int i = 0; i < 6 && top + i < int(log.lines->size()); ++i) {
            const auto &row = (*log.lines)[top + i];
            auto color = row.find("SIM BUY ") != string::npos ? mint
                       : row.find("SIM SELL ") != string::npos ? gold
                       : top + i + 1 == int(log.lines->size()) ? white : muted;
            label(20, 300 + i * 25, 598, 24, row, color, 5);
        }
    } else {
        const char *help[] = {
            "", "Entry uses trades. Set watch timeout to 0 to keep watching.",
            "MACD 12/26/9 and EMA use completed 1-minute bars. HOD starts at 04:00 ET.",
            "All sizing modes enforce risk, value and share caps. Stops run locally.",
            "R = fill minus initial stop. Trailing starts after the first scale-out."};
        label(20, 53, 620, 30, help[autoTab], blue, 0);
    }
    label(20, 454, 620, 30,
          !autoError.empty() ? autoError
          : autoDirty        ? "Unsaved changes"
          : autoTab          ? "Save applies to all automation tabs."
                             : "Local stops need live data. Session exit starts at 19:59:45 ET.",
          autoError.empty() ? gold : red, 0);
    BitBlt(out, 0, 0, 658, 548, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    dc = oldDC;
    EndPaint(autoWin, &ps);
}
LRESULT CALLBACK StonkerWindow::autoProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE)
        SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    auto p = (StonkerWindow *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (!p)
        return DefWindowProcA(h, m, w, l);
    switch (m) {
    case WM_MOUSEWHEEL: {
        POINT pt{short(LOWORD(l)), short(HIWORD(l))};
        ScreenToClient(h, &pt);
        if (!p->autoTab && pt.x >= 16 && pt.x < 642 && pt.y >= 275 && pt.y < 450) {
            p->autoWheel += GET_WHEEL_DELTA_WPARAM(w);
            int steps = p->autoWheel / WHEEL_DELTA;
            p->autoWheel %= WHEEL_DELTA;
            if (steps)
                p->scrollDecisions(p->e.automation.log.top(p->decisionAnchor) - steps * 3);
        }
        return 0;
    }
    case WM_VSCROLL: {
        if ((HWND)l != p->decisionScroll)
            return 0;
        const auto &log = p->e.automation.log;
        int top = log.top(p->decisionAnchor);
        switch (LOWORD(w)) {
        case SB_LINEUP: --top; break;
        case SB_LINEDOWN: ++top; break;
        case SB_PAGEUP: top -= 6; break;
        case SB_PAGEDOWN: top += 6; break;
        case SB_TOP: top = 0; break;
        case SB_BOTTOM: top = log.bottom(); break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: top = HIWORD(w); break;
        default: return 0;
        }
        p->scrollDecisions(top);
        return 0;
    }
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_PAINT:
        p->paintAuto();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM: {
        auto item = (DRAWITEMSTRUCT *)l;
        auto old = p->dc;
        p->dc = item->hDC;
        SetBkMode(p->dc, TRANSPARENT);
        char title[80]{};
        GetWindowTextA(item->hwndItem, title, 80);
        int width = item->rcItem.right;
        bool focus =
            item->CtlID == unsigned(100 + p->autoTab) || item->itemState & (ODS_SELECTED | ODS_FOCUS);
        p->box(0, 0, width, 36, focus ? line : field);
        p->label(0, 0, width, 36, title,
                 item->itemState & ODS_DISABLED ? muted
                 : item->CtlID == 107           ? red
                 : focus                        ? mint
                                                : white,
                 1, DT_CENTER);
        p->dc = old;
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        auto dc = (HDC)w;
        SetTextColor(dc, white);
        SetBkColor(dc, m == WM_CTLCOLORSTATIC ? bg : field);
        SetDCBrushColor(dc, m == WM_CTLCOLORSTATIC ? bg : field);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDCANCEL) {
            ShowWindow(h, SW_HIDE);
            return 0;
        }
        if (LOWORD(w) >= 200 && !p->autoLoading &&
            (HIWORD(w) == EN_CHANGE || HIWORD(w) == CBN_SELCHANGE))
            p->autoDirty = true;
        if (!HIWORD(w))
            p->autoAction(LOWORD(w));
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
