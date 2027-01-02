#pragma once
#include "trading/presets.hpp"
#include <array>
#include "automation/controller.hpp"
#include <atomic>
#include <memory>
#include <thread>
#include "recording/recorder.hpp"
#include "recording/automation.hpp"
#include "recording/download.hpp"
#include "scanner/monitor.hpp"

struct Key {
    unsigned mods = 0, key = 0;
};
inline constexpr char DisarmedMessage[] = "Disarmed. Load the ticker and arm first.";
enum class Op {
    Open,
    Close,
    Load,
    Arm,
    Edit,
    Flatten,
    Fire,
    Cancel,
    Bindings,
    Watch,
    Unwatch,
    BuyNow,
    AutoExit,
    Release,
    HistoryStart,
    HistoryCancel,
    ScanStart, ScanUpdate, ScanStop, ScanSkip,
    RecordStart,
    RecordChange,
    RecordStop,
    Acknowledge
};
struct Command {
    Op op;
    scanner::Update scan;
    autom::Config config;
    hist::Request range;
    string directory;
    vector<string> symbols;
    explicit Command(Op kind = Op::Close) : op(kind) {}
    uint64_t selection = 0;
    uint64_t session = 0, revision = 0, edit = 0, pressed = 0;
    int contract = 0;
    double quantity = 0;
    int port = 0, feed = -1, action = -1, order = -1;
    bool live = false, dollars = false;
    string account, symbol, amount, limit, route;
    array<Preset, N> presets{};
    array<Key, N> global{};
};
struct Snapshot {
    hist::Display downloadInfo;
    recording::Display recordingInfo;
    scanner::Status scan;
    Engine state;
    uint64_t session = 0, revision = 0;
    bool connected = false;
};

// One producer (window), one consumer (trader). No mutex held by the UI.
struct Channel {
    static constexpr unsigned capacity = 64;
    array<Command, capacity> slots;
    atomic<unsigned> head{0}, tail{0};
    atomic<uint64_t> revision{1}, edits{0};
    atomic<bool> automating{false};
    atomic<bool> quitting{false}, editingSettings{false};
    atomic<uint64_t> selection{0};
    // Block while typing and discard input queued before the edit was cancelled.
    atomic<uint64_t> tickerBlockedThrough{0};
    atomic<Snapshot *> latest{nullptr};
    ~Channel() { delete latest.exchange(nullptr); }
    bool push(Command c) {
        unsigned p = tail.load(memory_order_relaxed);
        if (p - head.load(memory_order_acquire) >= capacity)
            return false;
        slots[p % capacity] = std::move(c);
        tail.store(p + 1, memory_order_release);
        return true;
    }
    bool pop(Command &c) {
        unsigned p = head.load(memory_order_relaxed);
        if (p == tail.load(memory_order_acquire))
            return false;
        c = std::move(slots[p % capacity]);
        head.store(p + 1, memory_order_release);
        return true;
    }
    unique_ptr<Snapshot> take() { return unique_ptr<Snapshot>(latest.exchange(nullptr)); }
    // Replace any unconsumed update. At most one snapshot waits for the UI.
    void publish(const Engine &state, uint64_t session, uint64_t revision, bool connected,
                 const recording::Display &rec = {}, const hist::Display &download = {},const scanner::Status &scan = {}) {
        auto v = make_unique<Snapshot>();
        v->scan=scan;
        v->state = state;
        v->state.transmit = {};
        v->state.observe = {};
        v->state.historyReply = {};
        v->downloadInfo = download;
        v->state.capture = {};
        v->state.autoCapture = {};
        v->state.autoAction = {};
        v->state.halts.autoRecord = {};
        v->state.recordAction = {};
        v->state.halts.record = {};
        v->recordingInfo = rec;
        v->session = session;
        v->revision = revision;
        v->connected = connected;
        delete latest.exchange(v.release());
    }
};
// MSG.time wraps every 2^32 ms. Permit one clock tick of skew, never revive stale input.
inline uint64_t hotTimestamp(uint64_t now, uint32_t stamp) {
    uint32_t age = uint32_t(now) - stamp;
    return age >= 0xfffffff0u ? now : now - age;
}
struct Trigger {
    int action;
    uint64_t pressed;
    bool matched = true;
};

