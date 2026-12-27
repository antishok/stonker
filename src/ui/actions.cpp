#include "ui/window.hpp"

int StonkerWindow::choose(vector<string> items, int current) {
    HMENU menu = CreatePopupMenu();
    for (int j = 0; j < int(items.size()); j++)
        AppendMenuA(menu, MF_STRING | (j == current ? MF_CHECKED : 0), j + 1, items[j].c_str());
    POINT pt;
    GetCursorPos(&pt);
    int result = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(menu);
    return result ? result - 1 : current;
}

bool StonkerWindow::copyReport(const string &text) {
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (!h)
        return false;
    void *dest = GlobalLock(h);
    if (!dest) {
        GlobalFree(h);
        return false;
    }
    memcpy(dest, text.c_str(), text.size() + 1);
    GlobalUnlock(h);
    if (!OpenClipboard(win)) {
        GlobalFree(h);
        return false;
    }
    bool ok = EmptyClipboard() && SetClipboardData(CF_TEXT, h);
    CloseClipboard();
    if (!ok)
        GlobalFree(h);
    return ok;
}
void StonkerWindow::action(int id) {
    if (id == statusId) {
        showHistory();
        return;
    }
    if (id == 82) {
        showRecorder();
        return;
    }
    if (id == 81) {
        showAuto();
        return;
    }
    if ((id == 1 || id == 3) && (e.automation.active || service.channel.automating)) {
        note = "Stop monitoring or take over first.";
        return;
    }
    capturing = false;
    captureApp = -1;
    if (settings && tab == HotkeysTab && id >= 85 && id <= 87) {
        captureApp = id - 85;
        capturing = true;
        SetFocus(win);
        note = "Press the new shortcut or Esc to cancel.";
        repaint();
        return;
    }
    note = "";
    repaint();
    if (id == 1 || id == 2)
        startup.cancel();
    if (settings && tab == HotkeysTab && id == 68) {
        draft = defaults();
        draftKeys = {"F5", "F6", "F1"};
        selectSlot(0);
        note = "Default shortcuts and presets loaded. Save to apply or Close to discard.";
        return;
    }
    if (settings && tab == AdvancedTab && id >= 90 && id <= 99) {
        if (id == 99) {
            pendingPrefs.advanced = Advanced{};
            fillSteps();
        } else {
            int j = id - 90;
            auto &option = pendingPrefs.advanced.options[j];
            option = Advanced::limits[j] == 2 ? !option : choose(advancedChoices[j], option);
        }
        repaint();
        return;
    }
    if (settings && (id == 70 || id == 71 || id == 79)) {
        if (tab == HotkeysTab)
            stash();
        tab = id == 79 ? AdvancedTab : id == 71 ? HotkeysTab : GeneralTab;
        settingsWheel = {};
        SetFocus(win);
        relayout();
        return;
    }
    if (settings && tab == GeneralTab && ((id >= 72 && id <= 77) || id == 83 || id == 84 || id == 88)) {
        pendingPrefs.toggle(id);
        return;
    }
    if (settings && tab == GeneralTab && id == 78) {
        vector<int> seconds = {2, 3, 5, 10, 0};
        int current = int(find(seconds.begin(), seconds.end(), pendingPrefs.timeout) - seconds.begin());
        pendingPrefs.timeout =
            seconds[choose({"2 seconds", "3 seconds", "5 seconds", "10 seconds", "Never"}, current)];
        repaint();
        return;
    }
    if (settings && (id == 63 || id == 64)) {
        auto &opt = id == 63 ? routeChoice : overrideChoice;
        auto options = destinations(e.venues, opt);
        if (id == 64)
            options.push_back("");
        vector<string> labels = options;
        if (id == 64)
            labels.back() = "Use default";
        int idx = int(find(options.begin(), options.end(), opt) - options.begin());
        int pick = choose(labels, idx);
        if (pick >= 0 && pick < int(options.size()))
            opt = options[pick];
        repaint();
        return;
    }
    if (id == 65 || id == 66) {
        positionPage = max(0, positionPage + (id == 65 ? -1 : 1));
        return;
    }
    if (id < -1) {
        if (!armed()) {
            note = "Arm the ticket before closing a position.";
            return;
        }
        if (pressedPosition.id != -(id + 1) || pressedPosition.session != view.session ||
            pressedPosition.revision != view.revision) {
            note = "Position changed. Check and retry.";
            return;
        }
        Command c(Op::Flatten);
        c.contract = -(id + 1);
        c.symbol = pressedPosition.symbol;
        c.quantity = pressedPosition.qty;
        c.pressed = inputTime();
        submit(std::move(c));
        return;
    }
    if (id == 80) {
        stonkerLog.add("Quote info copied " + e.streamInfo());
        note = copyReport(e.report(GetTickCount64()))
                   ? "Quote info copied. No account ID or orders included."
                   : "Clipboard unavailable. Try again.";
        return;
    }
    if (id == 1) {
        if (view.connected) {
            service.invalidate();
            submit(Command(Op::Close));
        } else if (!port())
            note = "Invalid API port. Check Settings.";
        else if (live && value(9).empty())
            note = "Enter your live account ID in Settings.";
        else {
            page = positionPage = 0;
            service.invalidate();
            put(7, "");
            Command c(Op::Open);
            c.live = live;
            c.port = port();
            c.account = value(9);
            submit(std::move(c));
        }
    } else if (id == 2) {
        if (armed()) {
            service.invalidate();
            note = "Disarmed.";
            return;
        }
        if (typingTicker || e.selection != service.channel.selection.load() || !e.ready() ||
            e.symbol.empty() || value(0) != e.symbol || !e.subscribed) {
            note = "Connect and load a symbol first.";
            return;
        }
        if (!e.allowArm() || live != e.live) {
            stonkerLog.add("Arm blocked " + e.streamInfo());
            note = live != e.live ? "Account mode changed. Disconnect and reconnect."
                                  : e.feedLabel() + "  /  Live quotes required to arm.";
            return;
        }
        string acct = e.account, sym = e.symbol;
        auto session = view.session;
        auto feed = e.feed;
        if (live) {
            string msg = "Enable real orders for " + acct +
                         "? Arming stays on across ticker changes. Buttons and shortcuts send "
                         "immediately. Portfolio Close can exit other holdings.";
            if (MessageBoxA(win, msg.c_str(), "Arm LIVE trading",
                            MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return;
        }
        if (e.ready() && acct == e.account && sym == e.symbol && session == view.session &&
            feed == e.feed) {
            service.invalidate();
            Command c(Op::Arm);
            c.account = acct;
            c.symbol = sym;
            c.feed = feed;
            c.live = live;
            c.dollars = dollars;
            c.amount = value(1);
            c.limit = value(7);
            c.route = routeChoice;
            fillBindings(c);
            c.pressed = GetTickCount64();
            submit(std::move(c));
        }
    } else if (id == 3) {
        priorLive = live;
        priorAccount = value(9);
        showPage(true);
    } else if (id == 4) {
        dollars = !dollars;
        ticketChanged();
        focus(1);
    } else if (id == 5)
        page = max(0, page - 1);
    else if (id == 6)
        page++;
    else if (id >= 10 && id < 10 + N) {
        if (settings || !armed()) {
            note = DisarmedMessage;
            return;
        }
        if (presets[id - 10].kind != Disarm &&
            (typingTicker || value(0) != e.symbol || e.selection != service.channel.selection.load() ||
             !e.subscribed)) {
            note = "Load the ticker with Enter and wait for it to resolve.";
            return;
        }
        page = 0;
        Command c(Op::Fire);
        c.pressed = inputTime();
        c.action = id - 10;
        submit(std::move(c));
    } else if (id == 30 || id == 31) {
        if (view.connected) {
            note = "Disconnect first.";
            return;
        }
        if (id == 30)
            gateway = !gateway;
        else {
            live = !live;
            put(9, "");
        }
        resetPort();
    } else if (id == 35) {
        stash();
        if (!readSteps())
            return;
        if (!port()) {
            tab = GeneralTab;
            relayout();
            note = "API port must be 1 to 65535.";
            return;
        }
        if (routeChoice.empty() ||
            routeChoice.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.") != string::npos) {
            note = "Enter a valid route.";
            return;
        }
        if (!installKeys()) {
            tab = HotkeysTab;
            relayout();
            return;
        }
        stonkerLog.add("Settings saved route=" + routeChoice);
        if (prefs.advanced.options[Advanced::History] !=
            pendingPrefs.advanced.options[Advanced::History])
            page = 0;
        if (prefs.advanced.options[Advanced::Closed] != pendingPrefs.advanced.options[Advanced::Closed])
            positionPage = 0;
        prefs = pendingPrefs;
        applyWindowPrefs();
        presets = draft;
        shortcuts = draftKeys;
        savedRoute = routeChoice;
        savedGateway = gateway;
        saveIni(portKey(), to_string(port()));
        save();
        showPage(false);
    } else if (id == 60) {
        gateway = savedGateway;
        live = priorLive;
        resetPort();
        put(9, priorAccount);
        routeChoice = savedRoute;
        draft = presets;
        draftKeys = shortcuts;
        if (installKeys())
            showPage(false);
    } else if (id == 61)
        quickPage = max(0, quickPage - 1);
    else if (id == 62)
        quickPage++;
    else if (id >= 200 && id < 200 + N) {
        stash();
        selectSlot(id - 200);
    } else if (id >= 50 && id <= 59) {
        stash();
        auto &p = draft[selected];
        if (id == 50 || id == 51) {
            first = clamp(first + (id == 50 ? -1 : 1) * layout().presets(), 0, N - layout().presets());
            selectSlot(first);
            return;
        }
        if (id == 52) {
            for (int i = 3; i < N; i++)
                if (draft[i].kind == Disabled) {
                    draft[i].kind = Buy;
                    draft[i].units = FixedShares;
                    selectSlot(i);
                    return;
                }
            note = "All slots in use. Clear a preset first.";
            return;
        }
        if (id == 53 && selected >= 3) {
            int v = choose({"Buy", "Sell", "Exit position", "Trim position (%)", "Cancel ticker",
                            "Cancel all stonker orders", "Disarm", "Unused"},
                           p.kind);
            if (v != p.kind) {
                p = Preset{};
                p.kind = v;
                if (v == Trim)
                    p.size = "50";
            }
        }
        if (id == 54 && selected >= 3)
            p = Preset{};
        if (id == 55) {
            vector<string> units{"Use ticket size", "Fixed shares", "Fixed USD"};
            if (p.kind == Sell)
                units.push_back("% of position");
            int next = choose(units, p.units);
            if (next == PositionPercent && p.units != next)
                p.size = "50";
            p.units = next;
        }
        if (id == 56)
            p.basis = choose({"Cross  (buy ask / sell bid)", "Midpoint", "Join  (buy bid / sell ask)"},
                             p.basis);
        if (id == 57) {
            SetFocus(win);
            capturing = true;
            note = "Press a shortcut. Esc cancels.";
            return;
        }
        if (id == 58) {
            p.shortcut = "";
            p.global = false;
        }
        if (id == 59)
            p.global = !p.global;
        selectSlot(selected);
    } else if (id >= 1000 && id - 1000 < int(e.rows.size())) {
        Command c(Op::Cancel);
        c.order = e.rows[id - 1000].id;
        submit(std::move(c));
    }
}

void StonkerWindow::keypress(int key) {

    if (key == VK_ESCAPE) {
        revertTicker();
        return;
    }
    if (key == VK_TAB) {
        vector<int> order;
        for (int i : {0, 1, 7, 6, 9, 3, 4, 10, 11, 12, 13, 14, 15})
            if (fields[i].w && IsWindowEnabled(ed[i]))
                order.push_back(i);
        for (int n = 0; n < int(order.size()); n++)
            if (ed[order[n]] == GetFocus()) {
                focus(order[(n + 1) % order.size()]);
                return;
            }
        if (!order.empty())
            focus(order.front());
        return;
    }
    if (settings) {
        if (key == VK_RETURN)
            action(35);
        return;
    }
    if (key == VK_RETURN) {
        if (GetFocus() == ed[1] || GetFocus() == ed[7]) {
            SetFocus(win);
            return;
        }
        loadTicker(value(0), false);
        return;
    }
    UINT mods = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) |
                (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) | (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
    for (int j = 0; j < N; j++)
        if (keys[j].key == UINT(key) && keys[j].mods == mods) {
            // An armed global binding has a single delivery path on the worker.
            if (!presets[j].global || !armed())
                action(10 + j);
        }
}

void StonkerWindow::loadTicker(const string &sym, bool fromAuto) {
    if (!validSymbol(sym)) {
        (fromAuto ? autoError : note) = "Enter a US stock ticker.";
        if (fromAuto)
            InvalidateRect(autoWin, nullptr, FALSE);
        repaint();
        return;
    }
    startup.cancel();
    if (settings || (fromAuto && (e.automation.active || service.channel.automating))) {
        revertTicker();
        note = "Close Settings or change the ticker in the main window.";
        return;
    }
    ++service.channel.selection;
    lastTicker = sym;
    if (fromAuto)
        setTicker(sym);
    endTickerEdit();
    put(7, "");
    note.clear();
    saveIni("lastTicker", lastTicker);
    recent.remember(sym);
    for (size_t i = 0; i < recent.items.size(); ++i)
        saveIni("recent" + to_string(i), recent.items[i]);
    if (e.ready()) {
        Command c(Op::Load);
        c.symbol = sym;
        submit(std::move(c));
    } else
        note = "Will load " + sym + " when connected.";
    if (prefs.advanced.options[Advanced::History] == 1)
        page = 0;
    if (fromAuto) {
        autoError = note;
        SetFocus(autoWin);
    } else
        focus(prefs.advanced.focusField());
    repaint();
}
