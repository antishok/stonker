#pragma once
#include "config/advanced.hpp"
#include <cstdint>
#include <string>
struct Preferences {
    Advanced advanced;
    bool connect = true, restore = true, arm = false, tray = true, minimized = false, top = false;
    bool showHalts = true, stopAfterTrade = false, skipSizeOnly = false;
    int timeout = 3;
    template <class Read> void load(Read read) {
        advanced.load(read);
        auto flag = [&](const char *name, bool fallback) {
            return read(name, fallback ? "1" : "0") == "1";
        };
        stopAfterTrade = flag("stopAfterTrade", false);
        skipSizeOnly = flag("skipSizeOnly", false);
        showHalts = flag("showHalts", true);
        connect = flag("connectOnStartup", true);
        restore = flag("restoreTicker", true);
        arm = flag("armPaper", false) && connect && restore;
        tray = flag("tray", true);
        minimized = flag("startMinimized", false);
        top = flag("alwaysOnTop", false);
        auto raw = read("tickerTimeout", "3");
        timeout = 3;
        for (int n : {0, 2, 3, 5, 10})
            if (raw == std::to_string(n))
                timeout = n;
    }
    template <class Write> void save(Write write) const {
        advanced.save(write);
        write("stopAfterTrade", std::to_string(stopAfterTrade));
        write("skipSizeOnly", std::to_string(skipSizeOnly));
        write("showHalts", std::to_string(showHalts));
        write("connectOnStartup", std::to_string(connect));
        write("restoreTicker", std::to_string(restore));
        write("armPaper", std::to_string(arm));
        write("tray", std::to_string(tray));
        write("startMinimized", std::to_string(minimized));
        write("alwaysOnTop", std::to_string(top));
        write("tickerTimeout", std::to_string(timeout));
    }
    void toggle(int id) {
        switch (id) {
        case 88:
            skipSizeOnly = !skipSizeOnly;
            break;
        case 84:
            stopAfterTrade = !stopAfterTrade;
            break;
        case 83:
            showHalts = !showHalts;
            break;
        case 72:
            connect = !connect;
            break;
        case 73:
            restore = !restore;
            break;
        case 74:
            arm = !arm;
            if (arm)
                connect = restore = true;
            break;
        case 75:
            tray = !tray;
            break;
        case 76:
            minimized = !minimized;
            break;
        case 77:
            top = !top;
            break;
        }
        if (!connect || !restore)
            arm = false;
    }
    uint64_t deadline(uint64_t now) const { return timeout ? now + 1000 * timeout : UINT64_MAX; }
};
struct StartupArm {
    uint64_t session = 0, until = 0;
    void cancel() { session = 0; }
    void begin(uint64_t id, uint64_t now) {
        session = id;
        until = now + 30000;
    }
    bool consume(uint64_t id, uint64_t now, bool paper, bool loaded) {
        if (!session)
            return false;
        if (id > session || now >= until) {
            cancel();
            return false;
        }
        if (id != session || !loaded)
            return false;
        cancel();
        return paper;
    }
};
