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
    for (int i = 0; i < autom::fieldCount; ++i) {
        if (autoUnits[i])
            SendMessage(autoUnits[i], CB_SETCURSEL, autoConfig.percent[i], 0);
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
        RECT r{0, 0, autoWidth, autoHeight};
        DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        AdjustWindowRect(&r, style, FALSE);
        autoWin = CreateWindowA(wc.lpszClassName, "stonker   /   Pullback automation", style,
                                CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                nullptr, nullptr, wc.hInstance, this);
        if (!autoWin) {
            note = "Cannot open automation.";
            return;
        }
        wc.lpfnWndProc = autoPaneProc;
        wc.lpszClassName = "stonkerAutoPane";
        RegisterClassA(&wc);
        autoViewport = CreateWindowExA(WS_EX_CONTROLPARENT, wc.lpszClassName, "",
            WS_CHILD | WS_CLIPCHILDREN | WS_VSCROLL, 0, 0, 1, 1, autoWin, nullptr, wc.hInstance, this);
        autoSheet = CreateWindowExA(WS_EX_CONTROLPARENT, wc.lpszClassName, "",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 1, 1, autoViewport, nullptr, wc.hInstance, this);
        if (!autoViewport || !autoSheet) {
            DestroyWindow(autoWin);
            autoWin = nullptr;
            note = "Cannot open automation settings.";
            return;
        }
        auto control = [&](const char *type, string title, int id, int x, int y, int w, int h,
                           DWORD flags) {
            HWND child = CreateWindowExA(0, type, title.c_str(), WS_CHILD | flags, x, y, w, h, id >= 200 ? autoSheet : autoWin,
                                         (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            SendMessage(child, WM_SETFONT, (WPARAM)fonts[1], 0);
            return child;
        };
        autoTicker = control("EDIT", "", 115, 20, 62, 158, 31,
                             ES_UPPERCASE | ES_AUTOHSCROLL | WS_TABSTOP | WS_BORDER);
        SendMessage(autoTicker, WM_SETFONT, (WPARAM)fonts[2], 0);
        SendMessage(autoTicker, EM_SETLIMITTEXT, 12, 0);
        autoList = makeTickerList(autoWin);
        syncAutoTicker();
        decisionScroll = control("SCROLLBAR", "", 112, 622, 300, 17, 150, SBS_VERT);
        for (int i = 0; i < 2; ++i)
            logTabs[i] = control("BUTTON", i ? "Executions" : "Decisions", 113 + i, 18 + 126 * i, 391,
                                 120, 36, WS_TABSTOP | BS_OWNERDRAW);
        const char *titles[] = {"Monitor", "Entry",    "Filters",   "Risk", "Exit",    "Start",
                                "Buy now", "Exit all", "Take over", "Save", "Discard", "Acknowledge", "Shadow"};
        // Preserve existing command IDs. The new tab follows Exit in keyboard order.
        for (int j : {0, 1, 2, 3, 4, 12, 5, 6, 7, 8, 9, 10, 11})
            autoButtons[j] = control("BUTTON", titles[j], j == 12 ? autoLayout::shadowId : 100 + j,
                                     0, 0, 1, 36, WS_TABSTOP | BS_OWNERDRAW);
        for (const auto &group : autoLayout::groups)
            for (int k = 0; k < group.count; ++k) {
                int i = group.members[k];
                auto f = autom::fields[i];
                int y = autoLayout::layout.y[i];
                autoLabels[i] = control("STATIC", f.title, 300 + i, 25, y, 300, 26, SS_CENTERIMAGE);
                autoValues[i] = control("STATIC", "", 500 + i, 335, y, 295, 26, SS_CENTERIMAGE);
                bool choice = *f.choices;
                if (Config::allowance(i)) {
                    autoUnits[i] = control("COMBOBOX", "", 400 + i, 531, y, 99, 110,
                                           WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL);
                    for (auto unit : {"Cents", "%"})
                        SendMessageA(autoUnits[i], CB_ADDSTRING, 0, (LPARAM)unit);
                }
                autoFields[i] = control(
                    choice ? "COMBOBOX" : "EDIT", "", 200 + i, 335, y, autoUnits[i] ? 188 : 295,
                    choice ? 240 : 25,
                    WS_TABSTOP | (choice ? CBS_DROPDOWNLIST | WS_VSCROLL : ES_AUTOHSCROLL | WS_BORDER));
                if (choice) {
                    istringstream items(f.choices);
                    string item;
                    while (getline(items, item, '|'))
                        SendMessageA(autoFields[i], CB_ADDSTRING, 0, (LPARAM)item.c_str());
                }
                auto saved =
                    readIni("auto." + string(f.name), i == ktimeout ? "" : numberText(f.initial));
                if (!(i == ktimeout ? autoConfig.loadWatch(saved, readIni("auto.timeout", "0"))
                                    : autoConfig.set(i, saved)))
                    autoConfig.v[kmode] = 0;
            }
        layoutAuto();
        resetAuto();
        autoPage(0);
    }
    if (e.automation.active || e.automation.alarm)
        autoPage(0);
    ShowWindow(autoWin, IsIconic(autoWin) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(autoWin);
}
void StonkerWindow::syncAutoTicker() {
    if (!autoTicker || autoEditing)
        return;
    syncingAutoTicker = true;
    SetWindowTextA(autoTicker, (e.automation.active ? e.autoMarket().symbol : lastTicker).c_str());
    syncingAutoTicker = false;
    InvalidateRect(autoWin, nullptr, FALSE);
}
void StonkerWindow::finishAutoTicker(bool commit) {
    if (!commit || !autoEditing) {
        hideList();
        if (autoEditing)
            revertTicker();
        SetFocus(autoWin);
        return;
    }
    char raw[32]{};
    GetWindowTextA(autoTicker, raw, sizeof raw);
    loadTicker(upper(raw), true);
}
void StonkerWindow::autoPage(int page) {
    if ((page || e.automation.active) && (autoEditing || (suggestions == autoList && !choices.empty())))
        revertTicker();
    if (autoTab != page) {
        hideHelp();
        autoSettingsWheel = 0;
    }
    autoTab = page;
    ShowWindow(autoViewport, SW_HIDE);
    ShowWindow(autoTicker, page ? SW_HIDE : SW_SHOW);
    SendMessage(autoTicker, EM_SETREADONLY, e.automation.active, 0);
    for (auto tab : logTabs)
        ShowWindow(tab, page ? SW_HIDE : SW_SHOW);
    ShowWindow(decisionScroll, page ? SW_HIDE : SW_SHOW);
    for (int i = 0; i < autom::fieldCount; i++) {
        bool visible = page == autoLayout::layout.page[i];
        const bool readOnly = e.automation.active;
        if (visible && readOnly) {
            const auto &cfg = e.automation.activeConfig;
            const auto &f = autom::fields[i];
            string value = numberText(cfg.v[i]);
            if (*f.choices) {
                istringstream items(f.choices);
                for (int j = 0; j <= int(cfg.v[i]); ++j)
                    getline(items, value, '|');
            } else if (Config::allowance(i))
                value += cfg.percent[i] ? "%" : " cents";
            SetWindowTextA(autoValues[i], value.c_str());
        }
        if (autoUnits[i])
            ShowWindow(autoUnits[i], visible && !readOnly ? SW_SHOW : SW_HIDE);
        ShowWindow(autoLabels[i], visible ? SW_SHOW : SW_HIDE);
        ShowWindow(autoFields[i], visible && !readOnly ? SW_SHOW : SW_HIDE);
        ShowWindow(autoValues[i], visible && readOnly ? SW_SHOW : SW_HIDE);
    }
    auto &d = e.automation;
    if (page) {
        scrollAutoSettings(autoScroll[page]);
        ShowWindow(autoViewport, SW_SHOWNOACTIVATE);
    }
    for (int i = 0; i < 13; i++) {
        bool visible = i == 12 || i < 5 || (page ? !d.active && (i == 9 || i == 10) : i >= 5 && i <= 8);
        if (i == 11)
            visible = !page && !d.active && d.status.find("Unresolved") == 0;
        if (i == 5 && d.status.find("Unresolved") == 0)
            visible = false;
        ShowWindow(autoButtons[i], visible ? SW_SHOW : SW_HIDE);
        EnableWindow(autoButtons[i], i == 12 || i < 5              ? true
                                     : i == 6           ? d.active && !d.exposed && !d.pendingBuy
                                     : i == 7 || i == 8 ? d.exposed
                                                        : true);
        InvalidateRect(autoButtons[i], nullptr, TRUE);
    }
    SetWindowTextA(autoButtons[5], !d.active ? "Start" : d.exposed ? "Stop buying" : "Stop");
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
                     (prefs.stopAfterTrade ? "?\nStop after one trade." :
                       "?\nContinue placing trades on this ticker until stopped or a limit is reached.") +
                     "\nFee estimate for sizing and exits: " + numberText(autoConfig.v[kfeeCents]) +
                     "c/share per side, $" + numberText(autoConfig.v[kfeeMin]) + " minimum per order." +
                     "\nStops run only while stonker and its IBKR feeds work.")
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
    c.config.stopAfterTrade = prefs.stopAfterTrade;
    c.account = e.account;
    c.live = e.live;
    c.symbol = e.symbol;
    c.route = routeChoice;
    c.pressed = GetTickCount64();
    submit(std::move(c));
}
void StonkerWindow::autoAction(int id) {
    if (id == 113 || id == 114) {
        logTab = id - 113;
        autoWheel = 0;
        hideHelp();
        for (auto tab : logTabs)
            InvalidateRect(tab, nullptr, FALSE);
        return;
    }
    if (id == autoLayout::shadowId) {
        autoError.clear();
        autoPage(autoLayout::Shadow);
        return;
    }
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
    if (e.automation.active || service.channel.automating)
        return;
    if (id == 110) {
        resetAuto();
        autoPage(0);
        return;
    }
    Config next;
    for (int i = 0; i < autom::fieldCount; i++) {
        auto f = autom::fields[i];
        char raw[100]{};
        GetWindowTextA(autoFields[i], raw, 100);
        bool pct = autoUnits[i] && SendMessage(autoUnits[i], CB_GETCURSEL, 0, 0) == 1;
        string input(raw);
        if (autoUnits[i] && input.find('%') != string::npos) {
            revealAutoField(i);
            autoError = "Enter a number and choose the unit in the dropdown.";
            return;
        }
        if (autoUnits[i] && (input.find_first_not_of("0123456789.") != string::npos ||
                             (input.find('.') != string::npos && input.size() - input.find('.') > 5))) {
            revealAutoField(i);
            autoError = string(f.title) + " accepts up to four decimal places.";
            return;
        }
        if (!next.set(i, *f.choices ? to_string(SendMessage(autoFields[i], CB_GETCURSEL, 0, 0))
                                    : string(raw) + (pct ? "%" : ""))) {
            revealAutoField(i);
            if (pct) {
                autoError = string(f.title) + " must be at least 0% and below 100%.";
                return;
            }
            autoError = string(f.title) + " must be " + numberText(f.lo) + " to " + numberText(f.hi) +
                        (f.integer ? " (whole number)" : "");
            return;
        }
    }
    if (!next.valid()) {
        revealAutoField(next.v[kminBars] > next.v[kmaxBars] ? kminBars : klook);
        autoError = "Check bar min/max and use at least one candle of run lookback.";
        return;
    }
    for (int i = 0; i < autom::fieldCount; i++)
        if (!WritePrivateProfileStringA("stonker", ("auto." + string(autom::fields[i].name)).c_str(),
                                        (numberText(next.v[i]) + (next.percent[i] ? "%" : "")).c_str(),
                                        ini.c_str())) {
            autoError = "Cannot save stonker.ini";
            return;
        }
    autoConfig = next;
    resetAuto();
    autoPage(0);
}
int StonkerWindow::autoMode() const {
    return e.automation.active ? e.automation.mode : !autoConfig.v[kmode] ? 0 : e.live ? 2 : 1;
}
const DecisionLog &StonkerWindow::currentLog() const {
    return logTab ? e.automation.sessions[autoMode()].fills : e.automation.log;
}
uint64_t &StonkerWindow::logAnchor() { return logAnchors[logTab ? autoMode() + 1 : 0]; }
void StonkerWindow::layoutAuto() {
    if (!autoWin || !autoButtons[0] || IsIconic(autoWin))
        return;
    RECT r{};
    GetClientRect(autoWin, &r);
    autoWidth = r.right;
    autoHeight = r.bottom;
    logRows = max(1, (autoHeight - 92 - logY) / 25);
    MoveWindow(decisionScroll, autoWidth - 36, logY, 17, logRows * 25, TRUE);
    MoveWindow(autoViewport, 0, 56, autoWidth, autoHeight - 152, TRUE);
    if (autoTab)
        scrollAutoSettings(autoScroll[autoTab]);
    for (int j = 0; j < 13; ++j) {
        bool tab = j < 5 || j == 12;
        int n = tab ? autoLayout::pageCount : 4;
        int k = j == 12 ? 5 : j < 5 ? j : j <= 8 ? j - 5 : j == 11 ? 0 : j - 7;
        int w = (autoWidth - 30) / n;
        MoveWindow(autoButtons[j], 18 + k * w, tab ? 14 : autoHeight - 55, w - 6, 36, TRUE);
    }
    InvalidateRect(autoWin, nullptr, FALSE);
}
void StonkerWindow::scrollDecisions(int top) {
    const auto &log = currentLog();
    logAnchor() = top >= log.bottom(logRows) ? 0 : log.total - log.lines->size() + max(0, top) + 1;
    hideHelp();
    InvalidateRect(autoWin, nullptr, FALSE);
}
void StonkerWindow::paintAuto() {
    PAINTSTRUCT ps;
    auto out = BeginPaint(autoWin, &ps);
    auto oldDC = dc;
    dc = CreateCompatibleDC(out);
    auto bmp = CreateCompatibleBitmap(out, autoWidth, autoHeight);
    auto old = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    box(0, 0, autoWidth, autoHeight, bg);
    auto &d = e.automation;
    if (!autoTab) {
        bool shadow = d.active ? d.shadow : !autoConfig.v[kmode];
        label(191, 60, autoWidth - 211, 35,
              string(shadow   ? "SHADOW"
                     : e.live ? "LIVE"
                              : "PAPER") +
                  "   /   " + routeChoice + "   /   " + to_string(autoConfig.seconds()) + "s" +
                  ((d.active ? d.stopAfterTrade : prefs.stopAfterTrade) ? "   /   One trade" : "   /   Continuous"),
              shadow   ? blue
              : e.live ? red
                       : gold,
              3);
        box(16, 103, autoWidth - 32, 165, panel, 12);
        label(28, 110, autoWidth - 56, 32, d.status,
              d.alarm    ? red
              : d.active ? mint
                         : white,
              d.status.size() > 46 ? 1 : 2);
        label(28, 149, autoWidth - 56, 24,
              d.metrics.empty() ? "Extended hours   /   1-minute trend   /   Waiting for history"
                                : d.metrics,
              white, 0);
        label(28, 178, autoWidth - 56, 24, d.filters, muted, 0);
        label(28, 207, autoWidth - 56, 24, d.feed.empty() ? d.plan : d.feed, gold, 0);
        label(28, 235, autoWidth - 56, 24, d.watch.empty() ? d.position : d.watch, mint, 1);
        const auto &st = d.sessions[autoMode()];
        const auto &market = e.autoMarket();
        bool pending = d.active && d.exposed && !d.shadow &&
                       any_of(e.rows.begin(), e.rows.end(), [&](const Row &r) {
                           return r.source == "automation" && r.id >= d.firstOrder &&
                                  r.con == market.con && r.filled > r.counted;
                       });
        bool stale = st.qty && (!market.liveBook() || e.halts.get(market.con).active() ||
                                GetTickCount64() - market.bt > autoConfig.v[kage]);
        double open = st.qty ? (market.bid - st.avg) * st.qty : 0;
        bool unknown = pending || st.incomplete;
        box(16, 275, autoWidth - 32, 108, panel, 10);
        bool current = st.tradeCost > 0;
        double fees = st.fees, tradeFees = current ? st.tradeFees : st.lastFees;
        bool missing = false, tradeMissing = false;
        if (!shadow) {
            for (const auto &r : e.rows) {
                if (r.source != "automation" || r.counted <= 0) continue;
                bool unreported = r.feePending() || abs(r.feeShares - r.counted) > 1e-7;
                missing |= unreported;
                fees += r.fees;
                if (r.tradeGroup == st.group) {
                    tradeMissing |= unreported;
                    tradeFees += r.fees;
                }
            }
        }
        double exitFee = d.activeConfig.fee(st.qty);
        double gross = st.realized + open, net = gross - fees - exitFee;
        double tradeGross = current ? st.trade + open : st.lastGross;
        double tradeNet = tradeGross - tradeFees - exitFee;
        double cost = current ? st.tradeCost : st.lastCost;
        int col = (autoWidth - 52) / 6;
        auto metric = [&](int n, string title, string value, COLORREF color) {
            label(28 + col * n, 279, col - 4, 20, title, muted, 0);
            label(28 + col * n, 299, col - 4, 25, value, color, value.size() > 9 ? 0 : 1);
        };
        auto pnl = [&](int n, string title, double amount, bool unavailable) {
            metric(n, title, unavailable ? "--" : money(amount),
                   unavailable || abs(amount) < .005 ? white
                   : amount < 0                      ? red
                                                     : mint);
        };
        metric(0, "Auto position",
               pending  ? "Pending"
               : st.qty ? to_string(st.qty) + " @ " + price(st.avg)
                        : "0 shares",
               white);
        pnl(1, "Realized", st.realized, unknown);
        pnl(2, "Open gross", open, unknown || stale);
        pnl(3, "Session gross", gross, unknown || stale);
        metric(4, shadow ? "Sim fees" : "IBKR fees", missing ? "Pending" : "$" + fmt(fees), muted);
        pnl(5, st.qty ? "Est. net" : "Session net", net, unknown || stale || missing);
        string counts = to_string(st.trades) + " closed    " + (shadow ? "Net " : "Gross ") +
                        to_string(st.wins) + "W / " + to_string(st.losses) + "L / " +
                        to_string(st.trades - st.wins - st.losses) + " even";
        auto returns = [&](double g, double n, double basis, bool waiting) {
            if (unknown || stale || !(basis > 0)) return string("--");
            return returnText(100 * g / basis) + " / " +
                   (waiting ? "pending" : returnText(100 * n / basis));
        };
        int half = (autoWidth - 56) / 2;
        label(28, 324, half, 22, string(current ? "Trade" : "Last") + " gross / net  " +
              returns(tradeGross, tradeNet, cost, tradeMissing), white, 0);
        label(28 + half, 324, half, 22, "Session gross / net  " +
              returns(gross, net, st.sessionCost, missing), white, 0);
        string detail = unknown ? "Fill data incomplete" : stale ? "Waiting for fresh bid"
                        : !isfinite(tradeGross) ? "" : string(current ? "Trade" : "Last") +
                          "  " + money(tradeGross) + " / " +
                          (tradeMissing ? "pending" : money(tradeNet));
        label(28, 350, half, 23, counts, muted, 0);
        label(28 + half, 350, half, 23, detail, unknown || stale ? gold : white, 0);
        const auto &log = currentLog();
        int top = log.top(logAnchor(), logRows);
        int behind = log.bottom(logRows) - top;
        if (!behind)
            logAnchor() = 0;
        SCROLLINFO si{sizeof(SCROLLINFO),
                      SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL,
                      0,
                      max(0, int(log.lines->size()) - 1),
                      UINT(logRows),
                      top};
        SetScrollInfo(decisionScroll, SB_CTL, &si, TRUE);
        if (behind)
            label(275, 398, 105, 22, to_string(behind) + " newer", gold, 0);
        auto now = GetTickCount64();
        label(380, 398, autoWidth - 402, 22, e.ready() ? e.broker.label(now) : "Offline",
              e.broker.fresh(now) ? mint : gold, 0, DT_RIGHT);
        label(20, 430, autoWidth - 40, 24,
              logTab ? "Local     Ticker       Side  Shares  Price      Gross      Left"
                     : "Decision log  /  local time",
              muted, logTab ? 5 : 0);
        if (logTab)
            label(autoWidth - 137, 430, 95, 24, "Gross %", muted, 5, DT_RIGHT);
        if (log.lines->empty())
            label(20, logY, autoWidth - 50, 24,
                  logTab ? "No fills in this mode yet." : "No decisions yet.", muted, 1);
        for (int i = 0; i < logRows && top + i < int(log.lines->size()); ++i) {
            const auto &row = (*log.lines)[top + i];
            auto color = logTab ? (row.substr(23, 3) == "BUY" ? mint : gold)
                         : row.find("SIM BUY ") != string::npos  ? mint
                         : row.find("SIM SELL ") != string::npos ? gold
                         : top + i + 1 == int(log.lines->size()) ? white
                                                                 : muted;
            if (logTab) {
                auto split = row.find_last_of(' ');
                label(20, logY + i * 25, autoWidth - 147, 24, row.substr(0, split), color, 5);
                label(autoWidth - 137, logY + i * 25, 95, 24, row.substr(split + 1), white, 5, DT_RIGHT);
            } else
                label(20, logY + i * 25, autoWidth - 60, 24, row, color, 5);
        }
    }
    label(20, autoHeight - 91, autoWidth - 40, 30,
          !autoError.empty() ? autoError
          : autoEditing      ? "Enter loads this ticker in both windows. Esc cancels."
          : autoTab && d.active ? "Read-only while automation is active on " + e.autoMarket().symbol
          : autoDirty        ? "Unsaved changes"
          : autoTab          ? "Save applies to all automation tabs."
                             : d.recordingStatus,
          !autoError.empty() || d.recordingError ? red : d.active && !autoTab && !autoDirty ? mint : gold, 0);
    BitBlt(out, 0, 0, autoWidth, autoHeight, dc, 0, 0, SRCCOPY);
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
    case WM_GETMINMAXINFO: {
        RECT r{0, 0, 658, 632};
        AdjustWindowRect(&r, DWORD(GetWindowLongPtr(h, GWL_STYLE)), FALSE);
        ((MINMAXINFO *)l)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_SIZE:
        p->layoutAuto();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt{short(LOWORD(l)), short(HIWORD(l))};
        ScreenToClient(h, &pt);
        if (!p->autoTab && pt.x >= 16 && pt.x < p->autoWidth - 16 && pt.y >= logY &&
            pt.y < logY + p->logRows * 25) {
            p->autoWheel += GET_WHEEL_DELTA_WPARAM(w);
            int steps = p->autoWheel / WHEEL_DELTA;
            p->autoWheel %= WHEEL_DELTA;
            if (steps)
                p->scrollDecisions(p->currentLog().top(p->logAnchor(), p->logRows) - steps * 3);
        }
        return 0;
    }
    case WM_VSCROLL: {
        if ((HWND)l != p->decisionScroll)
            return 0;
        const auto &log = p->currentLog();
        int top = log.top(p->logAnchor(), p->logRows);
        switch (LOWORD(w)) {
        case SB_LINEUP:
            --top;
            break;
        case SB_LINEDOWN:
            ++top;
            break;
        case SB_PAGEUP:
            top -= p->logRows;
            break;
        case SB_PAGEDOWN:
            top += p->logRows;
            break;
        case SB_TOP:
            top = 0;
            break;
        case SB_BOTTOM:
            top = log.bottom(p->logRows);
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            top = HIWORD(w);
            break;
        default:
            return 0;
        }
        p->scrollDecisions(top);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE && (p->autoEditing || (p->suggestions == p->autoList && !p->choices.empty())))
            p->revertTicker();
        break;
    case WM_CLOSE:
        if (p->autoEditing || (p->suggestions == p->autoList && !p->choices.empty()))
            p->revertTicker();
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
        bool focus = item->CtlID == unsigned(p->autoTab == autoLayout::Shadow ? autoLayout::shadowId : 100 + p->autoTab) ||
                     item->CtlID == unsigned(113 + p->logTab) ||
                     item->itemState & (ODS_SELECTED | ODS_FOCUS);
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
        if (LOWORD(w) == 115) {
            if (HIWORD(w) == EN_KILLFOCUS && (p->autoEditing || (p->suggestions == p->autoList && !p->choices.empty())))
                p->revertTicker();
            if (HIWORD(w) == EN_CHANGE && !p->syncingAutoTicker) {
                char raw[32]{};
                GetWindowTextA(p->autoTicker, raw, sizeof raw);
                p->showList(p->upper(raw), true);
                p->autoEditing = true;
                p->beginTickerEdit();
                p->autoError.clear();
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        if (LOWORD(w) == IDCANCEL) {
            SendMessage(h, WM_CLOSE, 0, 0);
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

// The viewport clips the sheet, so labels, units and read-only values move together.
void StonkerWindow::scrollAutoSettings(int pos) {
    if (!autoTab || !autoViewport || !autoSheet)
        return;
    RECT r{};
    GetClientRect(autoViewport, &r);
    int height = autoLayout::layout.height[autoTab] + 12;
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
    info.nMax = height - 1;
    info.nPage = UINT(r.bottom);
    info.nPos = max(0, min(pos, height - int(r.bottom)));
    SetScrollInfo(autoViewport, SB_VERT, &info, TRUE);
    GetClientRect(autoViewport, &r);
    autoScroll[autoTab] = info.nPos;
    MoveWindow(autoSheet, 0, -info.nPos, r.right, max(height, int(r.bottom)), TRUE);
    InvalidateRect(autoSheet, nullptr, FALSE);
    hideHelp();
}

void StonkerWindow::revealAutoField(int i) {
    int page = autoLayout::layout.page[i];
    if (page != autoTab)
        autoPage(page);
    RECT r{};
    GetClientRect(autoViewport, &r);
    int y = autoLayout::layout.y[i];
    if (y < autoScroll[page])
        scrollAutoSettings(y - autoLayout::headingHeight);
    else if (y + 28 > autoScroll[page] + r.bottom)
        scrollAutoSettings(y + autoLayout::rowHeight - r.bottom);
}

LRESULT CALLBACK StonkerWindow::autoPaneProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    auto p = (StonkerWindow *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (!p)
        return DefWindowProcA(h, msg, w, l);
    switch (msg) {
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
        return SendMessage(p->autoWin, msg, w, l);
    case WM_COMMAND: {
        int id = LOWORD(w);
        if ((HIWORD(w) == EN_SETFOCUS || HIWORD(w) == CBN_SETFOCUS) &&
            ((id >= 200 && id < 200 + autom::fieldCount) || (id >= 400 && id < 400 + autom::fieldCount)))
            p->revealAutoField(id % 100);
        return SendMessage(p->autoWin, msg, w, l);
    }
    case WM_MOUSEWHEEL: {
        p->autoSettingsWheel += GET_WHEEL_DELTA_WPARAM(w);
        int steps = p->autoSettingsWheel / WHEEL_DELTA;
        p->autoSettingsWheel %= WHEEL_DELTA;
        if (steps)
            p->scrollAutoSettings(p->autoScroll[p->autoTab] - steps * autoLayout::rowHeight * 3);
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO info{sizeof(info), SIF_ALL};
        GetScrollInfo(p->autoViewport, SB_VERT, &info);
        int pos = info.nPos;
        switch (LOWORD(w)) {
        case SB_LINEUP: pos -= autoLayout::rowHeight; break;
        case SB_LINEDOWN: pos += autoLayout::rowHeight; break;
        case SB_PAGEUP: pos -= int(info.nPage); break;
        case SB_PAGEDOWN: pos += int(info.nPage); break;
        case SB_TOP: pos = 0; break;
        case SB_BOTTOM: pos = info.nMax; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: pos = info.nTrackPos; break;
        default: return 0;
        }
        p->scrollAutoSettings(pos);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto old = p->dc;
        p->dc = BeginPaint(h, &ps);
        RECT r{};
        GetClientRect(h, &r);
        p->box(0, 0, r.right, r.bottom, bg);
        if (h == p->autoSheet) {
            SetBkMode(p->dc, TRANSPARENT);
            for (auto &g : autoLayout::groups) {
                if (g.page != p->autoTab)
                    continue;
                int y = autoLayout::layout.y[g.members[0]] - autoLayout::headingHeight + 4;
                p->box(17, y, r.right - 34, 30, panel, 7);
                p->box(17, y + 6, 3, 18, blue);
                p->label(28, y, r.right - 56, 30, g.title, blue, 1);
            }
        }
        EndPaint(h, &ps);
        p->dc = old;
        return 0;
    }
    }
    return DefWindowProcA(h, msg, w, l);
}
