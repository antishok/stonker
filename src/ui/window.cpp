#include "ui/window.hpp"
#include "ui/version.hpp"

HICON StonkerWindow::appIcon(int size) {
    return (HICON)LoadImageA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(101), IMAGE_ICON, size, size,
                             LR_SHARED);
}

bool StonkerWindow::armed() { return e.armed && view.revision == service.channel.revision.load(); }
uint64_t StonkerWindow::inputTime() {
    auto now = GetTickCount64();
    return now - DWORD(DWORD(now) - DWORD(GetMessageTime()));
}

void StonkerWindow::submit(Command c) {
    c.selection = service.channel.selection.load();
    c.edit = service.channel.edits.load();
    c.session = view.session;
    c.revision = service.channel.revision.load();
    if (!service.send(std::move(c)))
        note = "Worker unavailable or queue full. Action discarded. Disarmed.";
}
void StonkerWindow::ticketChanged() {
    if (!e.ready())
        return;
    ++service.channel.edits;
    Command c(Op::Edit);
    c.pressed = GetTickCount64();
    c.amount = value(1);
    c.limit = value(7);
    c.dollars = dollars;
    submit(std::move(c));
}

void StonkerWindow::refresh() {
    auto snapshot = service.channel.take();
    if (!snapshot)
        return;
    if ((snapshot->state.notice != e.notice || snapshot->state.armed != e.armed) && !settings)
        note = "";
    const bool justReady = snapshot->state.ready() && (!e.ready() || view.session != snapshot->session);
    bool disconnected = view.connected && !snapshot->connected;
    bool blocked = !settings && snapshot->state.keyReport == DisarmedMessage &&
                   snapshot->state.keyRevision == service.channel.revision.load() &&
                   (snapshot->state.keyTime != e.keyTime || e.keyReport != DisarmedMessage);
    bool alert = snapshot->state.automation.alarm && (!e.automation.alarm || disconnected);
    bool changed = (snapshot->state.automation.status.find("Unresolved") == 0) !=
                       (e.automation.status.find("Unresolved") == 0) ||
                   snapshot->state.automation.active != e.automation.active ||
                   snapshot->state.automation.pendingBuy != e.automation.pendingBuy ||
                   snapshot->state.automation.exposed != e.automation.exposed;
    bool recordingError = snapshot->recordingInfo.alarm && !view.recordingInfo.alarm;
    view = std::move(*snapshot);
    if (changed)
        syncAutoTicker();
    if (recordingError)
        FlashWindow(win, TRUE);
    if (alert && !e.automation.haltAlert) {
        MessageBeep(MB_ICONERROR);
        FlashWindow(win, TRUE);
        showAuto();
    }
    if (autoWin) {
        if (changed)
            autoPage(autoTab);
        InvalidateRect(autoWin, nullptr, FALSE);
    }
    if (blocked)
        note = DisarmedMessage;
    if (disconnected) {
        stopSpin();
        startup.cancel();
        put(7, "");
    }
    if (justReady && validSymbol(lastTicker) && e.symbol.empty()) {
        Command c(Op::Load);
        c.symbol = lastTicker;
        submit(std::move(c));
    }
    if (startup.consume(view.session, GetTickCount64(), e.paper() && !live,
                        e.ready() && e.subscribed && e.symbol == lastTicker) &&
        !settings && !typingTicker && !e.armed && e.allowArm())
        action(2);
    repaint();
}

