#include "ui/window.hpp"

bool StonkerWindow::validSymbol(const string &sym) {
    return !sym.empty() && sym.size() <= 12 &&
           sym.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789. ") == string::npos &&
           sym.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != string::npos;
}

string StonkerWindow::upper(string s) {
    for (char &c : s)
        c = char(toupper((unsigned char)c));
    return s;
}
string StonkerWindow::value(int idx) {
    char b[100]{};
    GetWindowTextA(ed[idx], b, 100);
    return upper(b);
}
void StonkerWindow::put(int idx, string s) { SetWindowTextA(ed[idx], s.c_str()); }

void StonkerWindow::focus(int n) {
    SetFocus(ed[n]);
    if ((n != 1 && n != 7) || prefs.advanced.options[Advanced::Select])
        SendMessage(ed[n], EM_SETSEL, 0, -1);
}
void StonkerWindow::repaint() { InvalidateRect(win, nullptr, FALSE); }

void StonkerWindow::setTicker(const string &s) {
    changingTicker = true;
    put(0, s);
    changingTicker = false;
}
HWND StonkerWindow::makeTickerList(HWND parent) {
    HWND list = CreateWindowExA(
        0, "LISTBOX", "", WS_CHILD | WS_BORDER | WS_VSCROLL | WS_CLIPSIBLINGS | LBS_NOINTEGRALHEIGHT, 0,
        0, 1, 1, parent, nullptr, nullptr, nullptr);
    if (!list)
        throw runtime_error("Cannot create ticker list.");
    SendMessage(list, WM_SETFONT, (WPARAM)fonts[2], 0);
    return list;
}
bool StonkerWindow::tickerListEvent(const MSG &msg) {
    // A second click on a dismissed row must not hit an order button underneath.
    if (msg.message == WM_LBUTTONDOWN && (msg.hwnd == win || msg.hwnd == autoWin || (autoWin && IsChild(autoWin, msg.hwnd))) && pickedAt &&
        GetTickCount64() - pickedAt <= GetDoubleClickTime() &&
        abs(msg.pt.x - lastPick.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
        abs(msg.pt.y - lastPick.y) <= GetSystemMetrics(SM_CYDOUBLECLK))
        return true;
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
                const string symbol = choices[index];
                if (suggestions == autoList) loadTicker(symbol, true);
                else { setTicker(symbol); keypress(VK_RETURN); }
            }
        }
        return true;
    }
    if (!settings && msg.message == WM_MOUSEWHEEL && !choices.empty()) {
        POINT pt{(short)LOWORD(msg.lParam), (short)HIWORD(msg.lParam)};
        RECT rect;
        GetWindowRect(suggestions, &rect);
        if (PtInRect(&rect, pt)) {
            if (typingTicker)
                tickerDeadline = prefs.deadline(GetTickCount64());
            SendMessage(suggestions, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
            return true;
        }
    }
    return false;
}
void StonkerWindow::tickerClick(HWND input) {
    if (!typingTicker)
        SendMessage(input, EM_SETSEL, 0, -1);
    else
        tickerDeadline = prefs.deadline(GetTickCount64());
    showList(typingTicker ? typed : "", input == autoTicker);
}
void StonkerWindow::completeTicker(HWND input) {
    if (!prefs.advanced.options[Advanced::Complete]) return;
    char raw[32]{};
    GetWindowTextA(input, raw, sizeof raw);
    string prefix = upper(raw);
    DWORD a = 0, b = 0;
    SendMessage(input, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    if (a != b || b != prefix.size()) return;
    auto match = recent.complete(prefix);
    if (match == prefix) return;
    auto &syncing = input == autoTicker ? syncingAutoTicker : changingTicker;
    syncing = true;
    SetWindowTextA(input, match.c_str());
    syncing = false;
    SendMessage(input, EM_SETSEL, b, -1);
}
void StonkerWindow::hideList() {
    if (!suggestions)
        return;
    if (GetCapture() == suggestions)
        ReleaseCapture();
    pressedChoice = -1;
    ShowWindow(suggestions, SW_HIDE);
    choices.clear();
}
void StonkerWindow::endTickerEdit() {
    hideList();
    if (typingTicker)
        service.channel.tickerBlockedThrough = GetTickCount64();
    typingTicker = false;
    tickerDeadline = 0;
    if (autoEditing)
        autoError.clear();
    autoEditing = false;
    syncAutoTicker();
    repaint();
}
void StonkerWindow::revertTicker() {
    if (typingTicker) {
        setTicker(lastTicker);
        if (GetFocus() == ed[0])
            SendMessage(ed[0], EM_SETSEL, 0, -1);
        note.clear();
    }
    endTickerEdit();
}
void StonkerWindow::positionList() {
    if (choices.empty())
        return;
    auto l = layout();
    int row = int(SendMessage(suggestions, LB_GETITEMHEIGHT, 0, 0));
    bool secondary = suggestions == autoList;
    SetWindowPos(suggestions, HWND_TOP, secondary ? 20 : l.pad() + 10, secondary ? 93 : 125,
                 secondary ? 158 : max(170, l.symbolW() - 10),
                 2 + max(row, 18) * min(8, int(choices.size())), SWP_SHOWWINDOW | SWP_NOACTIVATE);
}
void StonkerWindow::showList(string prefix, bool fromAuto) {
    HWND list = fromAuto ? autoList : mainList;
    if (list != suggestions) {
        hideList();
        suggestions = list;
    }
    typed = prefix;
    choices = recent.matches(typed);
    if (choices.empty()) {
        hideList();
        return;
    }
    SendMessage(suggestions, WM_SETREDRAW, FALSE, 0);
    SendMessage(suggestions, LB_RESETCONTENT, 0, 0);
    for (const auto &sym : choices)
        SendMessageA(suggestions, LB_ADDSTRING, 0, (LPARAM)sym.c_str());
    int idx = -1;
    if (!typed.empty() && prefs.advanced.options[Advanced::Complete])
        idx = int(find(choices.begin(), choices.end(), recent.complete(typed)) - choices.begin());
    SendMessage(suggestions, LB_SETCURSEL, idx, 0);
    SendMessage(suggestions, WM_SETREDRAW, TRUE, 0);
    positionList();
    InvalidateRect(suggestions, nullptr, TRUE);
}
void StonkerWindow::beginTickerEdit() {
    startup.cancel();
    service.channel.tickerBlockedThrough = UINT64_MAX;
    typingTicker = true;
    tickerDeadline = prefs.deadline(GetTickCount64());
}
void StonkerWindow::moveChoice(int direction, bool fromAuto) {
    if (choices.empty() || suggestions != (fromAuto ? autoList : mainList))
        showList(typingTicker ? typed : "", fromAuto);
    if (choices.empty())
        return;
    int i = int(SendMessage(suggestions, LB_GETCURSEL, 0, 0));
    i = i < 0 ? (direction > 0 ? 0 : int(choices.size()) - 1)
              : clamp(i + direction, 0, int(choices.size()) - 1);
    beginTickerEdit();
    SendMessage(suggestions, LB_SETCURSEL, i, 0);
    if (fromAuto) {
        autoEditing = syncingAutoTicker = true;
        SetWindowTextA(autoTicker, choices[i].c_str());
        syncingAutoTicker = false;
    } else
        setTicker(choices[i]);
    SendMessage(fromAuto ? autoTicker : ed[0], EM_SETSEL, typed.size(), -1);
}

bool StonkerWindow::numeric(int index) { return index == 1 || index == 7; }
int StonkerWindow::arrowAt(int x, int y) {
    if (settings)
        return 0;
    for (int i : {1, 7}) {
        auto b = fields[i];
        if (b.w && x >= b.x + b.w - spinWidth && x < b.x + b.w && y >= b.y && y < b.y + 40)
            return y < b.y + 20 ? i : -i;
    }
    return 0;
}
void StonkerWindow::stopSpin() {
    if (!spin.field)
        return;
    bool capture = spin.mouse;
    spin = {};
    KillTimer(win, spinTimer);
    if (capture && GetCapture() == win)
        ReleaseCapture();
    repaint();
}
int StonkerWindow::spinMod() {
    return Advanced::modifier(GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_CONTROL) < 0);
}
int StonkerWindow::mouseMod(WPARAM w) { return Advanced::modifier(w & MK_SHIFT, w & MK_CONTROL); }
bool StonkerWindow::spinOnce(int mod) {
    int index = spin.field;
    string text = value(index);
    if (index == 7 && text.empty()) {
        int seed = prefs.advanced.options[Advanced::Seed];
        double px = seed == 0               ? e.last
                    : seed == 1             ? e.bid
                    : seed == 2             ? e.ask
                    : seed == 3 && e.book() ? (e.bid + e.ask) / 2
                                            : NAN;
        if (!e.subscribed || e.symbol != value(0) || e.selection != service.channel.selection.load() ||
            !(px > 0 && px < 1e7)) {
            note = seed == 4 ? "Enter a starting price first."
                             : "Selected quote unavailable. Enter a limit price first.";
            repaint();
            return false;
        }
        text = price(px);
    }
    auto result =
        stepped(text, index == 7, dollars, spin.direction, prefs.advanced.step(index == 7, mod));
    if (result == text)
        return false;
    put(index, result);
    SendMessage(ed[index], EM_SETSEL, 0, -1);
    return true;
}
void StonkerWindow::startSpin(int signedIndex, bool mouse, int mod) {
    stopSpin();
    int index = abs(signedIndex);
    if (settings || !numeric(index) || !fields[index].w)
        return;
    if (GetFocus() != ed[index])
        focus(index);
    if (GetFocus() != ed[index])
        return;
    spin.begin(index, signedIndex > 0 ? 1 : -1, mouse, GetTickCount64(), prefs.advanced);
    if (mouse)
        SetCapture(win);
    if (!spinOnce(mod) || !SetTimer(win, spinTimer, 10, nullptr))
        stopSpin();
}
void StonkerWindow::repeatSpin() {
    if (!spin.field)
        return;
    int key = spin.mouse ? VK_LBUTTON : (spin.direction > 0 ? VK_UP : VK_DOWN);
    if (settings || GetFocus() != ed[spin.field] || GetKeyState(key) >= 0 || IsIconic(win)) {
        stopSpin();
        return;
    }
    if (spin.mouse) {
        POINT pt{};
        if (GetCapture() != win || !GetCursorPos(&pt) || !ScreenToClient(win, &pt) ||
            arrowAt(pt.x, pt.y) != spin.field * spin.direction) {
            stopSpin();
            return;
        }
    }
    if (spin.due(GetTickCount64(), prefs.advanced) && !spinOnce(spinMod()))
        stopSpin();
}
void StonkerWindow::relayout() {
    stopSpin();
    hits.clear();
    hover = down = -1;
    auto l = layout();
    int pad = l.pad(), s = l.split(), r = l.rightW();
    fields = {};
    if (!settings) {
        fields[0] = {pad + 10, 84, l.symbolW() - 10};
        fields[1] = {pad, 185, l.inputW()};
        fields[7] = {l.priceX(), 185, l.inputW()};
    } else if (tab == AdvancedTab) {
        int col = (W - 2 * pad) / 4;
        for (int i = 0; i < 6; ++i)
            fields[10 + i] = {pad + (1 + i % 3) * col + 4, l.stepY(i / 3), col - 8};
    } else if (tab == GeneralTab) {
        fields[6] = {pad + 335, 137, 77};
        fields[9] = {pad + 422, 137, min(240, W - 2 * pad - 422)};
    } else {
        editorScroll = clamp(editorScroll, 0, l.maxScroll(draft[selected].kind <= Trim));
        auto &p = draft[selected];
        if (p.kind <= Trim) {
            if (p.kind == Trim || (p.kind <= Sell && p.units != FromTicket))
                fields[3] = {s + r / 2 + 4, 231 - editorScroll, r - r / 2 - 4};
            fields[4] = {s + r / 2 + 4, 296 - editorScroll, r - r / 2 - 4};
        }
    }
    for (int i = 0; i < 16; i++)
        if (ed[i]) {
            auto b = fields[i];
            if (!b.w) {
                ShowWindow(ed[i], SW_HIDE);
                continue;
            }
            bool narrow = numeric(i) && b.w < 110;
            int left = narrow ? 4 : 8, right = i == 0 ? 22 : numeric(i) ? spinWidth + 3 : 8;
            int height = narrow ? 18 : editHeight;
            if (numeric(i)) {
                auto font = fonts[narrow ? 5 : 2];
                if ((HFONT)SendMessage(ed[i], WM_GETFONT, 0, 0) != font)
                    SendMessage(ed[i], WM_SETFONT, (WPARAM)font, TRUE);
            }
            SetWindowPos(ed[i], nullptr, b.x + left, b.y + (40 - height) / 2, b.w - left - right,
                         height + 2, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    repaint();
}

int StonkerWindow::over(LPARAM l) {
    POINT pt{(short)LOWORD(l), (short)HIWORD(l)};
    if (onStatus(pt.x, pt.y))
        return statusId;
    for (auto &b : hits)
        if (PtInRect(&b.rect, pt))
            return b.id;
    return -1;
}
