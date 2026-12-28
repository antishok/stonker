#include "ui/window.hpp"
#include "ui/download_progress.hpp"
#include <shobjidl.h>

// The recorder timer keeps running while hidden. Only touch Explorer on changes.
void StonkerWindow::updateDownloadProgress(bool closing) {
    const auto &d = view.downloadInfo;
    int next = download_progress::value(d.busy && !closing, d.error, d.percent);
    HWND target = download_progress::target(next, IsWindowVisible(recWin) ? recWin : nullptr,
                                            IsWindowVisible(win) ? win : nullptr);
    if (progressWindow && progressWindow != target) {
        taskbar->SetProgressState(progressWindow, TBPF_NOPROGRESS);
        progressWindow = nullptr;
        progressValue = -1;
    }
    if (closing && taskbar) {
        taskbar->Release();
        taskbar = nullptr;
    }
    if (!target || (target == progressWindow && next == progressValue))
        return;
    if (!taskbar) {
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&taskbar))))
            return;
        if (FAILED(taskbar->HrInit())) {
            taskbar->Release();
            taskbar = nullptr;
            return;
        }
    }
    progressWindow = target;
    HRESULT hr = next == download_progress::starting
                     ? taskbar->SetProgressState(target, TBPF_INDETERMINATE)
                     : taskbar->SetProgressValue(target, next, 100);
    if (SUCCEEDED(hr))
        progressValue = next;
}

