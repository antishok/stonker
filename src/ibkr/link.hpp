#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>
#include "trading/worker.hpp"

constexpr UINT Tray = WM_APP + 2;
struct Link {
    HANDLE wake;
    WSAEVENT net = WSACreateEvent();
    explicit Link(HANDLE handle) : wake(handle) {}
    ~Link() {
        if (inbox)
            DestroyWindow(inbox);
        if (net != WSA_INVALID_EVENT)
            WSACloseEvent(net);
    }
    uint64_t now() { return GetTickCount64(); }
    // The worker owns the message-only window. No trading input depends on the UI pump.
    HWND inbox = nullptr;
    array<Key, N> bound{};
    int keyBase = 0, failedKey = -1;
    DWORD keyError = 0;
    void unbind() {
        if (!inbox)
            return;
        for (int a = 0; a < N; ++a)
            if (bound[a].key)
                UnregisterHotKey(inbox, keyBase + a);
        bound = {};
        MSG msg;
        while (PeekMessageW(&msg, inbox, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
        }
    }
    bool bindKeys(const array<Key, N> &keys) {
        unbind();
        failedKey = -1;
        keyError = 0;
        // Rotate IDs so messages from previous bindings cannot activate a new ticket.
        keyBase = keyBase >= 0xB000 ? 100 : keyBase + N;
        for (int a = 0; a < N; ++a) {
            if (!keys[a].key)
                continue;
            if (!inbox)
                inbox = CreateWindowExW(0, L"STATIC", L"stonkerGlobalKeys", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                        nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!inbox ||
                !RegisterHotKey(inbox, keyBase + a, keys[a].mods | MOD_NOREPEAT, keys[a].key)) {
                keyError = GetLastError();
                failedKey = a;
                unbind();
                return false;
            }
            bound[a] = keys[a];
        }
        return true;
    }
    bool nextKey(Trigger &out) {
        MSG m;
        for (int n = 0; n < 64 && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE); ++n) {
            if (m.message != WM_HOTKEY) {
                DispatchMessageW(&m);
                continue;
            }
            if (!inbox || m.hwnd != inbox || m.wParam < UINT(keyBase) || m.wParam >= UINT(keyBase + N))
                continue;
            int a = int(m.wParam) - keyBase;
            if (!bound[a].key)
                continue;
            uint64_t t = now();
            out = {a, hotTimestamp(t, m.time),
                   HIWORD(m.lParam) == bound[a].key && (LOWORD(m.lParam) & 15) == bound[a].mods};
            return true;
        }
        return false;
    }
    void wait(DWORD ms) {
        HANDLE handles[] = {wake, net};
        DWORD result = MsgWaitForMultipleObjectsEx(2, handles, ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED)
            throw runtime_error("Worker wait failed.");
    }
    int apiPort = 0, version = 0;
    bool tcp = false;
    string endpoint() const { return "127.0.0.1:" + to_string(apiPort); }
    string stage() const {
        if (!tcp)
            return "TCP connect";
        if (!handshake)
            return "API handshake";
        return "v" + to_string(version) +
               (e.ready()  ? " trading"
                : e.synced ? " account sync"
                           : " start API");
    }
    string failure(int code) const {
        string prefix = endpoint() + "  /  ";
        if (!tcp && code == WSAECONNREFUSED)
            return prefix + "TCP refused (10061). Check socket clients and API port.";
        return prefix + stage() + (code ? " failed (WSA " + to_string(code) + ")" : " closed by peer") +
               (handshake ? "  /  Check TWS API log." : "  /  Check TWS API settings.");
    }
    bool pollNetwork() {
        if (!active() || WaitForSingleObject(net, 0) != WAIT_OBJECT_0)
            return false;
        WSANETWORKEVENTS events{};
        if (WSAEnumNetworkEvents(fd, net, &events))
            throw runtime_error("Socket event failed.");
        for (int bit : {FD_CONNECT_BIT, FD_WRITE_BIT, FD_READ_BIT, FD_CLOSE_BIT}) {
            if (!(events.lNetworkEvents & (1L << bit)))
                continue;
            if (events.iErrorCode[bit] || bit == FD_CLOSE_BIT)
                throw runtime_error(failure(events.iErrorCode[bit]));
            event(1L << bit);
        }
        return true;
    }
    SOCKET fd = INVALID_SOCKET;
    string input, output;
    bool handshake = false;
    uint64_t started = 0;
    Engine e;
    bool active() { return fd != INVALID_SOCKET; }
    void stop(string why) {
        if (active()) {
            if (isfinite(e.daily) || isfinite(e.realized) || isfinite(e.unrealized))
                stonkerLog.add("BrokerPnL account final realized=" + logNumber(e.realized) +
                               " daily=" + logNumber(e.daily) + " unrealized=" + logNumber(e.unrealized));
            stonkerLog.add("Connection closed " + e.streamInfo());
            closesocket(fd);
        }
        fd = INVALID_SOCKET;
        WSAResetEvent(net);
        input.clear();
        output.clear();
        handshake = false;
        e = Engine{};
        e.notice = why;
    }
    void flush() {
        while (!output.empty()) {
            int n = send(fd, output.data(), int(output.size()), 0);
            if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
                return;
            if (n <= 0)
                throw runtime_error("Write failed. Check broker before retry.");
            output.erase(0, n);
        }
    }
    void write(string bytes) {
        if (!active())
            throw runtime_error("Disconnected.");
        output += bytes;
        flush();
        if (!output.empty())
            throw runtime_error("Socket stalled. Check orders at IBKR.");
    }
    void open(bool live, int port, string account) {
        apiPort = port;
        version = 0;
        tcp = false;
        stop("Connecting to " + endpoint() + "...");
        stonkerLog.add(string("Connecting ") + (live ? "LIVE " : "PAPER ") + endpoint() + " client=37");
        e.live = live;
        e.expected = account;
        e.transmit = [this](string b) { write(b); };
        fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        started = GetTickCount64();
        if (!active() || WSAEventSelect(fd, net, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE))
            throw runtime_error("Cannot open socket.");
        int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *)&on, sizeof on);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons((u_short)port);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(fd, (sockaddr *)&addr, sizeof addr)) {
            int err = WSAGetLastError();
            if (err != WSAEWOULDBLOCK)
                throw runtime_error(failure(err));
        }
    }
    void event(long kind) {
        switch (kind) {
        case FD_CONNECT:
            tcp = true;
            e.notice = endpoint() + "  /  TCP connected. Waiting for API handshake.";
            write(wire::hello());
            break;
        case FD_WRITE:
            flush();
            break;
        case FD_READ: {
            char buf[32768];
            int n = recv(fd, buf, sizeof buf, 0);
            if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
                return;
            if (n <= 0)
                throw runtime_error(failure(n < 0 ? WSAGetLastError() : 0));
            input.append(buf, n);
            while (input.size() >= 4) {
                size_t len = wire::number(input);
                if (len > 16 * 1024 * 1024 || len < 4)
                    throw runtime_error("Bad TWS frame.");
                if (input.size() < len + 4)
                    break;
                string body = input.substr(4, len);
                input.erase(0, len + 4);
                if (!handshake) {
                    int v = atoi(body.c_str());
                    if (v < 223 || v > 228)
                        throw runtime_error("TWS returned v" + to_string(v) +
                                            ". stonker supports v223-228.");
                    size_t split = body.find(char(0));
                    if (split == string::npos || body.size() < split + 9)
                        throw runtime_error("Missing connection date.");
                    e.today = body.substr(split + 1, 8);
                    handshake = true;
                    version = v;
                    e.protocol = v;
                    stonkerLog.add("Handshake API v" + to_string(v));
                    e.notice =
                        endpoint() + "  /  API v" + to_string(v) + " connected. Waiting for account.";
                    e.start();
                } else {
                    int id = int(wire::number(body)) - 200;
                    if (id <= 0)
                        throw runtime_error("Unexpected legacy TWS message.");
                    e.receive(id, body.substr(4), GetTickCount64());
                }
            }
            break;
        }
        }
    }
};

// The controller's lifetime brackets Winsock initialization and cleanup.
struct Service {
    Channel channel;
    HANDLE wake = nullptr;
    thread worker;
    void start() {
        wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        if (!wake)
            throw runtime_error("Cannot create worker event.");
        worker = thread([this] {
            Link io(wake);
            if (io.net == WSA_INVALID_EVENT) {
                Engine error;
                error.notice = "Cannot create network event.";
                channel.quitting = true;
                channel.publish(error, 0, 0, false);
                return;
            }
            Trader<Link>(channel, io).run();
        });
    }
    void invalidate() {
        ++channel.revision;
        if (wake)
            SetEvent(wake);
    }
    bool send(Command c) {
        if (channel.quitting || !channel.push(std::move(c))) {
            invalidate();
            return false;
        }
        SetEvent(wake);
        return true;
    }
    void shutdown() {
        channel.quitting = true;
        invalidate();
        if (worker.joinable())
            worker.join();
        if (wake)
            CloseHandle(wake);
        wake = nullptr;
    }
    ~Service() { shutdown(); }
};