// Platform supplies the broker transport, clock, wakeups and hotkeys.
// All methods below, including engine callbacks, run on the worker.
template <class Platform> class Trader {
    Channel &channel;
    Platform &io;
    Engine &state;
    autom::Controller bot;
    hist::Download download;
    recording::Recorder recorder;
    scanner::Monitor monitor{state,recorder};
    int brokerPort=0;
    bool scannerLive=false;
    string scannerAccount, scannerRoute;
    map<string,uint64_t> scannerCooldown;
    void disableTrade(string why) {
        auto &st=monitor.status;
        if(!st.trading)return;
        st.trading=false;
        st.brokerStatus=std::move(why);
        recorder.scannerEvent("-","broker.off",st.brokerStatus);
        if(!st.brokerSymbol.empty() && bot.d.active)bot.disarm(io.now());
    }
    void scannerEntry(const autom::Controller &from) {
        auto &st=monitor.status;
        if(!st.active || !st.trading || channel.quitting)return;
        const auto &name=from.market().symbol;
        auto now=io.now();
        auto skip=[&](string why){
            recorder.scannerEvent(name,"broker.skip",why);
            if(st.brokerSymbol.empty())st.brokerStatus=name+" / "+why;
        };
        if(state.account!=scannerAccount || state.live!=scannerLive || !state.ready()){
            disableTrade("Account changed"); return;
        }
        if(bot.d.active || !st.brokerSymbol.empty()){skip("Automation busy");return;}
        if(channel.editingSettings || !state.broker.fresh(now) || st.skipped(name) ||
           !monitor.input.frame.fresh(scanner::epochMs())){skip("Entry paused");return;}
        if(now<scannerCooldown[name]){skip("Broker cooldown");return;}
        if(!contains(from.market().venues,scannerRoute)){skip("Route unavailable");return;}
        bot.directory=monitor.dir;
        bot.trace=[this,name](const string &kind,const string &text){
            if(monitor.status.active)recorder.scannerEvent(name,"broker."+kind,text);
        };
        channel.automating=true;
        if(!bot.follow(from,scannerRoute,now,state.broker.seconds(now))){
            bot.trace={};
            channel.automating=false;
            skip(bot.d.alarm ? bot.d.status : "Check book, route and risk");
            return;
        }
        st.brokerSymbol=name;
        st.brokerStatus=name+" / "+bot.d.status;
        if(monitor.cfg.stopAfterTrade)st.trading=false;
    }
    void checkScannerOrder(){
        auto &st=monitor.status;
        if(st.brokerSymbol.empty())return;
        st.brokerStatus=st.brokerSymbol+" / "+bot.d.status;
        if(bot.d.active)return;
        if(bot.initial){
            bot.armed=io.now();
            bot.setCooldown(-bot.loss-bot.d.stats().lastFees);
            scannerCooldown[st.brokerSymbol]=bot.cooldownUntil;
            auto slot=monitor.slots.find(st.brokerSymbol);
            if(slot!=monitor.slots.end()){
                auto &entry=slot->second->entrySlot().bot;
                entry.cooldownUntil=bot.cooldownUntil;
                entry.s.lastTradeLost=bot.loss+bot.d.stats().lastFees>1e-8;
                auto utc=state.broker.seconds(bot.armed);
                auto period=entry.s.entry.period;
                if(period>0)entry.resumeBar=utc-utc%period+period;
                entry.signal=entry.waitingPrint=false;
            }
        }
        bot.trace={};
        st.brokerSymbol.clear();
        if(bot.d.alarm || bot.failed || bot.ledger.pending || bot.d.stats().incomplete)
            disableTrade("Entries off / "+st.brokerStatus);
    }
    recording::AutoCapture autoRec{bot};
    uint64_t session = 0, lastSend = 0, lastPaint = 0, armedAt = 0;
    Command ticket;
    bool dirty = true;
    void reportKey(string text, uint64_t rev) {
        state.keyReport = std::move(text);
        state.keyTime = io.now();
        state.keyRevision = rev;
        dirty = true;
    }
    string failure(const Command &c) {
        string key = io.failedKey >= 0 ? c.presets[io.failedKey].shortcut : "shortcut";
        return "Windows refused " + key + " (" + to_string(io.keyError) + "). " +
               (io.keyError == 1409 ? "Already registered." : "Check binding.") + " Disarmed.";
    }
    void disarm() {
        // Keep shortcut registration independent of the account and trading permission.
        if (state.armed)
            stonkerLog.add("Disarmed " + state.symbol);
        if (state.armed && state.notice.rfind("Armed for ", 0) == 0)
            state.notice = "Disarmed.";
        state.armed = false;
        ticket = Command{};
    }
    bool valid() const {
        return !channel.quitting.load() && ticket.session == session &&
               ticket.revision == channel.revision.load() && state.armed && state.ready() &&

               ticket.account == state.account && ticket.live == state.live;
    }
    // Arming belongs to this account session. Reject input for an uncommitted or loading symbol.
    bool current(uint64_t pressed) const {
        return valid() && pressed > channel.tickerBlockedThrough.load() &&
               !channel.editingSettings.load() && state.subscribed &&
               state.selection == channel.selection.load() && state.symbol == ticket.symbol;
    }
    void fire(int a, uint64_t pressed) {
        if (a < 0 || a >= N || !valid())
            return;
        auto now = io.now();
        if (pressed < armedAt || now - pressed > 250) {
            state.notice = "Expired input ignored.";
            return;
        }
        const auto &p = ticket.presets[a];
        if (p.kind == Disarm) {
            disarm();
            state.notice = "Disarmed by shortcut.";
            return;
        }
        if (!current(pressed)) {
            state.notice = "Load the ticker with Enter and wait for it to resolve.";
            return;
        }
        if(p.kind==CancelStonker || (state.managedContract(state.con) &&
           (p.kind==ExitAll || p.kind==CancelTicker)))disableTrade("Entries stopped");
        if (bot.d.active && p.kind == CancelStonker) {
            bot.disarm(now);
            cancelMatching(state, true);
            return;
        }
        if (state.managedContract(state.con)) {
            if (p.kind == ExitAll)
                bot.disarm(now, true);
            else if (p.kind == CancelTicker)
                bot.disarm(now);
            else
                state.notice = "Automation owns this ticker. Use Auto / Exit or Take over.";
            return;
        }
        if (p.kind == CancelTicker || p.kind == CancelStonker) {
            cancelMatching(state, p.kind == CancelStonker);
            return;
        }
        if (lastSend && now - lastSend < 400) {
            state.notice = "Repeated action ignored.";
            return;
        }
        if (ticket.edit != channel.edits.load()) {
            state.notice = "Ticket changed. Input ignored.";
            return;
        }
        Ticket t = p.plan(state, ticket.amount, ticket.dollars, ticket.route, now, ticket.limit);
        if (!t.error.empty()) {
            stonkerLog.add("Blocked " + p.title() + " route=" + p.venue(ticket.route) + " " +
                           state.streamInfo() + " reason=" + t.error);
            state.notice = t.error;
            return;
        }
        // Final check after pricing. A disarm or a changed edit invalidates pending work.
        if (!current(pressed) || ticket.edit != channel.edits.load() || io.now() - pressed > 250) {
            state.notice = "Ticket changed or input expired.";
            return;
        }
        state.place(t, p.venue(ticket.route));
        lastSend = now;
    }
    void flatten(const Command &c) {
        auto now = io.now();
        if (!current(c.pressed) || c.selection != state.selection || c.revision != ticket.revision ||
            c.edit != ticket.edit || ticket.edit != channel.edits.load() || c.pressed < armedAt ||
            now - c.pressed > 250 || (lastSend && now - lastSend < 400)) {
            state.notice = "Close ignored. Check arming and retry.";
            return;
        }
        if (state.managedContract(c.contract)) {
            bot.disarm(now, true);
            return;
        }
        auto it = state.portfolio.find(c.contract);
        if (it == state.portfolio.end() || !it->second.stockUSD || it->second.symbol != c.symbol ||
            c.quantity == 0 || state.pos.at(c.contract) != c.quantity) {
            state.notice = "Position changed. Review before closing.";
            return;
        }
        if (!state.allowArm()) {
            state.notice = "Live feed required on the active ticket.";
            return;
        }
        // Price on an isolated snapshot. Never switch the armed hotkey target.
        Engine target = state;
        if (c.contract != state.con) {
            if (!it->second.qualified) {
                state.notice = "Waiting for contract details on " + c.symbol;
                return;
            }
            static_cast<Market &>(target) = it->second;
        }
        const auto &p = ticket.presets[2];
        if (p.kind != ExitAll)
            return;
        auto t = p.plan(target, "", false, ticket.route, now);
        if (!t.error.empty()) {
            stonkerLog.add("Blocked portfolio exit " + target.streamInfo() +
                           " route=" + p.venue(ticket.route) + " reason=" + t.error);
            state.notice = c.symbol + " / " + t.error;
            return;
        }
        if (!current(c.pressed) || ticket.edit != channel.edits.load() || io.now() - c.pressed > 250)
            return;
        state.placeOn(target, t, p.venue(ticket.route));
        lastSend = now;
    }
    void command(Command c) {
        // Settings belong to the process, including across a failed startup connection.
        if (c.op != Op::Bindings && c.op != Op::ScanStop && c.session != session)
            return;
        if (bot.d.active && c.op == Op::Close) {
            state.notice = "Stop automation or take over first.";
            return;
        }
        switch (c.op) {
        case Op::HistoryStart:
            download.start(c.range, c.directory, io.now());
            break;
        case Op::HistoryCancel:
            download.cancel();
            break;
        case Op::ScanStart:
            if(!monitor.status.active){
                if(c.scan.trade && (channel.quitting || channel.editingSettings || bot.d.active ||
                   !monitor.status.brokerSymbol.empty() || c.directory.empty() || c.route.empty() ||
                   c.account.empty() || state.account!=c.account || state.live!=c.live ||
                   io.now()-c.pressed>1000)){
                    monitor.status.message="Trade unavailable / check Automation and account";
                    break;
                }
                if(c.scan.trade){
                    if(scannerAccount!=state.account)scannerCooldown.clear();
                    scannerRoute=c.route;
                }
                scannerAccount=state.account;
                scannerLive=state.live;
                monitor.start(c.scan,c.config,c.directory);
            }
            break;
        case Op::ScanUpdate:
            if(monitor.status.active)monitor.input.frame=std::move(c.scan.frame);
            break;
        case Op::ScanSkip:
            if(c.symbols.size()==1){
                auto &name=c.symbols.front();
                monitor.toggleSkip(name);
                if(monitor.status.skipped(name) && monitor.status.brokerSymbol==name)bot.disarm(io.now());
            }
            break;
        case Op::ScanStop:
            if(!monitor.status.brokerSymbol.empty())bot.disarm(io.now());
            monitor.stop("Stopped");
            break;
        case Op::RecordStart:
            if(monitor.status.active)break;
            recorder.start(c.symbols, c.directory, io.now());
            break;
        case Op::RecordChange:
            if(monitor.status.active)break;
            recorder.change(c.symbols, io.now());
            break;
        case Op::RecordStop:
            if(monitor.status.active)break;
            recorder.stop("manual");
            break;
        case Op::Watch:
            if(monitor.status.trading || !monitor.status.brokerSymbol.empty()){
                state.notice="Stop Scanner trading before starting Automation."; break;
            }
            if (!channel.quitting && c.selection == state.selection &&
                c.selection == channel.selection.load() && state.symbol == c.symbol &&
                state.live == c.live && state.account == c.account && io.now() - c.pressed <= 1000 &&
                !channel.editingSettings && !bot.d.active) {
                auto now = io.now();
                if (!state.broker.fresh(now)) {
                    bot.alarm("Waiting for IBKR clock sync. Try Start again after sync.");
                    break;
                }
                channel.automating = true;
                bot.directory = c.directory;
                bot.start(c.config, c.route, now, state.broker.seconds(now));
                if (bot.d.active) autoRec.start(now);
            }
            break;
        case Op::Unwatch:
            disableTrade("Entries stopped");
            bot.disarm(io.now());
            break;
        case Op::BuyNow:
            if (bot.d.active && !bot.d.exposed && !bot.d.pendingBuy && io.now() - c.pressed < 250 && bot.warm &&
                bot.lastTrade && !bot.cooling(c.pressed))
                bot.manual = true;
            break;
        case Op::AutoExit:
            disableTrade("Exit requested");
            bot.disarm(io.now(), true);
            break;
        case Op::Release:
            disableTrade("Manual control");
            if (bot.d.active) {
                bot.end("Manual control - check orders and position in TWS");
                bot.d.alarm = true;
            }
            break;
        case Op::Acknowledge:
            if (!bot.d.active && bot.ledger.pending &&
                bot.ledger.path == bot.directory + "stonker-" + state.account + ".risk" &&
                state.account == c.account && state.ready() && bot.clean() &&
                bot.ledger.save(false, bot.ledger.lost)) {
                bot.d.alarm = false;
                bot.log("Acknowledged - risk reservation retained");
            } else
                state.notice = "Cannot acknowledge. Verify connection, position, orders and risk file.";
            break;
        case Op::Bindings:
            state.keyReport.clear();
            if (c.action == 0)
                io.unbind();
            else if (!io.bindKeys(c.global)) {
                disarm();
                state.notice = failure(c);
                stonkerLog.add(state.notice);
                reportKey(state.notice, channel.revision.load());
            } else if (valid()) {
                ticket.presets = c.presets;
                ticket.route = c.route;
                ticket.global = c.global;
                armedAt = io.now();
            }
            break;
        case Op::Open:
            if (!io.active()) {
                ++session;
                if(monitor.retryAt){
                    if(c.live!=scannerLive || (!c.account.empty() && c.account!=scannerAccount) ||
                       c.port!=brokerPort)
                        monitor.stop("Scanner stopped / connection changed",false);
                    else c.account=scannerAccount;
                }
                brokerPort=c.port;
                io.open(c.live, c.port, c.account);
            }
            break;
        case Op::Close:
            download.cancel("Disconnected. Download incomplete.");
            autoRec.stop("disconnect");
            monitor.stop("Disconnected",false);
            recorder.stop("disconnect", false);
            disarm();
            ++session;
            io.stop("Disconnected. Existing orders remain at IBKR.");
            break;
        case Op::Load:
            if (state.ready() && c.selection == channel.selection.load()) {
                state.selection = c.selection;
                state.load(c.symbol);
                if (valid()) {
                    ticket.symbol = c.symbol;
                    ticket.limit.clear();
                    armedAt = io.now();
                }
            }
            break;
        case Op::Arm:
            if (state.armed || c.selection != state.selection ||
                c.selection != channel.selection.load() || c.revision != channel.revision.load() ||
                !state.ready() || !state.subscribed || c.feed != state.feed || c.live != state.live ||
                c.symbol != state.symbol || c.account != state.account)
                return;
            if (!state.allowArm()) {
                state.notice = state.feedLabel() + "  /  Live quotes required to arm.";
                return;
            }
            if (io.now() - c.pressed > 1000) {
                state.notice = "Arm request expired.";
                return;
            }
            // Rebind on arm to discard pending disarmed keystrokes and rotate Windows IDs.
            if (!io.bindKeys(c.global)) {
                state.notice = failure(c);
                stonkerLog.add(state.notice);
                reportKey(state.notice, c.revision);
                disarm();
                return;
            }
            state.keyReport.clear();
            ticket = std::move(c);
            armedAt = io.now();
            state.armed = true;
            stonkerLog.add("Armed " + state.streamInfo() + " route=" + ticket.route);
            state.notice = "Armed for " + state.symbol + ". * indicates a global shortcut.";
            break;
        case Op::Edit:
            if (valid() && c.revision == ticket.revision && c.edit > ticket.edit) {
                ticket.amount = std::move(c.amount);
                ticket.limit = std::move(c.limit);
                ticket.dollars = c.dollars;
                ticket.edit = c.edit;
                armedAt = max(armedAt, c.pressed);
            }
            break;
        case Op::Flatten:
            flatten(c);
            break;
        case Op::Fire:
            if (c.selection == state.selection && c.revision == ticket.revision && c.edit == ticket.edit)
                fire(c.action, c.pressed);
            break;
        case Op::Cancel:
            for (auto &r : state.rows)
                if (r.id == c.order && r.client == Engine::client && !r.done) {
                    if (state.managedRow(r))
                        state.notice = "Use Auto / Exit or Take over.";
                    else
                        state.cancel(r);
                    break;
                }
            break;
        }
    }

  public:
    Trader(Channel &ch, Platform &p)
        : channel(ch), io(p), state(p.e), bot(state), download(state), recorder(state) {
        monitor.onEntry=[this](const autom::Controller &from){scannerEntry(from);};
        bot.logTime = [this] { return time_t(state.broker.seconds(io.now())); };
    }
    void run() {
        while (!channel.quitting.load()) {
            try {
                io.wait((bot.d.active || monitor.status.active) ? 20 : (dirty ? 15 : 200));
                if (bot.d.active && !state.observe)
                    state.observe = [this](int id, const string &data, uint64_t now) {
                        bot.observe(id, data, now, state.broker.seconds(now));
                    };
                if (channel.quitting.load())
                    break;
                bool wasSubscribed = state.subscribed;
                // Handle socket notifications before pricing. No UI callback in this path.
                for (int batch = 0; batch < 8 && io.pollNetwork(); ++batch)
                    dirty = true;
                bot.reconcileFees();
                state.syncClock(io.now());
                if (!wasSubscribed && state.subscribed && state.armed)
                    armedAt = io.now();
                if (io.active() && !state.ready() && io.now() - io.started > 20000)
                    throw runtime_error("Sync timed out. Check login, API version and permissions.");
                if (ticket.revision && !valid()) {
                    disarm();
                    dirty = true;
                }
                Command c;
                for (unsigned n = 0; n < Channel::capacity && !channel.quitting.load() && channel.pop(c);
                     ++n) {
                    command(std::move(c));
                    dirty = true;
                }
                Trigger hot{};
                for (int n = 0; n < 32 && !channel.quitting.load() && io.nextKey(hot); ++n) {
                    if (hot.action < 0 || hot.action >= N)
                        continue;
                    if (!valid()) {
                        state.notice = DisarmedMessage;
                        reportKey(state.notice, channel.revision.load());
                        continue;
                    }
                    auto key = ticket.presets[hot.action].shortcut;
                    auto rev = ticket.revision;
                    if (!hot.matched)
                        state.notice = "Key mismatch. Input ignored.";
                    else
                        fire(hot.action, hot.pressed);
                    reportKey(key + " / " + state.notice, rev);
                    dirty = true;
                }
                if (ticket.revision && !valid()) {
                    disarm();
                    dirty = true;
                }
                if (bot.d.active) {
                    auto now = io.now();
                    if (!bot.d.exposed && !state.broker.fresh(now))
                        bot.trouble = "IBKR clock stale. Retry after sync.";
                    autoRec.cycle(now);
                    bot.step(now, state.broker.seconds(now), !channel.quitting);
                    dirty = true;
                }
                checkScannerOrder();
                if (!bot.d.active) {
                    state.observe = {};
                    channel.automating = false;
                }
                if (download.update(io.now()))
                    dirty = true;
                if (autoRec.update()) dirty = true;
                if (recorder.update(io.now()))
                    dirty = true;
                bool scanning=monitor.status.active;
                if(monitor.status.active && monitor.checkStop(scanner::epochMs()))dirty=true;
                if(monitor.retryAt && !io.active() && !channel.quitting && io.now()>=monitor.retryAt){
                    ++session;
                    monitor.status.message="Reconnecting to IBKR / waiting for sync";
                    io.open(scannerLive,brokerPort,scannerAccount);
                    dirty=true;
                }
                if(monitor.status.active&&monitor.cycle(io.now(),scanner::epochMs()))dirty=true;
                if(scanning && !monitor.status.active && !monitor.status.brokerSymbol.empty())
                    bot.disarm(io.now());
                state.checkConfirmation(io.now());
                if (!channel.quitting.load() && state.retryStream(io.now())) {

                    dirty = true;
                }
                if (!channel.quitting.load() && state.watchPositions(io.now()))
                    dirty = true;
                if (!channel.quitting.load() && state.checkHistory(io.now()))
                    dirty = true;
            } catch (const exception &ex) {
                disarm();
                ++session;
                string reason = ex.what();
                if (reason.rfind("IB ", 0) == 0)
                    reason = reason.substr(0, reason.find("  /"));
                stonkerLog.add("Worker stopped: " + reason);
                bool exposed = bot.d.exposed && !bot.d.shadow;
                string name = state.autoMarket().symbol;
                download.cancel("Disconnected. Download incomplete.");
                autoRec.stop("disconnect");
                // Only an active scanner can request a reconnect. Never restart standalone
                // automation, change accounts, or retry an explicit Close.
                if(monitor.status.active && !monitor.input.trade && !bot.d.active && !exposed && brokerPort>0 &&
                   !scannerAccount.empty() && reason.find("Account mismatch")==string::npos)
                    monitor.interrupted(io.now());
                else
                    monitor.stop("Disconnected",false);
                monitor.status.brokerSymbol.clear();
                bot.trace={};
                recorder.stop("disconnect", false);
                io.stop(ex.what());
                channel.automating = false;
                if (exposed) {
                    bot.d.alarm = true;
                    bot.log("DISCONNECTED - local stops OFF for " + name + ". Check TWS immediately");
                    state.notice = bot.d.status;
                }
                dirty = true;
            }
            // Limit history copies even if the data feed is much faster than painting.
            if (dirty && io.now() - lastPaint >= 30) {
                channel.publish(state, session, ticket.revision, io.active(), recorder.d, download.d, monitor.status);
                lastPaint = io.now();
                dirty = false;
            }
        }
        disarm();
        download.cancel("Shutdown. Download incomplete.");
        autoRec.stop("shutdown");
        monitor.stop("Shutdown",false);
        recorder.stop("shutdown", false);
        io.unbind();
        io.stop("");
    }
};