namespace {
constexpr int compactHeight = 465, fullHeight = 649;
}
void StonkerWindow::expandDownload(bool expand) {
    downloadExpanded = expand;
    for (int id : {210, 211, 212, 213, 105, 106, 107})
        ShowWindow(GetDlgItem(recWin, id), expand ? SW_SHOWNA : SW_HIDE);
    RECT window{}, client{};
    GetWindowRect(recWin, &window);
    GetClientRect(recWin, &client);
    int height = window.bottom - window.top - client.bottom + (expand ? fullHeight : compactHeight);
    int y = window.top;
    MONITORINFO info{sizeof(MONITORINFO)};
    if (expand && GetMonitorInfo(MonitorFromWindow(recWin, MONITOR_DEFAULTTONEAREST), &info))
        y = max(info.rcWork.top, min(window.top, info.rcWork.bottom - height));
    SetWindowPos(recWin, nullptr, window.left, y, window.right - window.left, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(GetDlgItem(recWin, 108), nullptr, FALSE);
    InvalidateRect(recWin, nullptr, FALSE);
}
void StonkerWindow::showRecorder() {
    if (!recWin) {
        WNDCLASSA wc{};
        wc.lpfnWndProc = recProc;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = "stonkerRecorder";
        wc.hIcon = appIcon(32);
        RegisterClassA(&wc);
        RECT r{0, 0, 640, compactHeight};
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
        AdjustWindowRect(&r, style, FALSE);
        recWin = CreateWindowA(wc.lpszClassName, "stonker   /   Market recorder", style, CW_USEDEFAULT,
                               CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr,
                               wc.hInstance, this);
        if (!recWin) {
            note = "Could not open recorder.";
            return;
        }
        auto add = [&](const char *kind, int id, string title, int x, int y, int w, int h, DWORD flags) {
            auto child = CreateWindowA(kind, title.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | flags,
                                       x, y, w, h, recWin, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            SendMessage(child, WM_SETFONT, (WPARAM)fonts[1], 0);
            return child;
        };
        for (int j = 0; j < 3; ++j) {
            recInputs[j] = add("EDIT", 200 + j, readIni("record" + to_string(j), j == 0 ? e.symbol : ""),
                               21 + 204 * j, 70, 187, 30, ES_UPPERCASE | ES_AUTOHSCROLL | WS_BORDER);
            SendMessage(recInputs[j], EM_SETLIMITTEXT, 12, 0);
        }
        add("BUTTON", 101, "Start", 20, 369, 133, 36, BS_OWNERDRAW);
        add("BUTTON", 102, "Stop", 163, 369, 133, 36, BS_OWNERDRAW);
        add("BUTTON", 103, "Open folder", 314, 369, 154, 36, BS_OWNERDRAW);
        add("BUTTON", 104, "Hide", 478, 369, 142, 36, BS_OWNERDRAW);
        add("BUTTON", 108, "Historical download", 20, 417, 600, 36, BS_OWNERDRAW);
        string values[] = {e.symbol, hist::easternDate(e.broker.seconds(GetTickCount64())), "07:00",
                           "09:30"};
        int x[] = {20, 152, 348, 489}, widths[] = {120, 184, 129, 131}, limits[] = {12, 10, 5, 5};
        for (int j = 0; j < 4; ++j) {
            auto input = add("EDIT", 210 + j, values[j], x[j], 484, widths[j], 30,
                             ES_AUTOHSCROLL | WS_BORDER | (j ? 0 : ES_UPPERCASE));
            SendMessage(input, EM_SETLIMITTEXT, limits[j], 0);
        }
        add("BUTTON", 105, "Download", 20, 595, 190, 36, BS_OWNERDRAW);
        add("BUTTON", 106, "Cancel", 222, 595, 176, 36, BS_OWNERDRAW);
        add("BUTTON", 107, "Open download", 410, 595, 210, 36, BS_OWNERDRAW);
        SetTimer(recWin, 1, 300, nullptr);
    }
    if (!IsWindowVisible(recWin))
        expandDownload(false);
    updateRecorder();
    ShowWindow(recWin, SW_SHOW);
    SetForegroundWindow(recWin);
}
void StonkerWindow::updateRecorder() {
    auto &r = view.recordingInfo;
    for (HWND h : recInputs)
        EnableWindow(h, !view.scan.active && (!r.busy || r.running));
    auto &h = view.downloadInfo;
    for (int j = 0; j < 4; ++j)
        EnableWindow(GetDlgItem(recWin, 210 + j), !h.busy);
    EnableWindow(GetDlgItem(recWin, 105), !h.busy && e.ready());
    EnableWindow(GetDlgItem(recWin, 106), h.busy);
    EnableWindow(GetDlgItem(recWin, 107), !h.busy && !h.folder.empty());
    auto apply = GetDlgItem(recWin, 101);
    char title[16]{};
    GetWindowTextA(apply, title, sizeof title);
    string caption = view.scan.active ? "Scanner" : r.running ? "Apply" : "Start";
    if (caption != title)
        SetWindowTextA(apply, caption.c_str());
    EnableWindow(apply, !view.scan.active && (!r.busy || r.running) && e.ready());
    EnableWindow(GetDlgItem(recWin, 102), r.running && !view.scan.active);
    InvalidateRect(recWin, nullptr, FALSE);
}
void StonkerWindow::recAction(int id) {
    if (id == 108) {
        expandDownload(!downloadExpanded);
        return;
    }
    auto &r = view.recordingInfo;
    string dir = ini.substr(0, ini.find_last_of("\\/") + 1);
    recError.clear();
    if (id == 104 || id == IDCANCEL)
        ShowWindow(recWin, SW_HIDE);
    if (id == 105 && !view.downloadInfo.busy && e.ready()) {
        auto read = [&](int j) {
            char b[32]{};
            GetDlgItemTextA(recWin, 210 + j, b, sizeof b);
            return string(b);
        };
        Command c(Op::HistoryStart);
        c.directory = dir;
        c.range = {upper(read(0)), read(1), read(2), read(3), prefs.skipSizeOnly};
        submit(std::move(c));
        return;
    }
    if (id == 106)
        submit(Command(Op::HistoryCancel));
    if (id == 103 || id == 107) {
        auto &folder = id == 103 ? r.folder : view.downloadInfo.folder;
        auto path = filesystem::path(dir) / "Recordings";
        error_code ec;
        filesystem::create_directories(path, ec);
        if (!folder.empty() && filesystem::is_directory(path / folder, ec))
            path /= folder;
        if (ec ||
            (INT_PTR)ShellExecuteW(recWin, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
            recError = "Could not open Recordings.";
    }
    if (id == 102 && r.running && !view.scan.active)
        submit(Command(Op::RecordStop));
    if (view.scan.active || id != 101 || (r.busy && !r.running) || !e.ready())
        return;
    Command c(r.running ? Op::RecordChange : Op::RecordStart);
    c.directory = dir;
    for (auto h : recInputs) {
        char raw[32]{};
        GetWindowTextA(h, raw, sizeof raw);
        string sym = upper(raw);
        if (sym.find_first_not_of(' ') == string::npos)
            continue;
        sym = sym.substr(sym.find_first_not_of(' '));
        sym.erase(sym.find_last_not_of(' ') + 1);
        if (!validSymbol(sym) || find(c.symbols.begin(), c.symbols.end(), sym) != c.symbols.end()) {
            recError = "Enter distinct US stock symbols.";
            return;
        }
        c.symbols.push_back(sym);
    }
    if (c.symbols.empty()) {
        recError = "Enter at least one ticker.";
        return;
    }
    for (size_t j = 0; j < 3; ++j)
        saveIni("record" + to_string(j), j < c.symbols.size() ? c.symbols[j] : "");
    submit(std::move(c));
}
void StonkerWindow::paintRecorder() {
    PAINTSTRUCT ps{};
    auto out = BeginPaint(recWin, &ps);
    auto oldDC = dc;
    dc = CreateCompatibleDC(out);
    int height = downloadExpanded ? fullHeight : compactHeight;
    auto bitmap = CreateCompatibleBitmap(out, 640, height);
    auto old = SelectObject(dc, bitmap);
    SetBkMode(dc, TRANSPARENT);
    auto &r = view.recordingInfo;
    box(0, 0, 640, height, bg);
    label(20, 9, 196, 36, "Market recorder", white, 3);
    auto now = GetTickCount64();
    label(220, 10, 270, 34, e.ready() ? e.broker.label(now) : "Offline",
          e.broker.fresh(now) ? mint : muted, 0, DT_CENTER);
    unsigned t = unsigned(r.elapsed / 1000);
    char time[40]{};
    snprintf(time, sizeof time, "%02u:%02u:%02u", t / 3600, t / 60 % 60, t % 60);
    label(460, 10, 160, 34, time, r.running ? mint : muted, 2, DT_RIGHT);
    label(20, 43, 590, 22,
          view.scan.active ? "Scanner owns these feeds. Use Scanner in the main window to stop." : r.running ? "Edit or clear tickers, then press Enter or Apply. The table shows active feeds."
                    : "US stocks   /   Level 1 quotes and tick-by-tick Last trades",
          muted, 0);
    string state = r.status;
    if (r.pcStart && !r.folder.empty())
        state += "   /   PC start time";
    if (!r.busy && r.folder.empty() && !r.alarm && e.ready())
        state = "Ready   /   Enter one to three tickers";
    label(20, 108, 600, 32, recError.empty() ? state : recError,
          !recError.empty() || r.alarm || r.pcStart ? gold
          : r.running                               ? mint
                                                    : white,
          1);
    box(20, 146, 600, 134, panel, 10);
    const int x[] = {32, 145, 308, 416, 520, 612};
    string headers[] = {"Ticker", "Feed", "L1 updates", "Trades", "Last event"};
    for (int j = 0; j < 5; j++)
        label(x[j], 148, x[j + 1] - x[j] - 6, 26, headers[j], muted, 0, j < 2 ? DT_LEFT : DT_RIGHT);
    int y = 176;
    if (r.feeds.size() > 3) {
        // The manual editor has three slots. Show a compact feed list during scanner use.
        box(20, 146, 600, 134, panel, 10);
        for (int i = 0; i < int(r.feeds.size()); ++i) {
            const auto &f = r.feeds[i];
            int left = 32 + (i / 5) * 296, top = 152 + (i % 5) * 24;
            const auto &halt = e.halts.get(f.con);
            string state = prefs.showHalts && r.running && halt.visible(now) ? halt.banner(now) : f.state();
            label(left, top, 100, 24, f.symbol, white, 1);
            label(left + 100, top, 180, 24, state, state == "Live" ? mint : gold, 1);
        }
    } else for (auto &f : r.feeds) {
        auto &h = e.halts.get(f.con);
        if (prefs.showHalts && r.running && h.visible(now)) {
            auto accent = h.active() ? red : mint;
            label(x[0], y, 109, 31, f.symbol, accent, 1);
            label(x[1], y, 460, 31, h.banner(now), accent, 1);
            y += 32;
            continue;
        }
        string age =
            f.recent && r.running ? to_string((GetTickCount64() - f.recent) / 1000) + "s ago" : "-";
        string cells[] = {f.symbol, f.state(), to_string(f.updates), to_string(f.trades), age};
        for (int j = 0; j < 5; j++)
            label(x[j], y, x[j + 1] - x[j] - 6, 31, cells[j],
                  j == 1 ? (cells[j] == "Live" ? mint : gold) : white, 1, j < 2 ? DT_LEFT : DT_RIGHT);
        y += 32;
    }
    label(20, 286, 600, 24,
          r.monitorOnly ? "Monitoring only. Record is off." : r.folder.empty()
              ? "Each session gets its own folder beside stonker.exe."
              : "Recordings / " + r.folder + "     |     " + to_string(r.actions) + " action records",
          white, 0);
    label(20, 310, 600, 23, r.monitorOnly ? "" : "stonker orders and fills for these tickers are saved on a separate track.",
          muted, 0);
    label(20, 332, 600, 23, r.monitorOnly ? "Hide keeps monitoring." : "Hide keeps recording. Disconnecting or quitting stonker ends the session.",
          muted, 0);
    if (downloadExpanded) {
        auto &h = view.downloadInfo;
        label(20, 460, 120, 22, "Ticker", muted, 0);
        label(152, 460, 185, 22, "Date  (YYYY-MM-DD)", muted, 0);
        label(348, 460, 130, 22, "From  (ET)", muted, 0);
        label(489, 460, 130, 22, "Until  (ET)", muted, 0);
        if (!h.status.empty()) {
            label(20, 519, 600, 32, h.error ? "Download incomplete" : h.status, h.error ? gold : white,
                  0);
            box(20, 558, 600, 4, line);
            if (h.percent)
                box(20, 558, 6 * h.percent, 4, mint);
        }
        label(20, 563, 600, 27, h.error ? h.status : h.detail, h.error ? gold : muted, 0);
    }
    BitBlt(out, 0, 0, 640, height, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    dc = oldDC;
    EndPaint(recWin, &ps);
}
LRESULT CALLBACK StonkerWindow::recProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE)
        SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    auto p = (StonkerWindow *)GetWindowLongPtr(h, GWLP_USERDATA);
    if (!p)
        return DefWindowProcA(h, m, w, l);
    if (p->taskbarCreated && m == p->taskbarCreated) {
        p->progressValue = -1;
        return 0;
    }
    switch (m) {
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        p->updateDownloadProgress();
        if (IsWindowVisible(h))
            p->updateRecorder();
        return 0;
    case WM_PAINT:
        p->paintRecorder();
        return 0;
    case WM_COMMAND:
        if (HIWORD(w) == BN_CLICKED && LOWORD(w) < 200) {
            p->recAction(LOWORD(w));
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_DRAWITEM: {
        auto item = (DRAWITEMSTRUCT *)l;
        auto previous = p->dc;
        p->dc = item->hDC;
        SetBkMode(p->dc, TRANSPARENT);
        char title[40]{};
        GetWindowTextA(item->hwndItem, title, sizeof title);
        int w = item->rcItem.right;
        auto color = item->itemState & ODS_DISABLED             ? muted
                     : item->CtlID == 101 || item->CtlID == 105 ? mint
                     : item->CtlID == 410 || item->CtlID == 102 || item->CtlID == 106 ? red
                                                                : white;
        p->box(0, 0, w, 36, item->itemState & (ODS_SELECTED | ODS_FOCUS) ? line : field);
        if (item->CtlID == 108) {
            p->label(12, 0, w - 55, 36, title, white, 1);
            p->box(w - 30, 17, 14, 2, mint);
            if (!p->downloadExpanded)
                p->box(w - 24, 11, 2, 14, mint);
        } else
            p->label(0, 0, w, 36, title, color, 1, DT_CENTER);
        p->dc = previous;
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        auto context = (HDC)w;
        SetTextColor(context, white);
        SetBkColor(context, field);
        return (LRESULT)p->editBrush;
    }
    }
    return DefWindowProcA(h, m, w, l);
}

#include "ui/scanner.inc"
