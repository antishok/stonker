#include "ui/window.hpp"

void StonkerWindow::rememberStatus(const string &text) {
    if (!statuses.changed(text))
        return;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%02u:%02u:%02u.%03u", unsigned(t.wHour), unsigned(t.wMinute),
             unsigned(t.wSecond), unsigned(t.wMilliseconds));
    statuses.add(text, stamp);
}

void StonkerWindow::showHistory() {
    hideHelp();
    if (!historyWin) {
        WNDCLASSA wc{};
        wc.lpfnWndProc = historyProc;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "stonkerStatusHistory";
        wc.hIcon = appIcon(32);
        RegisterClassA(&wc);
        historyWin = CreateWindowA(wc.lpszClassName, "stonker   /   Status history",
                                   WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                                   760, 490, win, nullptr, wc.hInstance, this);
        if (!historyWin) {
            note = "Cannot open status history.";
            return;
        }
        historyText =
            CreateWindowExA(0, "EDIT", "",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
                                ES_AUTOVSCROLL | ES_READONLY | ES_NOHIDESEL,
                            0, 0, 0, 0, historyWin, (HMENU)(INT_PTR)200, wc.hInstance, nullptr);
        if (!historyText) {
            DestroyWindow(historyWin);
            historyWin = nullptr;
            note = "Cannot create status view.";
            return;
        }
        SendMessage(historyText, EM_SETLIMITTEXT, 0, 0);
        SendMessage(historyText, WM_SETFONT, (WPARAM)fonts[1], FALSE);
        CreateWindowA("BUTTON", "Latest", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0,
                      0, 0, historyWin, (HMENU)(INT_PTR)101, wc.hInstance, nullptr);
        layoutHistory();
        SetTimer(historyWin, 1, 200, nullptr);
    }
    refreshHistory(true);
    ShowWindow(historyWin, IsIconic(historyWin) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(historyWin);
    SetFocus(historyText);
}
void StonkerWindow::layoutHistory() {
    RECT r{};
    GetClientRect(historyWin, &r);
    MoveWindow(historyText, 12, 55, max(1L, r.right - 24), max(1L, r.bottom - 67), TRUE);
    SendMessage(historyText, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(10, 10));
    MoveWindow(GetDlgItem(historyWin, 101), r.right - 96, 10, 84, 34, TRUE);
    InvalidateRect(historyWin, nullptr, FALSE);
}
void StonkerWindow::refreshHistory(bool latest) {
    if (!latest) {
        if (historyPaused || historyCount == statuses.rows.size())
            return;
        DWORD a = 0, b = 0;
        SendMessage(historyText, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        // Never disturb a selection or pull someone back to the top while reading.
        if (a != b || SendMessage(historyText, EM_GETFIRSTVISIBLELINE, 0, 0) > 0 ||
            GetCapture() == historyText) {
            historyPaused = true;
            InvalidateRect(historyWin, nullptr, FALSE);
            return;
        }
    }
    historyPaused = false;
    historyCount = statuses.rows.size();
    SetWindowTextA(historyText, statuses.formatted().c_str());
    SendMessage(historyText, EM_SETSEL, 0, 0);
    SendMessage(historyText, EM_SCROLLCARET, 0, 0);
    InvalidateRect(historyWin, nullptr, FALSE);
}
LRESULT CALLBACK StonkerWindow::historyProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE)
        SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    auto p = (StonkerWindow *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (!p)
        return DefWindowProcA(h, m, w, l);
    switch (m) {
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)l)->ptMinTrackSize = {510, 245};
        return 0;
    case WM_SIZE:
        if (p->historyText && w != SIZE_MINIMIZED)
            p->layoutHistory();
        return 0;
    case WM_TIMER:
        if (IsWindowVisible(h) && !IsIconic(h))
            p->refreshHistory(false);
        return 0;
    case WM_COMMAND:
        if (LOWORD(w) == IDCANCEL)
            ShowWindow(h, SW_HIDE);
        if (LOWORD(w) == 101 && HIWORD(w) == BN_CLICKED) {
            p->refreshHistory(true);
            SetFocus(p->historyText);
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w, white);
        SetBkColor((HDC)w, field);
        return (LRESULT)p->editBrush;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto previous = p->dc;
        p->dc = BeginPaint(h, &ps);
        SetBkMode(p->dc, TRANSPARENT);
        RECT r{};
        GetClientRect(h, &r);
        p->box(0, 0, r.right, r.bottom, bg);
        string title = p->historyPaused ? "Paused" : "Local time";
        title += "   /   " + to_string(p->historyCount) + (p->historyCount == 1 ? " message" : " messages");
        p->label(16, 10, r.right - 120, 34, title, p->historyPaused ? gold : mint, 1);
        EndPaint(h, &ps);
        p->dc = previous;
        return 0;
    }
    case WM_DRAWITEM: {
        auto item = (DRAWITEMSTRUCT *)l;
        auto previous = p->dc;
        p->dc = item->hDC;
        SetBkMode(p->dc, TRANSPARENT);
        char title[16]{};
        GetWindowTextA(item->hwndItem, title, sizeof title);
        p->box(0, 0, 84, 34, item->itemState & (ODS_SELECTED | ODS_FOCUS) ? line : field);
        p->label(0, 0, 84, 34, title, mint, 1, DT_CENTER);
        p->dc = previous;
        return TRUE;
    }
    }
    return DefWindowProcA(h, m, w, l);
}
