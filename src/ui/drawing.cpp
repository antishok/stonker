#include "ui/window.hpp"
#include "ui/order_details.hpp"

Layout StonkerWindow::layout() { return {W, H}; }

void StonkerWindow::box(int x, int y, int w, int h, COLORREF c, int radius) {
    HBRUSH b = CreateSolidBrush(c);
    RECT r{x, y, x + w, y + h};
    if (radius) {
        auto old = SelectObject(dc, b), p = SelectObject(dc, GetStockObject(NULL_PEN));
        RoundRect(dc, x, y, x + w, y + h, radius, radius);
        SelectObject(dc, old);
        SelectObject(dc, p);
    } else
        FillRect(dc, &r, b);
    DeleteObject(b);
}
void StonkerWindow::label(int x, int y, int w, int h, string str, COLORREF c, int font, UINT align) {
    RECT r{x, y, x + w, y + h};
    SelectObject(dc, fonts[font]);
    SetTextColor(dc, c);
    DrawTextA(dc, str.c_str(), -1, &r,
              DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS | align);
}
void StonkerWindow::button(int id, int x, int y, int w, int h, string str, COLORREF c, COLORREF fill,
                           int font) {
    hits.push_back({{x, y, x + w, y + h}, id});
    if (id == hover)
        fill = RGB(min(255, GetRValue(fill) + 15), min(255, GetGValue(fill) + 15),
                   min(255, GetBValue(fill) + 15));
    box(x, y, w, h, fill, 10);
    label(x, y, w, h, str, c, font, DT_CENTER);
}
void StonkerWindow::input(int x, int y, int w) { box(x, y, w, 40, field, 10); }
void StonkerWindow::metric(int x, int y, int w, string key, string v, COLORREF c, int f) {
    label(x, y, w, 20, key, muted, 0);
    label(x, y + 20, w, 37, v, c, f);
}
COLORREF StonkerWindow::tone(double n) { return !isfinite(n) || !n ? white : n > 0 ? mint : red; }
void StonkerWindow::fieldBoxes() {
    for (auto b : fields)
        if (b.w)
            input(b.x, b.y, b.w);
}
string StonkerWindow::keyText(const Preset &p) {
    return p.shortcut + (p.global && !p.shortcut.empty() ? " *" : "");
}
COLORREF StonkerWindow::tint(int k) {
    return k == Buy ? mint : k == Sell ? red : k == Trim || k == ExitAll ? gold : blue;
}

