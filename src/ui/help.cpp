#include "ui/window.hpp"

string StonkerWindow::helpText(HWND owner, POINT pt) {
    if (owner == scanWin && scanWin) return scanHelp(pt);
    int x = pt.x, y = pt.y;
    if (owner == autoWin) {
        for (int i = 0; i < autom::fieldCount; ++i) {
            if (y < 56 || y >= autoHeight - 96 || !IsWindowVisible(autoLabels[i]))
                continue;
            RECT a, b;
            GetWindowRect(autoLabels[i], &a);
            GetWindowRect(e.automation.active ? autoValues[i] : autoUnits[i] ? autoUnits[i] : autoFields[i], &b);
            RECT row{a.left, min(a.top, b.top), b.right, max(a.bottom, b.bottom)};
            POINT screen = pt;
            ClientToScreen(owner, &screen);
            if (PtInRect(&row, screen))
                return help::automation[i];
        }
        POINT screen = pt;
        ClientToScreen(owner, &screen);
        for (int i = 0; i < 13; i++) {
            RECT rect;
            if (!IsWindowVisible(autoButtons[i]) || !GetWindowRect(autoButtons[i], &rect) ||
                !PtInRect(&rect, screen))
                continue;
            switch (i) {
            case 0:
                return "Follow the current setup, planned trade and recent decisions. Closing this "
                       "window leaves automation running.";
            case 1:
                return "Set monitoring, price run, pullback and breakout rules.";
            case 2:
                return "Choose which trend, volume and price checks must pass before buying.";
            case 3:
                return "Set position limits, the local stop and timeouts for quotes and orders.";
            case 4:
                return "Set profit taking, trailing stops and time-based exits.";
            case 5:
                return e.automation.exposed  ? "Stop future entries and cancel any unfilled buy. stonker keeps "
                                               "managing filled shares."
                       : e.automation.active ? "Stop watching this setup without entering a trade."
                                             : "Watch the ticker for long entries using the "
                                               "saved settings. Automation "
                                               "works independently of manual arming.";
            case 6:
                return "Skip waiting for the breakout. Pullback, filters, fresh quotes, price limits "
                       "and risk checks still apply.";
            case 7:
                return "Stop future entries and exit all managed shares. stonker waits for outstanding orders to "
                       "settle before selling.";
            case 8:
                return "Stop local management, including stops. Existing broker orders remain active. "
                       "Check orders and positions in TWS.";
            case 12:
                return "Choose Shadow or send orders to the connected account. Set simulated fills, delay and slippage.";
            case 11:
                return "After reconciling the account in TWS, clear the pending trade flag. Planned "
                       "risk stays charged for the day.";
            default:
                return {};
            }
        }
        if (!autoTab && x >= 16 && x < autoWidth - 16) {
            auto &d = e.automation;
            if (x < 180 && y >= 60 && y < 96)
                return d.active
                           ? "Automation stays on this ticker. You can change the main ticker "
                             "independently."
                           : "Type a ticker and press Enter to load it in both windows. Esc cancels.";
            if (y >= 110 && y < 143)
                return d.status;
            if (y >= 149 && y < 174)
                return "HOD is the session high. VWAP weights trades by volume. EMA9, MACD and its "
                       "histogram use completed one-minute candles.";
            if (y >= 178 && y < 203)
                return "Spread is measured against the bid. Retracement is the percentage of the "
                       "preceding run given back. Loss used excludes the current reservation.";
            if (y >= 207 && y < 232 && !d.feed.empty())
                return "Still watching. Entry needs recent bid, ask and Last updates. Check Max quote "
                       "age on Risk. Last trades must also be within two seconds of broker time.";
            if (y >= 207 && y < 232 && !d.plan.empty())
                return "Preview only. Trigger is the breakout price. Limit is the most stonker can pay. "
                       "Estimated risk "
                       "includes round-trip fees and exit allowance.";
            if (y >= 235 && y < 260 && !d.position.empty())
                return "Current R subtracts estimated fees from the bid gain and divides by the "
                       "original risk per share including fees.";
            if (y >= 275 && y < 383)
                return "Automation only, across tickers and monitoring sessions in this mode since "
                       "connecting. "
                       "Session P&L adds realized gains and losses to the open position at the bid. "
                       "Net subtracts simulated or reported fees and estimates one sale for open shares. "
                       "Pending means IBKR fees are missing. Returns use gross purchase cost.";
            if (y >= logY && y < logY + logRows * 25 && x < autoWidth - 36) {
                const auto &log = currentLog();
                auto row = log.top(logAnchor(), logRows) + (y - logY) / 25;
                if (row < int(log.lines->size()))
                    return (*log.lines)[row];
            }
        }
        return {};
    }
    if (owner == win && !settings && e.subscribed && e.nt && y >= 125 && y < 148 &&
        x >= layout().pad()+10 && x < layout().pad()+10+layout().symbolW())
        return e.symbol + " / IBKR blocks new entries. " + e.nt.text;
    if (owner == win && onStatus(x, y))
        return footerText;
    if (!settings)
        return {};
    auto l = layout();
    int pad = l.pad(), split = l.split(), half = l.rightW() / 2;
    int id = -1;
    for (auto &hit : hits)
        if (PtInRect(&hit.rect, pt)) {
            id = hit.id;
            break;
        }
    if (id == 60)
        return "Close settings and discard unsaved changes on all tabs.";
    if (id == 68)
        return "Restore all preset and shortcut defaults. Save to apply.";
    if (id == 70)
        return "Connection, startup and window behavior.";
    if (id == 71)
        return "Edit the main trading buttons and additional action presets.";
    if (id == 79)
        return "Adjust ticket inputs, ticker completion, order history and tooltip timing.";
    if (tab == AdvancedTab) {
        if (id == 99)
            return "Restore all Advanced defaults, including tooltip timing. Save to keep the changes.";
        if (y >= 58 && y < 96 && x >= W - pad - 205 && x < W - pad)
            return help::advanced[Advanced::Tooltip];
        int width = (W - 2 * pad - 12) / 2;
        for (int i = 0; i < Advanced::Tooltip; i++) {
            int left = pad + (i % 2) * (width + 12), top = l.optionY(i / 2);
            if (x >= left && x < left + width && y >= top && y < top + 38)
                return help::advanced[i];
        }
        int col = (W - 2 * pad) / 4;
        if (x >= pad && x < W - pad) {
            int k = (x - pad) / col;
            if (y >= 101 && y < 129 && k > 0)
                return k == 1   ? "Step when no modifier is held."
                       : k == 2 ? "Hold Shift while stepping to use this column."
                                : "Hold Ctrl to use this column. Ctrl takes priority over Shift.";
            for (int i = 0; i < 2; i++)
                if (y >= l.stepY(i) && y < l.stepY(i) + 40)
                    return string(i ? "Dollars per price step"
                                    : "Shares or whole dollars per size step") +
                           (k == 0   ? ". Each column sets a different modifier."
                            : k == 1 ? " with no modifier."
                            : k == 2 ? " while holding Shift."
                                     : " while holding Ctrl.");
        }
        return {};
    }
    if (tab == GeneralTab) {
        if (y >= 111 && y < 177 && x >= pad && x < W - pad) {
            int q = x - pad;
            if (q < 115)
                return "Default destination for manual orders and automation. A manual preset can "
                       "override it. SMART lets IBKR choose the route.";
            if (q < 235)
                return "Choose the local application stonker connects to. Switching between TWS and "
                       "Gateway loads its saved API port.";
            if (q < 330)
                return "Choose the expected login and port. Sign in to the matching paper or live "
                       "account in TWS or Gateway.";
            if (q < 418)
                return "Enter the socket port from the API settings in TWS or Gateway on this PC.";
            return "stonker verifies the account ID reported by IBKR. Required for live trading and "
                   "optional for paper.";
        }
        if (id == 83)
            return "Show silent halt and resume indicators on the ticket, in Portfolio and in the "
                   "recorder. Logging and automation checks stay active.";
        if (id == 88)
            return "Skip bid/ask updates that only change size in the next historical download. "
                   "This can speed up downloads but reduces the quote detail available for replay.";
        if (id == 84)
            return "Off keeps watching for another entry after a completed trade. On stops after "
                   "one trade. Applies to Shadow, Paper and Live at the next Start.";
        if (y >= 422 && y < 466 && x >= W / 2 && x < W - pad)
            return "Restore the loaded symbol after this much idle time while editing the ticker. Never "
                   "keeps the edit until you commit or cancel.";
        switch (id) {
        case 72:
            return "Try the saved local API connection once when stonker starts.";
        case 73:
            return "Load the last submitted ticker after connecting. This is required for paper startup "
                   "arming.";
        case 74:
            return "Arm manual paper trading once the restored ticker is ready, within 30 seconds. Also "
                   "enables startup connection and restore. Automation stays off.";
        case 75:
            return "Hide the minimized window in the notification area. Click the stonker tray icon to "
                   "restore it.";
        case 76:
            return "Launch minimized. If tray mode is enabled, restore stonker from the notification "
                   "area.";
        case 77:
            return "Keep the stonker window above other ordinary windows, even when another app has "
                   "focus.";
        }
        return {};
    }
    if (id >= 200 && id < 200 + N)
        return draft[id - 200].title() +
               " - Select to edit this preset. An asterisk marks a global shortcut.";
    if (id == 52)
        return "Use an unused slot to create another action with its own shortcut.";
    if (id == 54)
        return "Remove this extra action and its shortcut when settings are saved.";
    if (id == 58)
        return "Remove only the shortcut. The action remains available as a button.";
    if (id == 59)
        return "Global works while another app has focus or stonker is minimized. In app requires "
               "stonker "
               "focus. Manual trading still requires arming.";
    if (x < split || x >= W - pad || y < l.editorTop || y >= l.editorBottom())
        return {};
    y += editorScroll;
    auto &p = draft[selected];
    bool right = x >= split + half;
    if (y < 208 && !right) {
        static const char *kind[] = {
            "Buy shares using the selected size and limit price.",
            "Sell up to the current long position. Short sales are blocked.",
            "Close the full whole-share position for this ticker.",
            "Close a percentage of the current position.",
            "Request cancellation of working stonker orders for the loaded ticker.",
            "Request cancellation of working stonker orders across tickers.",
            "Disarm manual trading. Working orders remain open.",
            "Select an action to enable this preset."};
        return kind[p.kind];
    }
    if (y >= 405 && y < 467 && p.kind != Disabled)
        return "Click to capture a shortcut. Esc cancels. Each shortcut must be unique.";
    if (p.kind > Trim)
        return {};
    if (y >= 209 && y < 271) {
        if (p.kind == Trim || p.units == PositionPercent)
            return "Percentage of the position to close. Rounded down to whole shares, with at least "
                   "one share.";
        if (p.kind == ExitAll)
            return "Exit uses all shares in the position regardless of ticket size.";
        if (!right && p.kind == Sell)
            return "Use ticket size, shares, USD or a percentage of the current long position.";
        if (!right)
            return "Use the current ticket size, a fixed share count or a fixed dollar amount for this "
                   "preset.";
        if (fields[3].w)
            return p.units == FixedShares
                       ? "Fixed number of whole shares for each order."
                       : "Dollar amount divided by the limit price, rounded down to whole shares.";
    }
    if (y >= 274 && y < 336)
        return right ? "Cents added to the buy reference or subtracted from the sell reference. An "
                       "explicit ticket price overrides this."
                     : "Cross buys at the ask and sells at the bid. Join uses the opposite side. "
                       "Midpoint uses the average, before the buffer.";
    if (y >= 339 && y < 401)
        return "Send this preset to a specific venue or follow the default route in General.";
    return {};
}

