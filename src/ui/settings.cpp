#include "ui/window.hpp"

string StonkerWindow::readIni(string key, string def) {
    char b[100]{};
    GetPrivateProfileStringA("stonker", key.c_str(), def.c_str(), b, 100, ini.c_str());
    return b;
}
void StonkerWindow::saveIni(string key, string v) {
    WritePrivateProfileStringA("stonker", key.c_str(), v.c_str(), ini.c_str());
}

string StonkerWindow::pref(int i, string suffix) { return "slot" + to_string(i) + "." + suffix; }
void StonkerWindow::applyWindowPrefs() {
    SetWindowPos(win, prefs.top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
}
void StonkerWindow::save() {
    prefs.save([this](string key, string val) { saveIni(key, val); });
    saveIni("1", value(1));
    saveIni("2", savedRoute);
    saveIni("routeVersion", "1");
    saveIni("gateway", to_string(savedGateway));
    saveIni("usd", to_string(dollars));
    saveIni("width", to_string(savedW));
    saveIni("height", to_string(savedH));
    for (int i = 0; i < N; i++) {
        auto &p = presets[i];
        auto write = [&](string k, string v) { saveIni(pref(i, k), v); };
        write("kind", to_string(p.kind));
        write("units", to_string(p.units));
        write("basis", to_string(p.basis));
        write("size", p.size);
        write("cents", p.cents);
        write("route", p.route);
        write("shortcut", p.shortcut.empty() ? "NONE" : p.shortcut);
        write("global", to_string(p.global));
    }
    saveIni("presetVersion", "2");
    for (int j = 0; j < 3; ++j)
        saveIni("appKey" + to_string(j), shortcuts[j]);
}
void StonkerWindow::readPresets() {
    for (int j = 0; j < 3; ++j)
        shortcuts[j] = readIni("appKey" + to_string(j), shortcuts[j]);
    draftKeys = shortcuts;
    bool legacy =
        readIni("presetVersion", "").empty() &&
        (!readIni("slot0.units", "").empty() || !readIni("6", "").empty() || !readIni("3", "").empty());
    if (legacy)
        presets = legacyDefaults();
    for (int i = 0; i < N; i++) {
        auto &p = presets[i];
        auto read = [&](string k, string def) { return readIni(pref(i, k), def); };
        if (legacy && i < 3) {
            p.cents = readIni(to_string(3 + i), p.cents);
            p.shortcut = readIni(to_string(6 + i), p.shortcut);
            p.global = readIni("global" + to_string(i), "0") == "1";
        }
        if (i >= 3)
            p.kind = atoi(read("kind", to_string(p.kind)).c_str());
        p.units = atoi(read("units", to_string(p.units)).c_str());
        p.basis = atoi(read("basis", to_string(p.basis)).c_str());
        p.size = read("size", p.size);
        p.cents = read("cents", p.cents);
        p.route = read("route", "");
        p.shortcut = read("shortcut", p.shortcut);
        if (p.shortcut == "NONE")
            p.shortcut = "";
        p.global = read("global", to_string(p.global)) == "1";
        if (!p.check().empty()) {
            p = i < 3 ? defaults()[i] : Preset{};
            p.shortcut = "";
            p.global = false;
        }
    }
    if (legacy && unchangedLegacy(presets))
        presets = defaults();
}

string StonkerWindow::portKey() {
    return string(gateway ? "gateway" : "tws") + (live ? "LivePort" : "PaperPort");
}
void StonkerWindow::resetPort() {
    put(6, readIni(portKey(), to_string((gateway ? 4002 : 7497) - (live ? 1 : 0))));
}
int StonkerWindow::port() {
    auto str = value(6);
    if (str.empty() || str.size() > 5 || str.find_first_not_of("0123456789") != string::npos)
        return 0;
    int n = atoi(str.c_str());
    return n <= 65535 ? n : 0;
}
Key StonkerWindow::parse(string text) {
    Key k;
    istringstream in(text);
    string word;
    if (text.empty() || text.back() == '+')
        return {};
    while (getline(in, word, '+')) {
        if (k.key)
            return {};
        if (word == "CTRL")
            k.mods |= MOD_CONTROL;
        else if (word == "ALT")
            k.mods |= MOD_ALT;
        else if (word == "SHIFT")
            k.mods |= MOD_SHIFT;
        else if (word == ";" && (k.mods & (MOD_CONTROL | MOD_ALT)))
            k.key = VK_OEM_1;
        else if (word.size() == 1 && isdigit((unsigned char)word[0]) && (k.mods & MOD_SHIFT))
            k.key = word[0];
        else if (word.size() == 1 && isalnum((unsigned char)word[0]) &&
                 (k.mods & (MOD_CONTROL | MOD_ALT)))
            k.key = word[0];
        else if (word.size() == 4 && word.substr(0, 3) == "NUM" && word[3] >= '0' && word[3] <= '9')
            k.key = VK_NUMPAD0 + word[3] - '0';
        else if (word.size() >= 2 && word[0] == 'F') {
            int f = atoi(word.c_str() + 1);
            if (f < 1 || f > 11 || word != "F" + to_string(f))
                return {};
            k.key = VK_F1 + f - 1;
        } else
            return {};
    }
    return k;
}

string StonkerWindow::keyName(int key, UINT mods) {
    string s;
    if (mods & MOD_CONTROL)
        s += "CTRL+";
    if (mods & MOD_ALT)
        s += "ALT+";
    if (mods & MOD_SHIFT)
        s += "SHIFT+";
    if (key == VK_OEM_1 && (mods & (MOD_CONTROL | MOD_ALT)))
        return s + ";";
    if ((mods & MOD_SHIFT) && key >= '0' && key <= '9')
        return s + char(key);
    if (key >= VK_F1 && key <= VK_F11)
        return s + "F" + to_string(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
        return s + "NUM" + to_string(key - VK_NUMPAD0);
    if ((mods & (MOD_CONTROL | MOD_ALT)) && ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')))
        return s + char(key);
    return "";
}
bool StonkerWindow::installKeys() {
    Key pending[3]{};
    for (int j = 0; j < 3; ++j) {
        auto k = pending[j] = parse(draftKeys[j]);
        if (!k.key || (k.key == VK_F4 && (k.mods & MOD_ALT))) {
            note = "Invalid app shortcut. Click the binding to change it.";
            return false;
        }
        for (int a = 0; a < j; ++a)
            if (pending[a].key == k.key && pending[a].mods == k.mods) {
                note = draftKeys[j] + " is assigned twice. Choose another shortcut.";
                return false;
            }
    }
    for (int j = 0; j < N; j++) {
        auto &p = draft[j];
        keys[j] = {};
        if (p.kind == Disabled)
            continue;
        string err = p.check();
        if (!err.empty()) {
            note = "Slot " + to_string(j + 1) + "  /  " + err;
            return false;
        }
        if (p.shortcut.empty())
            continue;
        Key k = parse(p.shortcut);
        if (!k.key || (k.key == VK_F4 && (k.mods & MOD_ALT))) {
            note = "Invalid shortcut in slot " + to_string(j + 1);
            return false;
        }
        for (int a = 0; a < j; a++)
            if (keys[a].key == k.key && keys[a].mods == k.mods) {
                note = "Shortcut shared by slots " + to_string(a + 1) + " and " + to_string(j + 1);
                return false;
            }
        for (auto a : pending)
            if (a.key == k.key && a.mods == k.mods) {
                note =
                    p.shortcut + " conflicts with slot " + to_string(j + 1) + ". Change one shortcut.";
                return false;
            }
        keys[j] = k;
    }
    copy(begin(pending), end(pending), appKeys);
    return true;
}

void StonkerWindow::keepSelected() {
    first =
        clamp(first, max(0, selected - layout().presets() + 1), min(selected, N - layout().presets()));
}
void StonkerWindow::stash() {
    auto &p = draft[selected];
    p.size = value(3);
    p.cents = value(4);
    p.route = overrideChoice;
}
void StonkerWindow::selectSlot(int i) {
    if (i != selected)
        editorScroll = 0;
    selected = i;
    capturing = false;
    keepSelected();
    auto &p = draft[i];
    put(3, p.size);
    put(4, p.cents);
    overrideChoice = p.route;
    SetFocus(win);
    relayout();
}
void StonkerWindow::fillBindings(Command &c) {
    c.presets = presets;
    for (int a = 0; a < N; ++a)
        if (presets[a].global)
            c.global[a] = keys[a];
}
void StonkerWindow::fillSteps() {
    for (int i = 0; i < 6; i++)
        put(10 + i, pendingPrefs.advanced.display(i));
}
bool StonkerWindow::readSteps() {
    for (int i = 0; i < 6; i++) {
        int n = Advanced::parse(value(10 + i), i >= 3);
        if (!n) {
            tab = AdvancedTab;
            relayout();
            focus(10 + i);
            note = i < 3 ? "Size steps must be whole numbers from 1 to 1000000."
                         : "Price steps must be $0.01 to $10000 with at most two decimals.";
            return false;
        }
        pendingPrefs.advanced.steps[i] = n;
    }
    return true;
}
void StonkerWindow::showPage(bool config) {
    revertTicker();
    settings = config;
    service.channel.editingSettings = config;
    editorScroll = 0;
    settingsWheel = {};
    note = "";
    Command bindings(Op::Bindings);
    bindings.route = routeChoice;
    bindings.action = config ? 0 : 1;
    if (!config)
        fillBindings(bindings);
    submit(std::move(bindings));
    capturing = false;
    EnableWindow(ed[9], !view.connected);
    EnableWindow(ed[6], !view.connected);
    if (config) {
        startup.cancel();
        pendingPrefs = prefs;
        fillSteps();
        tab = GeneralTab;
        put(7, "");
        draft = presets;
        draftKeys = shortcuts;
        selectSlot(selected);
    } else {
        relayout();
        focus(0);
    }
}

void StonkerWindow::config() {
    auto l = layout();
    int pad = l.pad(), s = l.split(), r = l.rightW(), half = r / 2;
    for (int j = 0; j < 3; ++j) {
        bool active = tab == j;
        button(j == 2 ? 79 : 70 + j, pad + 116 * j, 58, 110, 38,
               j == 0   ? "General"
               : j == 1 ? "Hotkeys"
                        : "Advanced",
               active ? white : muted, active ? field : bg);
    }
    box(pad, 97, W - 2 * pad, 1, line);
    box(pad + int(tab) * 116, 95, 110, 3, mint);
    if (tab == AdvancedTab) {
        int col = (W - 2 * pad) / 4;
        auto section = [&](const string &name, int y, int length) {
            label(pad + 5, y, length, 26, name, blue, 0);
            if (length < W - 2 * pad)
                box(pad + length, y + 13, W - 2 * pad - length, 1, line);
        };
        label(pad + 5, 101, col - 6, 28, "SIZE & PRICE", blue, 0);
        const char *titles[] = {"Plain", "Shift", "Ctrl"};
        for (int j = 0; j < 3; ++j)
            label(pad + (j + 1) * col + 10, 101, col - 12, 28, titles[j], muted, 0);
        label(pad + 6, l.stepY(0), col - 6, 40, "Order size step", white, 1);
        label(pad + 6, l.stepY(1), col - 6, 40, "Price step (USD)", white, 1);
        section("TICKER ENTRY", l.optionY(2) - 26 - l.advancedGap() / 2, 116);
        section("PORTFOLIO & ORDERS", l.optionY(3) - 26 - l.advancedGap() / 2, 166);
        int width = (W - 2 * pad - 12) / 2;
        for (int j = 0; j < Advanced::Tooltip; j++) {
            int x = pad + (j % 2) * (width + 12), y = l.optionY(j / 2);
            bool toggle = Advanced::limits[j] == 2;
            int bw = toggle ? 54 : 110;
            int option = pendingPrefs.advanced.options[j];
            box(x, y, width, 38, panel, 8);
            label(x + 9, y, width - bw - 20, 38, advancedLabels[j], white, width < 340 ? 0 : 1);
            bool enabled = toggle && option;
            button(90 + j, x + width - bw - 6, y + 4, bw, 30,
                   advancedChoices[j][option] + (toggle ? "" : "   v"),
                   enabled  ? bg
                   : toggle ? muted
                            : blue,
                   enabled ? mint : field, 0);
            if (toggle)
                hits.push_back({{x, y, x + width, y + 38}, 90 + j});
        }
        label(W - pad - 205, 58, 96, 38, advancedLabels[Advanced::Tooltip], muted, 0);
        button(98, W - pad - 110, 62, 110, 30,
               advancedChoices[Advanced::Tooltip][pendingPrefs.advanced.options[Advanced::Tooltip]] +
                   "   v",
               blue, field, 0);
        button(99, pad, H - 88, 170, 36, "Reset advanced", blue, field, 0);
    } else if (tab == GeneralTab) {
        button(63, pad, 137, 110, 40, routeChoice + "  v", blue);
        label(pad, 111, 110, 22, "Default route", muted, 0);
        label(pad + 120, 111, 200, 22, "Connection", muted, 0);
        label(pad + 335, 111, 77, 22, "API port", muted, 0);
        label(pad + 422, 111, W - pad * 2 - 422, 22,
              live ? "Account ID (required)" : "Account ID (optional)", muted, 0);
        button(30, pad + 120, 137, 110, 40, gateway ? "IB Gateway" : "TWS", blue);
        button(31, pad + 238, 137, 87, 40, live ? "LIVE" : "PAPER", live ? red : mint);

        int gap = 12, col = (W - 2 * pad - gap) / 2, right = pad + col + gap;
        label(pad, 193, col, 24, "STARTUP", muted, 0);
        label(right, 193, col, 24, "WINDOW", muted, 0);
        auto toggle = [&](int id, int x, int y, string title, bool on) {
            box(x, y, col, 40, panel, 8);
            label(x + 12, y, col - 84, 40, title, white, 1);
            button(id, x + col - 64, y + 5, 54, 30, on ? "On" : "Off", on ? bg : muted,
                   on ? (id == 74 ? gold : mint) : field, 0);
            hits.push_back({{x, y, x + col, y + 40}, id});
        };
        toggle(72, pad, 222, "Connect on startup", pendingPrefs.connect);
        toggle(73, pad, 266, "Restore last ticker", pendingPrefs.restore);
        toggle(74, pad, 310, "Arm on startup (paper)", pendingPrefs.arm);
        toggle(75, right, 222, "Minimize to tray", pendingPrefs.tray);
        toggle(76, right, 266, "Start minimized", pendingPrefs.minimized);
        toggle(77, right, 310, "Always on top", pendingPrefs.top);
        toggle(83, right, 377, "Halt indicators", pendingPrefs.showHalts);
        label(right, 350, col, 26, "TICKER", muted, 0);
        label(pad, 350, col, 26, "AUTOMATION & RECORDING", muted, 0);
        toggle(84, pad, 377, "Stop after trade", pendingPrefs.stopAfterTrade);
        toggle(88, pad, 422, "Skip size-only quotes", pendingPrefs.skipSizeOnly);
        box(right, 422, col, 40, panel, 8);
        label(right + 12, 422, col - 113, 40, "Revert ticker after", white, 1);
        button(78, right + col - 96, 427, 86, 30,
               pendingPrefs.timeout ? to_string(pendingPrefs.timeout) + " sec   v" : "Never   v", blue);
    } else {
        const string names[] = {"Arm", "Auto", "Ticker"};
        int span = (W - 2 * pad - 152) / 3;
        for (int j = 0; j < 3; ++j) {
            bool listen = capturing && captureApp == j;
            button(85 + j, pad + j * span, 104, span - 5, 30,
                   listen ? "Press keys..." : names[j] + "  /  " + draftKeys[j], listen ? gold : white,
                   field, 0);
        }
        button(68, W - pad - 144, 104, 144, 30, "Restore defaults", blue, field, 0);
        box(pad, 142, W - pad * 2, 1, line);
        label(pad, 145, s - pad, 23, "PRESETS   /   " + to_string(selected + 1) + " of " + to_string(N),
              muted, 0);
        for (int j = 0; j < l.presets(); j++) {
            int i = first + j, y = 170 + j * 36;
            const auto &p = draft[i];
            int w = s - pad - 16;
            button(200 + i, pad, y, w, 33, "", white, i == selected ? field : panel);
            if (i == selected)
                box(pad, y + 5, 3, 23, mint);
            int kw = p.shortcut.empty() ? 0 : min(w / 2, 140);
            label(pad + 9, y, w - kw - 14, 32, p.title(), p.kind == Disabled ? muted : tint(p.kind), 0);
            if (kw)
                label(pad + w - kw - 6, y, kw, 32, keyText(p), white, 0, DT_RIGHT);
        }
        button(50, pad, H - 92, 42, 34, "<");
        button(51, pad + 48, H - 92, 42, 34, ">");
        button(52, pad + 98, H - 92, s - pad - 114, 34, "+ New", mint);
        auto &p = draft[selected];
        // Scroll only the preset editor. Child edit windows move in relayout().
        const auto startHit = hits.size();
        int saved = SaveDC(dc);
        RECT viewport{s, l.editorTop, W - pad, l.editorBottom()};
        IntersectClipRect(dc, viewport.left, viewport.top, viewport.right, viewport.bottom);
        SetViewportOrgEx(dc, 0, -editorScroll, nullptr);
        label(s, 145, r, 23, "ACTION", muted, 0);
        const string kinds[] = {"Buy",           "Sell",          "Exit position",
                                "Trim position", "Cancel ticker", "Cancel all stonker",
                                "Disarm",        "Unused"};
        if (selected < 3)
            label(s, 170, half, 38, kinds[p.kind], tint(p.kind), 2);
        else
            button(53, s, 170, half - 4, 38, kinds[p.kind] + "  v", tint(p.kind), field, 0);
        if (selected >= 3)
            button(54, s + half + 4, 170, r - half - 4, 38, "Clear preset", red, field, 0);
        else
            label(s + half + 4, 170, r - half - 4, 38, "Main button", muted, 0);
        if (p.kind <= Trim) {
            label(s, 209, half, 22, "Size", muted, 0);
            string units[] = {"Ticket size", "Shares", "USD", "% of position"};
            if (p.kind <= Sell)
                button(55, s, 231, half - 4, 40, units[p.units] + "  v", blue);
            else
                label(s, 231, half, 40, p.kind == Trim ? "% of position" : "Full position", gold);
            if (fields[3].w)
                label(s + half + 4, 209, half - 4, 22,
                      (p.kind == Trim || p.units == PositionPercent) ? "Percent" : "Amount", muted, 0);
            label(s, 274, half, 22, "Limit reference", muted, 0);
            string bases[] = {"Cross", "Midpoint", "Join"};
            button(56, s, 296, half - 4, 40, bases[p.basis] + "  v", blue);
            label(s + half + 4, 274, half - 4, 22, "Buffer in cents", muted, 0);
            button(64, s, 361, half - 4, 40,
                   (overrideChoice.empty() ? string("Default") : overrideChoice) + "  v", blue);
            label(s, 339, half, 22, "Route override", muted, 0);
            label(s + half + 4, 361, r - half - 4, 40, "Default = " + routeChoice, muted, 0);
        } else {
            label(s, 225, r, 30, p.kind == Disabled ? "Choose an action above." : p.title(), white, 2);
            label(s, 259, r, 30,
                  p.kind == CancelTicker    ? "Only stonker orders for this ticker."
                  : p.kind == CancelStonker ? "All working stonker orders across tickers."
                  : p.kind == Disarm        ? "Stops new orders. Leaves working orders open."
                                            : "Choose a slot to add an action.",
                  muted, 0);
        }
        if (p.kind != Disabled) {
            label(s, 405, r, 22, "Shortcut   /   Click to record", muted, 0);
            button(57, s, 429, r - 153, 38,
                   capturing && captureApp < 0 ? "Press keys..."
                   : p.shortcut.empty()        ? "Set shortcut"
                                               : p.shortcut,
                   capturing && captureApp < 0 ? gold : white, field, 0);
            button(58, s + r - 146, 429, 50, 38, "Clear", muted, field, 0);
            button(59, s + r - 89, 429, 89, 38, p.global ? "Global" : "In app", p.global ? gold : blue,
                   field, 0);
        }
        if (p.kind <= Trim) {
            label(s, 478, r, 23, "Cross uses ask for buys and bid for sells.", muted, 0);
            label(s, 502, r, 23, "Join uses bid for buys and ask for sells.", muted, 0);
            label(s, 526, r, 23, "Buy adds the buffer. Sell subtracts it.", muted, 0);
        }
        RestoreDC(dc, saved);
        for (size_t i = startHit; i < hits.size(); ++i) {
            auto &rect = hits[i].rect;
            OffsetRect(&rect, 0, -editorScroll);
            RECT clipped{};
            IntersectRect(&clipped, &rect, &viewport);
            rect = clipped;
        }
        int range = l.maxScroll(p.kind <= Trim);
        if (range > 0) {
            int track = l.editorBottom() - l.editorTop;
            int thumb = track * track / (track + range);
            box(W - pad + 4, l.editorTop, 3, track, field);
            box(W - pad + 4, l.editorTop + editorScroll * (track - thumb) / range, 3, thumb, muted);
        }
    }
    button(60, s, H - 88, 100, 36, "Discard", muted);
    button(35, s + 110, H - 88, r - 110, 36, "Save settings", bg, mint);
    fieldBoxes();
}
