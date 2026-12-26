// Offline historical feed for stonker's production automation controller.
#include "automation/controller.hpp"
#include <iostream>
#include <random>
#include <set>

namespace {
using namespace autom;
void require(bool ok, const string &message) {
    if (!ok) throw runtime_error(message);
}

struct Quote {
    double bid, ask;
    int bids, asks;
};
struct Second {
    vector<Quote> quotes;
    vector<string> trades;
};
struct Tape {
    string symbol;
    Stamp start;
    double tick = 0;
    vector<Second> seconds;
    vector<pair<string, string>> bars;
    int lastId = 0;
};

int digit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    throw runtime_error("invalid hex");
}

string decode(const string &hex) {
    require(!hex.empty() && hex.size() % 2 == 0, "invalid hex length");
    string bytes(hex.size()/2, 0);
    for (size_t j = 0; j < bytes.size(); ++j)
        bytes[j] = char(16 * digit(hex[2*j]) + digit(hex[2*j+1]));
    return bytes;
}

// Historical exports emit a bid and ask pair for each quote. The separate
// size messages duplicate the sizes already present in the price messages.
void load(Tape &t, long long events, long long quotes, long long trades) {
    string line;
    getline(cin, line);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    require(line == "seq\telapsed_us\tsymbol\tstream\tmessage_id\tprotobuf_hex", "bad market header");
    long long rows = 0, prev = 0;
    double bid = 0;
    int size = 0;
    bool waiting = false;
    while (getline(cin, line)) {
        istringstream row(line);
        string symbol, stream, hex, tail;
        long long seq, us;
        int id;
        ++rows;
        try {
            require(bool(row >> seq >> us >> symbol >> stream >> id >> hex) && !(row >> tail),
                    "malformed event");
            require(seq == rows && symbol == t.symbol && us >= prev && us % 1000000 == 0 &&
                    us/1000000 < (Stamp)t.seconds.size(), "bad sequence, symbol or time");
            string raw = decode(hex);
            wire::Msg msg(raw);
            auto &sec = t.seconds[us/1000000];
            if (id == 10) {
                t.tick = decimal(wire::Msg(msg.t(3)).t(2));
            } else if (id == 17) {
                require(!us && (stream == "1min" || stream == "5sec"), "unexpected history");
                t.bars.emplace_back(stream, std::move(raw));
            } else if (id == 1) {
                double px = msg.real(3), volume = decimal(msg.t(4));
                require(isfinite(px) && volume >= 0 && volume <= 2147483647, "bad quote");
                if (msg.n(2) == 1) {
                    require(!waiting, "missing ask");
                    bid = px;
                    size = int(volume);
                    waiting = true;
                } else {
                    require(waiting && prev == us && msg.n(2) == 2, "unpaired quote");
                    sec.quotes.push_back({bid, px, size, int(volume)});
                    waiting = false;
                    --quotes;
                }
            } else if (id == 99) {
                --trades;
                wire::Msg trade(msg.t(3)), flags(trade.t(2));
                require(Stamp(trade.ints[1]) == t.start + us/1000000, "trade timestamp mismatch");
                if (msg.n(2) == 1 && !flags.n(1) && !flags.n(2) &&
                    trade.real(3) > 0 && decimal(trade.t(4)) > 0) {
                    if (!t.lastId) t.lastId = msg.n(1);
                    require(msg.n(1) == t.lastId, "multiple Last streams");
                    sec.trades.push_back(std::move(raw));
                }
            } else {
                require(id == 2 || id == 52 || id == 58 || id == 108, "unsupported message");
            }
            prev = us;
        } catch (const exception &e) {
            throw runtime_error("market event " + to_string(rows) + ": " + e.what());
        }
    }
    require(cin.eof() && !waiting && rows == events && !quotes && !trades, "incomplete event counts");
    require(isfinite(t.tick) && t.tick > 0 && !t.bars.empty(), "missing tick or warm-up");
}

using Slots = array<int, 2>;
vector<Slots> schedule(const Tape &t, bool shifted, int seed) {
    // Preserve within-stream order. Only counts per 20 ms slot are randomized.
    mt19937 rng(777u + seed);
    vector<Slots> slots(t.seconds.size()*50);
    for (size_t k = 0; k < t.seconds.size(); ++k) {
        for (int side : {0, 1}) {
            const auto &sec = t.seconds[k];
            size_t n = side ? sec.trades.size() : sec.quotes.size();
            double shift = shifted ? (rng()%401 - 200.)/1000 : 0;
            for (size_t j = 0; j < n; ++j) {
                size_t bin;
                if (shifted) {
                    double u = (rng()%100000)/100000.;
                    bin = size_t(50 * (u + shift*4*u*(1-u)));
                } else {
                    bin = seed ? rng()%50 : j*50/n;
                }
                ++slots.at(k*50 + bin)[side];
            }
        }
    }
    return slots;
}

Config config(string line) {
    Config cfg;
    set<string> seen;
    istringstream in(line);
    string pair;
    while (in >> pair) {
        auto sep = pair.find('=');
        string key = pair.substr(0, sep);
        require(sep != string::npos && seen.insert(key).second, "invalid or duplicate setting");
        string value = pair.substr(sep+1);
        if (key == "stopAfterTrade") {
            require(value == "0" || value == "1", "bad stopAfterTrade");
            cfg.stopAfterTrade = value == "1";
            continue;
        }
        int j = 0;
        while (j < fieldCount && fields[j].name != key) ++j;
        require(j < fieldCount && cfg.set(j, value), "bad setting: " + key);
    }
    for (auto &f : fields) require(seen.count(f.name), "missing auto." + string(f.name));
    require(cfg.valid() && cfg.v[kmode] == 0, "need valid Shadow settings");
    return cfg;
}