static constexpr UINT wrapFlags = DT_LEFT | DT_WORDBREAK | DT_NOPREFIX;
LRESULT CALLBACK StonkerWindow::tipProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE)
        SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    auto app = (StonkerWindow *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (m == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT && app) {
        PAINTSTRUCT ps;
        HDC out = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        auto brush = (HBRUSH)GetStockObject(DC_BRUSH);
        SetDCBrushColor(out, RGB(43, 54, 71));
        FillRect(out, &rc, brush);
        SetDCBrushColor(out, RGB(94, 119, 152));
        FrameRect(out, &rc, brush);
        InflateRect(&rc, -12, -9);
        SetTextColor(out, white);
        SetBkMode(out, TRANSPARENT);
        auto old = SelectObject(out, app->fonts[0]);
        DrawTextA(out, app->tipDisplay.c_str(), -1, &rc, wrapFlags);
        SelectObject(out, old);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
void StonkerWindow::hideHelp() {
    if (tipWindow && IsWindowVisible(tipWindow))
        SetWindowPos(tipWindow, nullptr, 0, 0, 0, 0,
                     SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                         SWP_NOZORDER | SWP_NOOWNERZORDER);
    tip.text.clear();
}
// Sample the actual window beneath the pointer, including native child controls.
// This keeps the delay independent of repaints and broker snapshot frequency.
void StonkerWindow::updateHelp() {
    int delay = prefs.advanced.tooltipDelay();
    HWND active = GetForegroundWindow();
    if (delay < 0 || !active || (active != win && active != autoWin && active != scanWin) || GetCapture() ||
        GetAsyncKeyState(VK_LBUTTON) < 0 || capturing) {
        hideHelp();
        return;
    }
    POINT cursor;
    if (!GetCursorPos(&cursor) || GetAncestor(WindowFromPoint(cursor), GA_ROOT) != active) {
        hideHelp();
        return;
    }
    POINT pt = cursor;
    ScreenToClient(active, &pt);
    auto text = helpText(active, pt);
    bool status = active == win && onStatus(pt.x, pt.y);
    if (text != tip.text) {
        bool refresh = status && IsWindowVisible(tipWindow);
        hideHelp();
        if (refresh)
            delay = 0;
    }
    if (!tip.update(text, GetTickCount64(), delay) || IsWindowVisible(tipWindow))
        return;
    if (!tipWindow) {
        WNDCLASSA wc{};
        wc.lpfnWndProc = tipProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "stonkerHoverHelp";
        RegisterClassA(&wc);
        // Shared by independent top-level windows. Raising an owned popup can
        // raise its owner over the window whose tab is being described.
        tipWindow =
            CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT, wc.lpszClassName,
                            "", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
        if (!tipWindow)
            return;
    }
    HDC out = GetDC(tipWindow);
    auto old = SelectObject(out, fonts[0]);
    RECT rc{0, 0, status ? 500L : 345L, 0};
    tipDisplay = text;
    if (status) {
        // DrawText's word wrap alone can let a long broker identifier run off screen.
        size_t at = 0;
        while ((at = tipDisplay.find_first_not_of(" \t\r\n", at)) != string::npos) {
            auto end = tipDisplay.find_first_of(" \t\r\n", at);
            if (end == string::npos)
                end = tipDisplay.size();
            int count = 0;
            SIZE sz{};
            if (!GetTextExtentExPointA(out, tipDisplay.c_str() + at, int(end - at), rc.right, &count,
                                       nullptr, &sz) ||
                count <= 0)
                break;
            at += count;
            if (at < end)
                tipDisplay.insert(at, "\n");
        }
    }
    DrawTextA(out, tipDisplay.c_str(), -1, &rc, wrapFlags | DT_CALCRECT);
    SelectObject(out, old);
    ReleaseDC(tipWindow, out);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfo(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &mi))
        return;
    auto area = mi.rcWork;
    LONG width = min(rc.right + 26, area.right - area.left),
         height = min(rc.bottom + 18, area.bottom - area.top);
    LONG x = clamp(cursor.x + 12, area.left, area.right - width), y = cursor.y + 23;
    if (y + height > area.bottom)
        y = max(area.top, cursor.y - height - 10);
    SetWindowPos(tipWindow, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    InvalidateRect(tipWindow, nullptr, FALSE);
}