void StonkerWindow::ticket() {
    auto l = layout();
    auto now = GetTickCount64();
    int pad = l.pad(), width = W - 2 * pad, sw = l.sizeW();
    bool compact = W < 760;
    bool liveBook = e.liveBook();
    box(pad, 56, width, 96, panel, 14);
    label(pad + 10, 59, l.symbolW(), 23, "TICKER   /   " + shortcuts[2], muted, 0);
    int badge = e.subscribed && e.nt ? 29 : 0;
    if (badge) label(pad + 10, 125, badge, 23, "NT", red, 1);
    label(pad + 10 + badge, 125, l.symbolW() - badge, 23,
          e.symbol.empty() ? "No symbol" : e.symbol + "  /  " + routeChoice, blue, 0);
    int start = pad + l.symbolW() + 16;
    int cell = (W - pad - start) / (compact ? 4 : 5);
    bool showBar = e.type != 1 && !isfinite(e.last) && isfinite(e.quotes.barClose);
    bool showClose = !showBar && !isfinite(e.last) && isfinite(e.previousClose);
    const string k[] = {showBar     ? "1 MIN BAR"
                        : showClose ? "PREV CLOSE"
                                    : "LAST",
                        "BID", "ASK", "SPREAD", "HELD"};
    string v[] = {price(showBar     ? e.quotes.barClose
                        : showClose ? e.previousClose
                                    : e.last),
                  price(e.bid), price(e.ask), price(e.ask - e.bid), shares(e.holding())};
    COLORREF color[] = {showClose || e.type != 1 ? gold : white, liveBook ? mint : muted,
                        liveBook ? red : muted, white, white};
    int x = start;
    for (int i = 0; i < 5; i++) {
        if (compact && i == 3)
            continue;
        metric(x, 66, cell - 4, k[i], v[i], color[i], cell < 120 ? 2 : i == 0 && cell > 145 ? 4 : 3);
        x += cell;
    }
    string feedStatus = "Load a ticker to request quotes";
    if (e.subscribed) {
        feedStatus = e.feedLabel() + "  /  ";
        if (e.paper() && !value(7).empty())
            feedStatus += "Manual limit  /  No buffer";
        else if (liveBook)
            feedStatus += compact ? "DAY  /  Outside RTH      Spread " + price(e.ask - e.bid) : "DAY  /  Outside RTH";
        else if (e.type == 1)
            feedStatus += e.bid > e.ask ? "Bid exceeds ask" : "Waiting for bid and ask";
        else if (e.delayedPaper() && e.book())
            feedStatus += "Auto uses delayed bid / ask";
        else if (e.type == 0 && e.book())
            feedStatus += "Bid / ask received. Waiting for feed type";
        else if (showBar)
            feedStatus += "1m bar  /  " + e.quotes.barTime() + "  /  View only";
        else if (!isfinite(e.last)) {
            feedStatus += to_string(e.quotes.prices) + " price ticks  /  1m history " +
                          e.quotes.historyState + "  /  View only";
        } else
            feedStatus += e.paper() ? "Waiting for live or delayed bid and ask"
                                    : "View only  /  Live quotes required to trade";
    }
    if (armed() && (typingTicker || e.selection != service.channel.selection.load())) {
        feedStatus = "Armed / Press Enter to load ticker";
        liveBook = false;
    }
    auto &halt = e.halts.get(e.con);
    if (prefs.showHalts && e.subscribed && halt.visible(now) && !typingTicker) {
        auto accent = halt.active() ? red : mint;
        box(start - 4, 122, W - pad - start - 3, 26, accent, 6);
        label(start + 4, 122, W - pad - start - 16, 26, halt.banner(now), bg, 1);
    } else
        label(start, 124, W - pad - start - 6, 23, feedStatus, liveBook ? mint : gold, 0);
    label(pad, 159, l.inputW() + l.unitW(), 24, "ORDER SIZE", muted, 0);
    label(l.priceX(), 159, l.inputW(), 24, value(7).empty() ? "Price / Auto" : "LIMIT USD",
          value(7).empty() ? muted : gold, 0);
    button(4, pad + l.inputW() + 5, 185, l.unitW(), 40,
           dollars   ? "USD"
           : W < 760 ? "SH"
                     : "Shares",
           blue, field, 0);
    int bw = l.primaryW();
    for (int j = 0; j < 3; j++) {
        auto &p = presets[j];
        int x = pad + sw + 10 + bw * j;
        auto t = p.plan(e, value(1), dollars, routeChoice, now, value(7));
        button(10 + j, x, 165, bw - 6, 54, "", bg, tint(j));
        string title = j == 2 ? "Exit Position" : p.title();
        if (p.shortcut.empty()) {
            label(x, 165, bw - 6, 54, title, bg, 1, DT_CENTER);
        } else {
            label(x, 167, bw - 6, 25, title, bg, 1, DT_CENTER);
            label(x, 191, bw - 6, 23, keyText(p), bg, 0, DT_CENTER);
        }
        label(x, 220, bw - 6, 23,
              t.error.empty()     ? to_string(t.qty) + " @ " + price(t.px)
              : !value(7).empty() ? "Limit / " + p.venue(routeChoice)
                                  : p.cents + "c  /  " + p.venue(routeChoice),
              muted, 0, DT_CENTER);
    }
    fieldBoxes();
    for (int i : {1, 7}) {
        auto b = fields[i];
        int x = b.x + b.w - spinWidth;
        box(x, b.y + 4, 1, 32, line);
        box(x + 4, b.y + 20, spinWidth - 8, 1, line);
        for (int dir : {1, -1}) {
            int y = b.y + (dir > 0 ? 10 : 30);
            bool pressed = spin.field == i && spin.direction == dir;
            bool hot = hover == 500 + i * dir;
            if (pressed || hot)
                box(x + 2, y - 9, spinWidth - 4, 18, pressed ? line : panel, 5);
            for (int j = 0; j < 5; ++j)
                box(x + spinWidth / 2 - j, y + dir * (j - 2), 2 * j + 1, 1,
                    pressed ? mint
                    : hot   ? white
                            : muted);
        }
    }
    auto tickerBox = fields[0];
    int arrowX = tickerBox.x + tickerBox.w - 16;
    for (int i = 0; i < 4; ++i)
        box(arrowX + i, 102 + i, 8 - 2 * i, 1, muted);
    vector<int> extras;
    for (int i = 3; i < N; i++)
        if (presets[i].kind != Disabled)
            extras.push_back(i);
    int per = l.quick(), pagesQ = max(1, (int(extras.size()) + per - 1) / per);
    quickPage = clamp(quickPage, 0, pagesQ - 1);
    int qw = (width - 72) / per;
    for (int j = 0; j < per && j + quickPage * per < int(extras.size()); j++) {
        int i = extras[j + quickPage * per];
        auto &p = presets[i];
        int xx = pad + j * qw;
        button(10 + i, xx, 248, qw - 6, 48, "", white, field);
        label(xx, 249, qw - 6, 23, p.title(), tint(p.kind), 1, DT_CENTER);
        label(xx, 272, qw - 6, 21,
              p.shortcut.empty() ? (p.kind <= Trim ? p.venue(routeChoice) : "Click") : keyText(p), muted,
              0, DT_CENTER);
    }
    button(61, W - pad - 70, 248, 32, 48, "<");
    button(62, W - pad - 34, 248, 34, 48, ">");
    box(pad, 306, width, 68, panel, 14);
    int col = width / 4;
    string labels[] = {"DAY P&L", "REALIZED", "UNREALIZED", "ACCOUNT"};
    double vals[] = {e.daily, e.realized, e.unrealized};
    for (int j = 0; j < 4; j++)
        metric(pad + 10 + j * col, 311, col - 14, labels[j],
               j == 3 ? (e.account.empty() ? "--" : e.account) : fmt(vals[j]),
               j == 3 ? white : tone(vals[j]), compact || j == 3 ? 2 : 3);
    displayed.clear();
    vector<int> holdings, list;
    for (bool closed : {false, true})
        for (const auto &item : e.portfolio)
            if (item.second.closed == closed && prefs.advanced.showPosition(closed))
                holdings.push_back(item.first);
    for (int j = 0; j < int(e.rows.size()); ++j)
        if (prefs.advanced.showOrder(e.rows[j].done, e.rows[j].symbol, e.symbol))
            list.push_back(j);
    sortOrderList(list, e.rows);
    int rows = l.rows(), rh = l.rowH(), pw = l.portfolioW(), ox = l.ordersX(), ow = l.ordersW();
    int working = count_if(e.rows.begin(), e.rows.end(), [](const Row &r) { return !r.done; });
    auto heading = [&](int x, int w, string title, int count, int &current, int prev) {
        int perPage = prev == 65 ? l.portfolioRows() : rows;
        int pages = max(1, (count + perPage - 1) / perPage);
        current = clamp(current, 0, pages - 1);
        label(x + 3, 380, w - (pages > 1 ? 112 : 4), 32, title, white, 1);
        if (pages > 1) {
            label(x + w - 110, 380, 50, 32, to_string(current + 1) + "/" + to_string(pages), muted, 0,
                  DT_CENTER);
            button(prev, x + w - 58, 382, 27, 27, "<", current ? blue : muted);
            button(prev + 1, x + w - 28, 382, 27, 27, ">", current + 1 < pages ? blue : muted);
        }
    };
    heading(pad, pw, "Portfolio (" + to_string(holdings.size()) + ")", holdings.size(), positionPage,
            65);
    int history = prefs.advanced.options[Advanced::History];
    string suffix = history == 1
                        ? "  /  " + (e.symbol.empty() ? string("Ticker") : e.symbol) + " history"
                    : history == 2 ? " only"
                                   : "";
    bool pendingFees = e.feesPending || any_of(e.rows.begin(), e.rows.end(),
                                                [](const Row &r) { return r.feePending(); });
    string dayFees = e.ready() ? "$" + fmt(e.dayFees) + (pendingFees ? "+" : "") : "--";
    int headRoom = ow - (l.pages(int(list.size())) > 1 ? 112 : 4);
    string title = "Orders   Day fees " + dayFees;
    if (headRoom >= 340) title += "   /  " + to_string(working) + " open";
    else if (working) title = "Orders (" + to_string(working) + ")   Day fees " + dayFees;
    if (headRoom >= 445) title += suffix;
    heading(ox, ow, title, list.size(), page, 5);
    box(ox - 11, 384, 1, H - 432, line);
    bool wide = rh == 32;
    int pr = l.portfolioRows(), ph = l.portfolioRow(), top = l.portfolioTop();
    bool stack = l.stacked();
    int action = pw < 300 ? 46 : 56, space = pw - action - 5;
    const char *shortNames[] = {"Ticker", "P&L", "Pos", "Mkt Val", "Avg Px", "Last"};
    const char *names[] = {"Ticker",       "Daily P&L", "Position size",
                           "Market value", "Avg price", "Last price"};
    auto portfolioCell = [&](int j, int y, int h, string str, COLORREF color) {
        const int single[] = {0, 14, 33, 47, 68, 84, 100}, paired[] = {0, 36, 70, 100};
        auto edges = stack ? paired : single;
        int k = stack ? j % 3 : j;
        int x = space * edges[k] / 100, end = space * edges[k + 1] / 100;
        if (stack) {
            h /= 2;
            if (j >= 3)
                y += h;
        }
        label(pad + 2 + x, y, end - x - 3, h, str, color, 0, j == 0 ? DT_LEFT : DT_RIGHT);
    };
    for (int j = 0; j < 6; ++j)
        portfolioCell(j, 412, top - 412, pw >= 700 ? names[j] : shortNames[j], muted);
    if (holdings.empty())
        label(pad, top, pw, H - top - 40,
              e.positions
                  ? (prefs.advanced.options[Advanced::Closed] ? "No positions" : "No open positions")
                  : "Waiting for positions",
              muted, 0, DT_CENTER);
    for (int a = 0; a < pr && positionPage * pr + a < int(holdings.size()); ++a) {
        int id = holdings[positionPage * pr + a], y = top + a * ph;
        const auto &p = e.portfolio.at(id);
        double qty = e.pos.at(id);
        double px = id == e.con && e.subscribed ? e.last
                    : e.managedContract(id)     ? e.autoMarket().last
                                                : p.last;
        bool cached = !isfinite(px) && isfinite(p.savedLast);
        if (cached)
            px = p.savedLast;
        box(pad, y, pw, 1, line);
        const auto &hs = e.halts.get(id);
        bool flagged = prefs.showHalts && !p.closed && hs.visible(now);
        auto accent = hs.active() ? red : mint;
        if (flagged)
            box(pad, y + 1, space, ph - 2, hs.active() ? RGB(55, 29, 39) : RGB(18, 54, 48), 5);
        portfolioCell(0, y, ph, p.symbol, flagged ? accent : p.closed ? muted : white);
        portfolioCell(1, y, ph, p.dayText(qty), tone(p.day));
        portfolioCell(2, y, ph, shares(qty), p.closed ? muted : tone(qty));
        portfolioCell(3, y, ph, fmt(p.marketValue(qty, px)), p.closed ? muted : white);
        portfolioCell(4, y, ph, p.stockUSD ? price(p.average) : "--", white);
        if (flagged)
            portfolioCell(5, y, ph, hs.active() ? "HALT" : "LIVE", accent);
        else
            portfolioCell(5, y, ph, price(px), cached ? muted : white);
        if (p.closed)
            continue;
        if (p.stockUSD && trunc(qty) == qty) {
            int key = -id - 1;
            displayed[key] = {id, qty, p.symbol, view.session, view.revision};
            button(key, pad + pw - action, y + (ph - 26) / 2, action, 26, "Close",
                   armed() ? gold : muted, field, 0);
        } else
            label(pad + pw - action, y, action, ph, "TWS", muted, 0, DT_CENTER);
    }
    int weight[] = {82, 55, 65, 64, 58, 78, 78, 112, 66, 80};
    if (!wide) {
        weight[0] = 80;
        weight[1] = 54;
        weight[2] = 66;
        weight[7] = 110;
        weight[3] = weight[4] = weight[5] = weight[6] = weight[8] = weight[9] = 0;
    }
    int total = 0;
    for (int n : weight)
        total += n;
    int xx[11], sum = 0;
    for (int j = 0; j < 11; j++) {
        xx[j] = ox + sum * (ow - 66) / total;
        if (j < 10)
            sum += weight[j];
    }
    string cols[] = {"Ticker", "Side", "Qty", "Filled", "Left", "Limit", "Avg fill", "Status", "Route", "Fees"};
    for (int j = 0; j < 10; j++)
        if (weight[j])
            label(xx[j], 413, xx[j + 1] - xx[j] - 3, 23, cols[j], muted, 0);
    if (list.empty())
        label(ox, 440, ow, H - 480,
              e.ready() ? (history == 2   ? "No working orders"
                           : history == 1 ? "No working orders or matching history"
                                          : "No orders returned")
                        : "Connect to sync broker orders",
              muted, 1, DT_CENTER);
    for (int a = 0; a < rows && page * rows + a < int(list.size()); a++) {
        int idx = list[page * rows + a], y = 440 + a * rh;
        auto &r = e.rows[idx];
        box(ox, y, ow, 1, line);
        string data[] = {r.symbol,
                         r.side,
                         shares(r.qty),
                         shares(r.filled),
                         shares(r.left),
                         price(r.limit),
                         r.avg > 0 ? price(r.avg) : "--",
                         r.status,
                         r.route, orderFeeText(r)};
        for (int j = 0; j < 10; j++)
            if (weight[j])
                label(xx[j], y, xx[j + 1] - xx[j] - 3, wide ? 32 : 21, data[j],
                      j == 1              ? (r.side == "BUY" ? mint : red)
                      : j == 7 && !r.done ? blue
                                          : white,
                      j >= 2 && j <= 6 ? 5 : 0);
        if (!wide) {
            SelectObject(dc, fonts[0]);
            auto details = orderDetails(r, ow, [&](const string &text) {
                SIZE size{};
                return GetTextExtentPoint32A(dc, text.c_str(), int(text.size()), &size)
                           ? int(size.cx) : ow + 1;
            });
            label(ox, y + 20, ow - (showOrderCancel(r) ? 66 : 0), 19, details, muted, 0);
        }
        if (showOrderCancel(r))
            button(1000 + idx, W - pad - 62, y + (rh - 26) / 2, 62, 26, "Cancel", red, field, 0);
    }
}
void StonkerWindow::paint() {
    PAINTSTRUCT ps;
    auto out = BeginPaint(win, &ps);
    dc = CreateCompatibleDC(out);
    auto bmp = CreateCompatibleBitmap(out, W, H);
    auto old = SelectObject(dc, bmp);
    hits.clear();
    SetBkMode(dc, TRANSPARENT);
    box(0, 0, W, H, bg);
    if (headerIcon)
        DrawIconEx(dc, 16, 8, headerIcon, 40, 40, 0, nullptr, DI_NORMAL);
    label(64, 6, 92, 44, "stonker", white, 3);
    label(160, 10, W - 487, 40,
          string(live ? "LIVE" : "PAPER") + "   /   " +
              (e.ready()        ? "Connected"
               : view.connected ? "Syncing"
                                : "Offline"),
          live        ? red
          : e.ready() ? mint
                      : muted);
    if (settings) {
        label(W - 295, 8, 177, 40, "Settings", white, 2, DT_RIGHT);
        button(60, W - 104, 11, 90, 36, "Close");
        config();
    } else {
        button(1, W - 320, 11, 100, 36, view.connected ? "Disconnect" : "Connect", blue);
        button(2, W - 212, 11, 100, 36,
               string(armed() ? "ARMED" : "Arm") + (shortcuts[0].size() <= 3 ? "  " + shortcuts[0] : ""),
               armed() ? bg : gold, armed() ? (live ? red : mint) : field);
        button(3, W - 104, 11, 90, 36, "Settings");
        ticket();
    }
    box(0, H - 40, W, 40, panel);
    string status = note.empty() ? e.notice : note;
    if (stonkerLog.failed && note.empty() && !settings && !view.connected)
        status = "Cannot write stonker.log. " + status;
    const bool keyReport = !settings && note.empty() && !e.keyReport.empty() &&
                           e.keyRevision == service.channel.revision.load() &&
                           GetTickCount64() - e.keyTime < 3500 && e.notice.rfind("IB ", 0) != 0;
    const bool autoReport =
        !settings && note.empty() && ((e.automation.active && !e.pinned.con) || e.automation.alarm);
    if (autoReport)
        status = (e.pinned.con ? e.pinned.symbol + "  " : "") + e.automation.status;
    else if (keyReport)
        status = e.keyReport;

    // Record the underlying status even while a hover preview covers it.
    rememberStatus(status);
    const bool canPreview =
        !settings && !autoReport && !keyReport && note.empty() && e.notice.rfind("IB ", 0) != 0;
    if (canPreview && hover < -1 && displayed.count(hover)) {
        auto &p = displayed.at(hover);
        if (e.portfolio.count(p.id)) {
            Engine preview = e;
            if (p.id != e.con)
                static_cast<Market &>(preview) = e.portfolio.at(p.id);
            auto t = presets[2].plan(preview, "", false, routeChoice, GetTickCount64());
            status = "Close " + p.symbol + "  /  " + presets[2].venue(routeChoice) + "  /  " +
                     (t.error.empty() ? t.side + " " + to_string(t.qty) + " @ " + price(t.px) +
                                            "  /  Exit buffer " + presets[2].cents + "c"
                                      : t.error);
        }
    }
    if (settings && note.empty())
        status = tab == AdvancedTab
                     ? "Completed order filters keep working orders visible for every ticker."
                 : tab == HotkeysTab ? "* marks a global shortcut. Save applies all tabs."
                                     : "Save applies all tabs. Startup options take effect next launch.";
    if (canPreview && hover >= 10 && hover < 10 + N) {
        auto &p = presets[hover - 10];
        if (p.kind <= Trim) {
            auto t = p.plan(e, value(1), dollars, routeChoice, GetTickCount64(), value(7));
            status = p.title() + "   /   " + p.venue(routeChoice) + "   /   " +
                     (!value(7).empty() ? string("Manual limit")
                                        : string(p.basis == 0   ? "Cross"
                                                 : p.basis == 1 ? "Midpoint"
                                                                : "Join") +
                                              "   /   " + p.cents + "c") +
                     "   /   " + (t.error.empty() ? to_string(t.qty) + " @ " + price(t.px) : t.error);
        } else if (p.kind == CancelStonker)
            status = "Cancel all working stonker orders across all symbols.";
        else if (p.kind == CancelTicker)
            status = "Cancel working stonker orders on " + e.symbol + " only.";
        else if (p.kind == Disarm)
            status = "Disarm without cancelling working orders.";
    }
    if (!settings)
        button(80, W - 143, H - 35, 130, 30, view.scan.active ? "Scanner ON" : "Scanner",
               view.scan.active ? mint : blue, field, 0);
    if (!settings) {
        auto &rec = view.recordingInfo;
        button(82, W - 371, H - 35, 89, 30,
               rec.monitorOnly ? "Record" : rec.alarm     ? (rec.running ? "REC !" : "Check rec")
               : rec.running ? "REC"
               : rec.busy    ? "Saving"
                             : "Record",
               rec.monitorOnly ? blue : rec.alarm     ? gold
               : rec.running ? red
                             : blue,
               field, 0);
        auto &a = e.automation;
        button(81, W - 275, H - 35, 125, 30,
               a.active && e.pinned.con   ? (a.alarm    ? "AUTO ! "
                                             : a.shadow ? "SHADOW "
                                                        : "AUTO ") +
                                                e.pinned.symbol
               : a.alarm                  ? "AUTO !"
               : a.active                 ? (a.shadow ? "SHADOW" : "AUTO ON")
               : shortcuts[1].size() <= 3 ? "Auto  /  " + shortcuts[1]
                                          : "Auto",
               a.alarm    ? red
               : a.active ? mint
                          : blue,
               field, 0);
    }
    footerText = status;
    if (hover == statusId)
        box(0, H - 40, settings ? W : W - 374, 40, field);
    label(16, H - 40, W - (settings ? 32 : 388), 40, status,
          note.empty() ? (hover == statusId ? white : muted) : gold, 0);
    BitBlt(out, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(win, &ps);
}