void StonkerWindow::init() {
    // Load the exact header size independently of the shared tray and window icons.
    headerIcon =
        (HICON)LoadImageA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(101), IMAGE_ICON, 40, 40, 0);
    int sizes[] = {14, 16, 18, 23, 29, 15};
    for (int j = 0; j < 6; j++)
        fonts[j] =
            CreateFontA(-sizes[j], 0, 0, 0, j == 0 || j == 5 ? 400 : 600, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, j == 5 ? "Consolas" : "Segoe UI");
    HDC measure = GetDC(win);
    auto prev = SelectObject(measure, fonts[2]);
    TEXTMETRICA tm{};
    if (GetTextMetricsA(measure, &tm))
        editHeight = tm.tmHeight;
    SelectObject(measure, prev);
    ReleaseDC(win, measure);
    editBrush = CreateSolidBrush(field);
    for (int j : {0, 1, 3, 4, 6, 7, 9, 10, 11, 12, 13, 14, 15}) {
        ed[j] = CreateWindowExA(0, "EDIT", "",
                                WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_UPPERCASE | WS_TABSTOP,
                                0, 0, 1, 1, win, nullptr, nullptr, nullptr);
        SendMessage(ed[j], WM_SETFONT, (WPARAM)fonts[2], 0);
        SendMessage(ed[j], EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
        SendMessage(ed[j], EM_SETLIMITTEXT, j == 9 ? 32 : j == 7 ? 64 : 12, 0);
    }
    prefs.load([this](string key, string fallback) { return readIni(key, fallback); });
    lastTicker = upper(readIni("lastTicker", ""));
    if (!validSymbol(lastTicker))
        lastTicker.clear();
    for (int i = 19; i >= 0; --i) {
        string sym = upper(readIni("recent" + to_string(i), ""));
        if (validSymbol(sym))
            recent.remember(sym);
    }
    if (!lastTicker.empty())
        recent.remember(lastTicker);
    suggestions = CreateWindowExA(
        0, "LISTBOX", "", WS_CHILD | WS_BORDER | WS_VSCROLL | WS_CLIPSIBLINGS | LBS_NOINTEGRALHEIGHT, 0,
        0, 1, 1, win, nullptr, nullptr, nullptr);
    if (!suggestions)
        throw runtime_error("Cannot create ticker list.");
    SendMessage(suggestions, WM_SETFONT, (WPARAM)fonts[2], 0);
    if (!prefs.restore)
        lastTicker.clear();
    setTicker(lastTicker);
    put(1, readIni("1", "100"));
    savedRoute = readIni("2", "ISLAND");
    if (readIni("routeVersion", "") != "1" && savedRoute == "ARCA")
        savedRoute = "ISLAND";
    routeChoice = savedRoute;
    savedGateway = gateway = readIni("gateway", "0") == "1";
    resetPort();
    dollars = readIni("usd", "0") == "1";
    readPresets();
    draft = presets;
    tray.cbSize = sizeof tray;
    tray.hWnd = win;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.uCallbackMessage = Tray;
    tray.hIcon = appIcon(GetSystemMetrics(SM_CXSMICON));
    strcpy(tray.szTip, "stonker - restore ticket");
    if (!installKeys()) {
        string err = note;
        showPage(true);
        tab = HotkeysTab;
        relayout();
        note = err;
    } else
        showPage(false);
    SetTimer(win, 1, 250, nullptr);
    SetTimer(win, 2, 30, nullptr);
}

void StonkerWindow::restore() {
    Shell_NotifyIconA(NIM_DELETE, &tray);
    ShowWindow(win, SW_RESTORE);
    SetForegroundWindow(win);
}

