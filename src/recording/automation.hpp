#pragma once
#include "recording/recorder.hpp"
#include "automation/controller.hpp"

namespace recording {
// Passive tap. Never acquire, cancel or redirect a broker subscription here.
class AutoCapture {
    autom::Controller &bot;
    Engine &e;
    unique_ptr<Writer> file;
    vector<unique_ptr<Writer>> finishing;
    string symbol, latest;
    int contract = 0, book = 0, last = 0, minute = 0, fine = 0;
    uint64_t started = 0, quotes = 0, trades = 0, actions = 0;
    bool opened = false, minuteDone = false, fineDone = false;

    void market(int id, int req, const string &raw, wire::Msg &m) {
        if (req <= 0) return;
        const char *stream = req == book ? "l1" : req == last ? "last" :
                             req == minute ? "1min" : req == fine ? "5sec" : nullptr;
        if (!stream) return;
        // A matching first field alone does not identify a market message.
        if (id == 4) {
            file->push(id, symbol, stream, wire::i(1, req) + wire::i(3, m.n(3)));
            return;
        }
        if (req == book) {
            switch (id) {
            case 1: case 2: ++quotes; break;
            case 21: case 45: case 46: case 47: case 57: case 58: case 81: case 90: break;
            default: return;
            }
        } else if (req == last) {
            if (id != 99) return;
            if (m.n(2) == 1) ++trades;
        } else {
            if (id != 17 && id != 108) return;
            if (id == 108) (req == minute ? minuteDone : fineDone) = true;
        }
        file->push(id, symbol, stream, raw);
    }
    void detach() {
        e.autoCapture = {};
        e.autoAction = {};
        e.halts.autoRecord = {};
        bot.trace = {};
    }
    void error() {
        bot.d.recordingError = true;
        bot.d.recordingStatus = "Recording incomplete. Check disk space and permissions.";
        stonkerLog.add("Automation recording failed " + latest);
    }

  public:
    explicit AutoCapture(autom::Controller &c) : bot(c), e(c.e) {}
    ~AutoCapture() { stop("shutdown"); }
    void start(uint64_t now) {
        if (file) stop("monitor ended");
        if (!bot.d.active) return;
        const auto &m = e.autoMarket();
        started = now;
        symbol = m.symbol;
        contract = m.con;
        book = m.feed;
        last = bot.ticks;
        minute = bot.hist;
        fine = bot.fine;
        quotes = trades = actions = 0;
        opened = minuteDone = fineDone = false;
        bot.d.recordingError = false;
        try {
            auto pc = BrokerClock::pcUs();
            bool synced = e.broker.fresh(now);
            auto epoch = synced ? e.broker.ms(now) * 1000 : pc;
            string meta = "symbols=" + symbol + "\napi=" + to_string(e.protocol) +
                "\nmode=" + (e.live ? "live" : "paper") + "\nautomation=1\nclock_source=" +
                (synced ? (e.broker.coarse ? "ibkr_sec" : "ibkr_ms") : "pc") +
                "\nstart_pc_utc_us=" + to_string(pc) + "\nclock_offset_us=" + to_string(epoch - pc) +
                "\nclock_rtt_ms=" + to_string(e.broker.rtt) + "\nclock_age_ms=" +
                to_string(synced ? now - e.broker.sampled : 0) +
                "\ninitial_snapshot_events=5\nbid_age_ms=" + to_string(now - m.bt) +
                "\nask_age_ms=" + to_string(now - m.at) + "\n" + clean(bot.activation()) + "\n";
            file = make_unique<Writer>(fs::path(bot.directory) / "Recordings", meta, epoch,
                                       "_auto_" + symbol + "_" + to_string(micros()));
            latest = file->folder;
            bot.d.recordingStatus = "Starting recording " + symbol;
            stonkerLog.add("Automation recording " + latest);
            // The contract and current quote predate Start. Mark their snapshot explicitly.
            using namespace wire;
            file->push(10, symbol, "contract", i(1, contract) + s(2, stock(symbol, "SMART", contract)) +
                       s(3, s(2, fmt(m.tick, 8)) + s(4, m.venues)), 0);
            file->push(52, symbol, "contract", i(1, contract), 0);
            file->push(58, symbol, "l1", i(1, book) + i(2, m.type), 0);
            file->push(1, symbol, "l1", i(1, book) + i(2, 1) + d(3, m.bid) + s(4, to_string(m.bidShares)), 0);
            file->push(1, symbol, "l1", i(1, book) + i(2, 2) + d(3, m.ask) + s(4, to_string(m.askShares)), 0);
            e.autoCapture = [this](int id, int req, const string &raw, wire::Msg &msg, uint64_t) {
                market(id, req, raw, msg);
            };
            e.autoAction = [this](const Row &r, const string &kind) {
                if (r.con != contract || r.symbol != symbol) return;
                file->push(0, symbol, kind, actionFields(r));
                ++actions;
            };
            e.halts.autoRecord = [this](int con, const HaltState &h, string event, uint64_t t) {
                if (con == contract)
                    file->push(-1, symbol, event, h.reason() + "\t" + to_string(h.elapsed(t)) +
                               "\t" + (h.indicative > 0 ? fmt(h.indicative, 6) : ""));
            };
            bot.trace = [this](const string &kind, const string &text) {
                file->push(-3, symbol, kind, clean(text));
            };
            bot.trace("decision", bot.d.status);
        } catch (...) {
            stop("start failed");
            error();
        }
    }
    // Distinguish coalesced ticks from separate automation passes, even within one millisecond.
    void cycle(uint64_t now) {
        if (file) file->push(-3, symbol, "step", to_string(now - started) + " " + to_string(e.broker.ms(now)));
    }
    void stop(string why) {
        if (!file) return;
        detach();
        file->close(clean(why), "l1_updates=" + to_string(quotes) + "\ntrades=" + to_string(trades) +
                    "\nactions=" + to_string(actions) + "\nminute_complete=" + to_string(minuteDone) +
                    "\nfive_second_complete=" + to_string(fineDone) + "\n");
        bot.d.recordingStatus = "Saving recording " + symbol;
        finishing.push_back(std::move(file));
    }
    bool update() {
        bool changed = false;
        if (file && (!bot.d.active || file->failed || file->overflow)) {
            stop(bot.d.active ? "writer error" : "monitor ended");
            changed = true;
        }
        if (file && !opened && file->opened) {
            opened = true;
            bot.d.recordingStatus = "Recording " + symbol + "  /  Recordings";
            changed = true;
        }
        for (auto it = finishing.begin(); it != finishing.end();) {
            auto &w = **it;
            if (!w.finished) { ++it; continue; }
            bool bad = w.failed || w.overflow;
            stonkerLog.add(string("Automation recording ") + (bad ? "incomplete " : "saved ") + w.folder);
            if (w.folder == latest) {
                if (bad) error();
                else if (!bot.d.recordingError) bot.d.recordingStatus = "Saved  /  " + latest;
            }
            it = finishing.erase(it);
            changed = true;
        }
        return changed;
    }
};
} // namespace recording