void replay(const Tape &t, const vector<Slots> &slots, const Config &cfg, const string &key) {
    Engine e;
    Controller c(e);
    e.synced = e.positions = e.orders = e.history = e.subscribed = true;
    e.account = "DU_REPLAY";
    e.symbol = t.symbol;
    e.venues = "SMART";
    e.feed = 100;
    e.type = 1;
    e.tick = t.tick;
    e.con = 51;
    e.next = 17;
    e.transmit = [](string) {}; // No link, socket or broker.
    e.bid = e.ask = 1; // Satisfy activation preflight, then discard before any data.
    c.start(cfg, "SMART", 1000, t.start);
    require(c.d.active && c.d.shadow, "activation failed: " + c.d.status);
    e.clearPrices();
    for (auto &[stream, raw] : t.bars) {
        int &request = stream == "1min" ? c.hist : c.fine;
        request = wire::Msg(raw).n(1);
        c.observe(17, raw, 1000, t.start);
    }
    for (int id : {c.hist, c.fine}) c.observe(108, wire::i(1, id), 1000, t.start);
    require(c.warm, "candle warm-up failed");
    c.ticks = t.lastId;

    long long now = 1000, entry = 0;
    int misses = 0, closed = 0;
    double net = 0;
    auto &stats = c.d.stats();
    c.logTime = [&] { return time_t(t.start + (now-1000)/1000); };
    c.trace = [&](const string &kind, const string &msg) {
        if (kind == "audit" && msg.find("closed ") == 0) {
            ++closed;
            net += stats.trade - stats.tradeFees;
            cout << "trade," << key << ',' << entry-1000 << ',' << now-1000 << ',' << c.initial
                 << ',' << c.avg << ',' << c.initialStop << ',' << c.peak << ',' << stats.trade
                 << ',' << stats.tradeFees << ',' << stats.trade-stats.tradeFees << ',' << c.exitReason << '\n';
        }
    };
    for (size_t k = 0; k < t.seconds.size() && c.d.active; ++k) {
        const auto &sec = t.seconds[k];
        size_t iq = 0, it = 0;
        for (int j = 0; j < 50 && c.d.active; ++j) {
            now = 1000 + k*1000 + j*20;
            Stamp utc = t.start + k;
            auto [nq, nt] = slots[k*50+j];
            while (nq--) {
                auto q = sec.quotes[iq++];
                if (c.d.exposed && q.bid > 0 && q.bid <= c.stop) c.closeFor(c.stopKind + "-stop-bid");
                e.applyTick(1, q.bid, now, q.bids);
                e.applyTick(2, q.ask, now, q.asks);
            }
            while (nt--) c.observe(99, sec.trades[it++], now, utc);
            if (!e.liveBook() || !(c.d.exposed || c.d.pendingBuy || c.signal || j == 0)) continue;
            bool pending = c.d.pendingBuy, held = c.d.exposed;
            int before = stats.qty;
            double avg = stats.avg, gross = stats.realized, fees = stats.fees;
            c.step(now, utc);
            if (pending && !c.d.pendingBuy && !c.d.exposed) ++misses;
            if (!held && c.d.exposed) {
                entry = now;
                const Plan &plan = cfg.v[kshadowBook] ? c.sim.buy : c.candidate;
                cout << "entry," << key << ',' << now-1000 << ',' << plan.limit << ','
                     << plan.byRisk << ',' << plan.byValue << ',' << plan.qty << ','
                     << e.askShares << ',' << stats.qty << '\n';
            }
            // A Shadow step can fill at most one side. Use exact accounting
            // deltas so the final sale survives the controller's position reset.
            if (stats.qty != before) {
                int delta = stats.qty - before;
                double price = delta > 0 ? stats.avg : avg + (stats.realized - gross) / -delta;
                cout << "fill," << key << ',' << entry-1000 << ',' << now-1000 << ','
                     << (delta > 0 ? "buy" : "sell") << ',' << abs(delta) << ',' << price
                     << ',' << stats.fees-fees << ',' << stats.qty << '\n';
            }

        }
    }
    require(closed == stats.trades && !stats.incomplete, "inconsistent trade accounting");
    cout << "run," << key << ',' << net << ',' << closed << ',' << misses << ',' << c.qty
         << ',' << c.d.pendingBuy << ',' << c.d.active << '\n';
}
} // namespace

int main(int argc, char **argv) try {
    require(argc == 9, "use replay.py");
    Tape tape;
    tape.symbol = argv[1];
    tape.start = stoll(argv[2]);
    int length = stoi(argv[3]), seeds = stoi(argv[4]);
    require(length > 0 && length <= 86400 && seeds > 0, "invalid duration or seed count");
    tape.seconds.resize(length);
    ifstream settings(argv[8]);
    vector<Config> configs;
    for (string line; getline(settings, line);) configs.push_back(config(line));
    require(!configs.empty() && settings.eof(), "missing configuration");
    load(tape, stoll(argv[5]), stoll(argv[6]), stoll(argv[7]));
    cout << setprecision(12);
    for (bool shifted : {false, true}) {
        for (int seed = 0; seed < seeds; ++seed) {
            auto slots = schedule(tape, shifted, seed);
            for (size_t v = 0; v < configs.size(); ++v)
                replay(tape, slots, configs[v], to_string(v) + "," +
                       (shifted ? "shifted" : "uniform") + "," + to_string(seed));
        }
    }
    return 0;
} catch (const exception &e) {
    cerr << "Replay failed: " << e.what() << '\n';
    return 1;
}