LRESULT StonkerWindow::handleMessage(HWND h, UINT m, WPARAM w, LPARAM l) {
    try {
        switch (m) {
        case WM_CREATE:
            win = h;
            init();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paint();
            return 0;
        case WM_DISPLAYCHANGE:
            repaint();
            return 0;
        case spinKey:
            startSpin(int(l), false, int(w));
            return 0;
        case WM_CANCELMODE:
            stopSpin();
            break;
        case WM_ACTIVATEAPP:
            if (!w)
                stopSpin();
            if (!w && !settings)
                revertTicker();
            return 0;
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
            SetTextColor((HDC)w, white);
            SetBkColor((HDC)w, field);
            return (LRESULT)editBrush;
        case WM_COMMAND:
            if ((HWND)l == ed[1] || (HWND)l == ed[7]) {
                if (HIWORD(w) == EN_SETFOCUS && prefs.advanced.options[Advanced::Select])
                    SendMessage((HWND)l, EM_SETSEL, 0, -1);
                if (HIWORD(w) == EN_KILLFOCUS)
                    stopSpin();
            }
            if ((HWND)l == ed[0] && HIWORD(w) == EN_KILLFOCUS && !settings)
                revertTicker();
            if (settings && HIWORD(w) == EN_SETFOCUS) {
                capturing = false;
                note = "";
                repaint();
            }
            if (HIWORD(w) == EN_CHANGE && ((HWND)l == ed[0] || (HWND)l == ed[1] || (HWND)l == ed[7])) {
                if ((HWND)l == ed[0]) {
                    if (changingTicker)
                        return 0;
                    beginTickerEdit();
                    showList(value(0));
                } else
                    ticketChanged();
                note = "";
                repaint();
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(l) == HTCLIENT) {
                POINT cursor{};
                if (GetCursorPos(&cursor) && ScreenToClient(win, &cursor) &&
                    onStatus(cursor.x, cursor.y)) {
                    SetCursor(LoadCursor(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        case WM_MOUSELEAVE:
            hover = -1;
            repaint();
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
            int arrow = arrowAt(short(LOWORD(l)), short(HIWORD(l)));
            if (spin.mouse && arrow != spin.field * spin.direction)
                stopSpin();
            int p = arrow ? 500 + arrow : over(l);
            if (p != hover) {
                hover = p;
                repaint();
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            if (!settings) {
                auto b = fields[0];
                int x = short(LOWORD(l)), y = short(HIWORD(l));
                if (int arrow = arrowAt(x, y)) {
                    if (GetTickCount64() - inputTime() <= 250)
                        startSpin(arrow, true, mouseMod(w));
                    return 0;
                }
                for (int index : {1, 7}) {
                    auto a = fields[index];
                    if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + 40) {
                        if (GetFocus() != ed[index])
                            focus(index);
                        return 0;
                    }
                }
                if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + 40) {
                    focus(0);
                    showList("");
                    return 0;
                }
            }
            if (capturing) {
                capturing = false;
                note = "";
                repaint();
            }
            down = over(l);
            if (down == -1 && !settings)
                SetFocus(win);
            if (down < -1 && displayed.count(down))
                pressedPosition = displayed.at(down);
            if (GetTickCount64() - inputTime() > 250)
                down = -1;
            if (down != -1)
                SetCapture(h);
            return 0;
        case WM_LBUTTONUP: {
            if (spin.mouse) {
                stopSpin();
                return 0;
            }
            int p = down;
            down = -1;
            ReleaseCapture();
            if (p != -1 && p == over(l) && GetTickCount64() - inputTime() <= 250) {
                hover = -1;
                action(p);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (spin.mouse)
                stopSpin();
            down = -1;
            return 0;
        case WM_GETMINMAXINFO: {
            RECT bounds{0, 0, MinW, MinH};
            AdjustWindowRect(&bounds, DWORD(GetWindowLongPtr(h, GWL_STYLE)), FALSE);
            ((MINMAXINFO *)l)->ptMinTrackSize = {bounds.right - bounds.left, bounds.bottom - bounds.top};
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int dir = GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1;
            POINT mouse{(short)LOWORD(l), (short)HIWORD(l)};
            ScreenToClient(h, &mouse);
            if (settings) {
                if (tab != HotkeysTab)
                    return 0;
                auto panel = layout().settingsArea(mouse.x, mouse.y);
                int ticks = settingsWheel.steps(panel, GET_WHEEL_DELTA_WPARAM(w));
                if (!ticks)
                    return 0;
                if (panel == SettingsArea::List && !capturing) {
                    int next = clamp(selected + ticks, 0, N - 1);
                    if (next != selected) {
                        stash();
                        selectSlot(next);
                    }
                } else if (panel == SettingsArea::Editor) {
                    int offset = clamp(editorScroll + ticks * 36, 0,
                                       layout().maxScroll(draft[selected].kind <= Trim));
                    if (offset != editorScroll) {
                        editorScroll = offset;
                        relayout();
                    }
                }
            } else {
                if (prefs.advanced.options[Advanced::Wheel]) {
                    for (int i : {1, 7}) {
                        auto b = fields[i];
                        if (mouse.x >= b.x && mouse.x < b.x + b.w && mouse.y >= b.y &&
                            mouse.y < b.y + 40) {
                            if (GetFocus() == ed[i] && !spin.field) {
                                static int rem = 0, owner = 0, prevMod = 0;
                                int mod = mouseMod(w);
                                if (i != owner || mod != prevMod)
                                    rem = 0;
                                owner = i;
                                prevMod = mod;
                                rem += GET_WHEEL_DELTA_WPARAM(w);
                                int ticks = rem / WHEEL_DELTA;
                                rem %= WHEEL_DELTA;
                                if (ticks) {
                                    spin.begin(i, ticks > 0 ? 1 : -1, false, GetTickCount64(),
                                               prefs.advanced);
                                    for (int n = 0; n < abs(ticks); ++n)
                                        if (!spinOnce(mod))
                                            break;
                                    stopSpin();
                                }
                            }
                            return 0;
                        }
                    }
                }
                int &target = mouse.x < layout().ordersX() - 10 ? positionPage : page;
                target = max(0, target + dir);
                repaint();
            }
            return 0;
        }
        case WM_SIZE:
            stopSpin();
            if (w != SIZE_MINIMIZED) {
                W = LOWORD(l);
                H = HIWORD(l);
                if (w == SIZE_RESTORED) {
                    savedW = W;
                    savedH = H;
                }
                keepSelected();
                relayout();
                positionList();
            }
            if (w == SIZE_MINIMIZED && prefs.tray && Shell_NotifyIconA(NIM_ADD, &tray))
                ShowWindow(h, SW_HIDE);
            return 0;
        case Tray:
            if (l == WM_LBUTTONUP || l == WM_RBUTTONUP)
                restore();
            return 0;
        case WM_TIMER: {
            if (w == spinTimer) {
                repeatSpin();
                return 0;
            }
            if (w == 2) {
                updateHelp();
                if (typingTicker && GetTickCount64() >= tickerDeadline && GetCapture() != suggestions)
                    revertTicker();
                refresh();
                return 0;
            }
            static string tip;
            string status = "stonker  /  " + string(live ? "LIVE" : "PAPER") + "  /  " +
                            (armed() ? "ARMED " : "Disarmed ") + e.symbol;
            if (tip != status) {
                tip = status;
                lstrcpynA(tray.szTip, tip.c_str(), 128);
                if (!IsWindowVisible(win))
                    Shell_NotifyIconA(NIM_MODIFY, &tray);
            }
            repaint();
            return 0;
        }
        case WM_CLOSE:
            if (e.automation.active || service.channel.automating) {
                showAuto();
                autoError = "Stop monitoring or take over before closing stonker.";
                InvalidateRect(autoWin, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_DESTROY:
            if (tipWindow) {
                DestroyWindow(tipWindow);
                tipWindow = nullptr;
            }
            if (autoWin)
                DestroyWindow(autoWin);
            if (recWin)
                DestroyWindow(recWin);
            service.shutdown();
            stonkerLog.add("stonker exit");
            stonkerLog.stop();
            save();

            Shell_NotifyIconA(NIM_DELETE, &tray);

            if (headerIcon)
                DestroyIcon(headerIcon);
            for (auto f : fonts)
                DeleteObject(f);
            DeleteObject(editBrush);
            PostQuitMessage(0);
            return 0;
        }
    } catch (const exception &ex) {
        service.invalidate();
        note = ex.what();
        repaint();
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

int StonkerWindow::run(HINSTANCE instance, WNDPROC callback) {
    HANDLE mutex = CreateMutexA(nullptr, FALSE, "Local\\stonkerIB37");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS)
        return 1;
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data))
        return 1;
    wchar_t exe[32768]{};
    if (GetModuleFileNameW(nullptr, exe, 32768))
        stonkerLog.start(std::filesystem::path(exe).parent_path() / L"stonker.log");
    appVersion = readAppVersion(exe);
    const string title = "stonker " + appVersion;
    stonkerLog.add(title + " started");
    try {
        service.start();
    } catch (...) {
        MessageBoxA(nullptr, "Could not start trading thread.", "stonker", MB_ICONERROR);
        WSACleanup();
        return 2;
    }
    WNDCLASSA wc{};
    wc.lpfnWndProc = callback;
    wc.hInstance = instance;
    wc.lpszClassName = "stonkerTicket";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = appIcon(GetSystemMetrics(SM_CXICON));
    RegisterClassA(&wc);
    char path[MAX_PATH]{};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    ini = string(path);
    ini = ini.substr(0, ini.find_last_of("\\/") + 1) + "stonker.ini";
    RECT desk{};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &desk, 0);
    W = clamp(atoi(readIni("width", "930").c_str()), MinW, max(MinW, int(desk.right - desk.left) - 20));
    H = clamp(atoi(readIni("height", "720").c_str()), MinH, max(MinH, int(desk.bottom - desk.top) - 55));
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT r{0, 0, W, H};
    AdjustWindowRect(&r, style, FALSE);
    HWND h =
        CreateWindowA(wc.lpszClassName, (title + "   /   IBKR").c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
                      r.right - r.left, r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    if (!h) {
        service.shutdown();
        WSACleanup();
        CloseHandle(mutex);
        return 2;
    }
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)tray.hIcon);
    SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)wc.hIcon);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(h, 20, &dark, sizeof dark);
    applyWindowPrefs();
    bool minimize = prefs.minimized && !settings;
    ShowWindow(h, minimize ? SW_SHOWMINNOACTIVE : SW_SHOW);
    if (!settings) {
        if (!minimize)
            focus(0);
        if (prefs.connect) {
            action(1);
            if (prefs.arm && validSymbol(lastTicker) && port())
                startup.begin(view.session + 1, GetTickCount64());
        }
    }
    MSG msg{};
    POINT lastPick{};
    uint64_t pickedAt = 0;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN || msg.message == WM_LBUTTONDOWN ||
            msg.message == WM_RBUTTONDOWN || msg.message == WM_MOUSEWHEEL)
            hideHelp();
        if (historyWin && (msg.hwnd == historyWin || IsChild(historyWin, msg.hwnd))) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                ShowWindow(historyWin, SW_HIDE);
            } else if (msg.message == WM_KEYDOWN && msg.hwnd == historyText && msg.wParam == 'A' &&
                       GetKeyState(VK_CONTROL) < 0) {
                SendMessage(historyText, EM_SETSEL, 0, -1);
            } else if (!IsDialogMessageA(historyWin, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            continue;
        }
        if (recWin && (msg.hwnd == recWin || IsChild(recWin, msg.hwnd))) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN &&
                (msg.hwnd == recInputs[0] || msg.hwnd == recInputs[1] || msg.hwnd == recInputs[2])) {
                if (!(msg.lParam & (1L << 30)))
                    recAction(101);
                continue;
            }
            if (!IsDialogMessageA(recWin, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            continue;
        }
        // Bound shortcuts have already consumed their keydown before character translation.
        if (msg.message == WM_CHAR &&
            (msg.hwnd == win ||
             (autoWin && !autoTab && (msg.hwnd == autoWin || IsChild(autoWin, msg.hwnd))))) {
            HWND focused = GetFocus();
            bool main = msg.hwnd == win;
            bool modified = GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
                            GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
            bool editing = main ? focused != win : focused == autoTicker;
            if (startsTicker(unsigned(msg.wParam), modified, editing,
                             settings ||
                                 (!main && (e.automation.active || service.channel.automating)))) {
                HWND target = main ? ed[0] : autoTicker;
                if (main)
                    focus(0);
                else {
                    SetFocus(target);
                    SendMessage(target, EM_SETSEL, 0, -1);
                }
                if (GetFocus() == target)
                    msg.hwnd = target;
            }
        }
        if (autoWin && (msg.hwnd == autoWin || IsChild(autoWin, msg.hwnd))) {
            if (autoTab && (msg.message == WM_MOUSEWHEEL ||
                            (msg.message == WM_KEYDOWN && (msg.wParam == VK_PRIOR || msg.wParam == VK_NEXT)))) {
                HWND focus = GetFocus();
                int id = GetDlgCtrlID(focus);
                bool combo = (id >= 400 && id < 400 + autom::fieldCount) ||
                             (id >= 200 && id < 200 + autom::fieldCount && *autom::fields[id - 200].choices);
                if (!combo || !SendMessage(focus, CB_GETDROPPEDSTATE, 0, 0)) {
                    if (msg.message == WM_MOUSEWHEEL)
                        SendMessage(autoViewport, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
                    else
                        SendMessage(autoViewport, WM_VSCROLL, msg.wParam == VK_PRIOR ? SB_PAGEUP : SB_PAGEDOWN, 0);
                    continue;
                }
            }
            if (msg.message == WM_KEYDOWN && !autoTab && (msg.hwnd == autoTicker || autoEditing) &&
                (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
                if (!(msg.lParam & (1LL << 30)))
                    finishAutoTicker(msg.wParam == VK_RETURN);
                continue;
            }
            if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                int a = appAction(UINT(msg.wParam), (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) |
                                                        (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0) |
                                                        (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0));
                if (a == 1 || (a == 2 && !autoTab)) {
                    if (!(msg.lParam & (1LL << 30))) {
                        if (a == 1)
                            autoToggle();
                        else if (IsWindowEnabled(autoTicker)) {
                            SetFocus(autoTicker);
                            SendMessage(autoTicker, EM_SETSEL, 0, -1);
                        }
                    }
                    continue;
                }
            }
            if (msg.hwnd == autoTicker && msg.message == WM_LBUTTONUP && !autoEditing) {
                DispatchMessageA(&msg);
                SendMessage(autoTicker, EM_SETSEL, 0, -1);
                continue;
            }
            if (IsDialogMessageA(autoWin, &msg))
                continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            continue;
        }
        if (msg.message == WM_LBUTTONDOWN) {
            stopSpin();
            if (!settings && prefs.advanced.options[Advanced::Select] &&
                (msg.hwnd == ed[1] || msg.hwnd == ed[7]) && GetFocus() != msg.hwnd) {
                focus(msg.hwnd == ed[1] ? 1 : 7);
                continue;
            }
        }
        if ((msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) && spin.field && !spin.mouse &&
            msg.wParam == WPARAM(spin.direction > 0 ? VK_UP : VK_DOWN))
            stopSpin();
        // A second click on a dismissed row must not hit an order button underneath.
        if (msg.message == WM_LBUTTONDOWN && msg.hwnd == win && pickedAt &&
            GetTickCount64() - pickedAt <= GetDoubleClickTime() &&
            abs(msg.pt.x - lastPick.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
            abs(msg.pt.y - lastPick.y) <= GetSystemMetrics(SM_CYDOUBLECLK))
            continue;
        if (!settings && msg.hwnd == suggestions &&
            (msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONUP ||
             msg.message == WM_LBUTTONDBLCLK)) {
            auto hit = SendMessage(suggestions, LB_ITEMFROMPOINT, 0, msg.lParam);
            int index = HIWORD(hit) ? -1 : int(LOWORD(hit));
            if (index >= int(choices.size()))
                index = -1;
            if (msg.message != WM_LBUTTONUP) {
                pressedChoice = index;
                if (index >= 0) {
                    SetCapture(suggestions);
                    SendMessage(suggestions, LB_SETCURSEL, index, 0);
                }
            } else {
                bool commit = index >= 0 && index == pressedChoice && GetCapture() == suggestions;
                pressedChoice = -1;
                ReleaseCapture();
                if (commit) {
                    lastPick = msg.pt;
                    pickedAt = GetTickCount64();
                    setTicker(choices[index]);
                    keypress(VK_RETURN);
                }
            }
            continue;
        }
        if (!settings && msg.message == WM_LBUTTONDOWN && msg.hwnd != ed[0] && msg.hwnd != suggestions &&
            (typingTicker || !choices.empty())) {
            bool pending = typingTicker;
            revertTicker();
            if (pending && msg.hwnd == win && over(msg.lParam) != 2)
                continue;
        }
        if (!settings && msg.message == WM_MOUSEWHEEL && !choices.empty()) {
            POINT pt{(short)LOWORD(msg.lParam), (short)HIWORD(msg.lParam)};
            RECT rect;
            GetWindowRect(suggestions, &rect);
            if (PtInRect(&rect, pt)) {
                if (typingTicker)
                    tickerDeadline = prefs.deadline(GetTickCount64());
                SendMessage(suggestions, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
                continue;
            }
        }
        // A focused EDIT may receive wheel input even with the pointer on the other side.
        if ((settings ||
             (prefs.advanced.options[Advanced::Wheel] && (msg.hwnd == ed[1] || msg.hwnd == ed[7]))) &&
            msg.message == WM_MOUSEWHEEL && IsChild(win, msg.hwnd)) {
            SendMessageA(win, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
            continue;
        }
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
            int key = int(msg.wParam);
            if (!settings && (msg.hwnd == ed[1] || msg.hwnd == ed[7]) &&
                (key == VK_UP || key == VK_DOWN) && GetKeyState(VK_MENU) >= 0) {
                if (!(msg.lParam & (1LL << 30)) && GetTickCount64() - inputTime() <= 250)
                    SendMessage(win, spinKey, spinMod(),
                                (msg.hwnd == ed[1] ? 1 : 7) * (key == VK_UP ? 1 : -1));
                continue;
            }
            if (key != VK_CONTROL && key != VK_SHIFT)
                stopSpin();
            if (!settings && msg.hwnd == ed[0] && (key == VK_DOWN || key == VK_UP)) {
                moveChoice(key == VK_DOWN ? 1 : -1);
                continue;
            }
            bool shortcut = false;
            UINT mods = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) |
                        (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) |
                        (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
            if (settings && capturing) {
                if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (msg.lParam & (1LL << 30)))
                    continue;
                if (key == VK_ESCAPE) {
                    capturing = false;
                    note = "";
                } else {
                    auto name = keyName(key, mods);
                    if (name.empty() || (key == VK_F4 && (mods & MOD_ALT)))
                        note = "Reserved or unsupported shortcut. Try again or press Esc.";
                    else {
                        if (captureApp >= 0)
                            draftKeys[captureApp] = name;
                        else
                            draft[selected].shortcut = name;
                        capturing = false;
                        note = "";
                    }
                }
                repaint();
                continue;
            }
            // Keep normal editing shortcuts available when trading is disarmed.
            bool editKey = !armed() && mods == MOD_CONTROL && (key == 'C' || key == 'X' || key == 'Z') &&
                           (msg.hwnd == ed[0] || msg.hwnd == ed[1] || msg.hwnd == ed[7]);
            if (!settings && !editKey && (armed() || key < VK_NUMPAD0 || key > VK_NUMPAD9 || mods))
                for (int j = 0; j < N; j++)
                    if (keys[j].key == UINT(key) && keys[j].mods == mods)
                        shortcut = true;
            int app = appAction(key, mods);
            if (app >= 0 || key == VK_RETURN || key == VK_TAB || key == VK_ESCAPE || shortcut) {
                if (!(msg.lParam & (1LL << 30))) {
                    try {
                        if (app == 0)
                            action(2);
                        else if (app == 1)
                            autoToggle();
                        else if (app == 2)
                            focus(0);
                        else
                            keypress(key);
                    } catch (const exception &ex) {
                        service.invalidate();
                        note = ex.what();
                        repaint();
                    }
                }
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        if (!settings && msg.hwnd == ed[0] && msg.message == WM_LBUTTONUP) {
            if (!typingTicker) {
                focus(0);
                showList("");
            } else {
                tickerDeadline = prefs.deadline(GetTickCount64());
                showList(typed);
            }
        }
        if (prefs.advanced.options[Advanced::Complete] && msg.message == WM_CHAR && msg.hwnd == ed[0] &&
            msg.wParam >= 32 && msg.wParam < 127 && !settings) {
            string prefix = value(0);
            DWORD a = 0, b = 0;
            SendMessage(ed[0], EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
            if (a == b && b == prefix.size()) {
                auto match = recent.complete(prefix);
                if (match != prefix) {
                    setTicker(match);
                    SendMessage(ed[0], EM_SETSEL, b, -1);
                }
            }
        }
    }
    service.shutdown();
    WSACleanup();
    CloseHandle(mutex);
    return 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    static StonkerWindow app;
    return app.run(instance, [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        return app.handleMessage(h, m, w, l);
    });
}
