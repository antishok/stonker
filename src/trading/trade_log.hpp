#pragma once
#include "stonker_log.hpp"
#include "trading/numbers.hpp"
#include <charconv>

// Retain the broker's double precision independently of UI price formatting.
inline string logNumber(double value) {
    if (!isfinite(value)) return "--";
    char buf[80];
    auto result = to_chars(buf, buf + sizeof(buf), value);
    return result.ec == errc{} ? string(buf, result.ptr) : fmt(value, 12);
}
inline string brokerText(string text, const string &account) {
    if (!account.empty()) {
        for (size_t at = 0; (at = text.find(account, at)) != string::npos; at += 9)
            text.replace(at, account.size(), "[account]");
    }
    for (size_t i = 0; i < text.size(); ++i) {
        if ((unsigned char)text[i] < 32) text[i] = ' ';
        size_t j = i;
        if (text[j] == 'D' || text[j] == 'd') ++j;
        if (j >= text.size() || (text[j] != 'U' && text[j] != 'u')) continue;
        size_t start = ++j;
        while (j < text.size() && text[j] >= '0' && text[j] <= '9') ++j;
        if (j - start >= 5) {
            text.replace(i, j - i, "[account]");
            i += 8;
        }
    }
    return text;
}

// Worker-only diagnostics. The broker can send fees before the corresponding fill.
// Execution history can repeat a live fill. Never count a repeated ID as a new trade.
struct TradeLog {
    struct Report {
        string identity, fill, fees, emitted;
        string perm, symbol, day;
        int order = -1, client = -1;
        double amount = NAN, shares = 0;
        void emitFees() {
            if (identity.empty() || fees.empty() || emitted == fees) return;
            stonkerLog.add("BrokerFees " + identity + fees);
            emitted = fees;
        }
    };
    map<string, Report> reports;
    void fees(wire::Msg &m) {
        string key = m.t(1);
        if (key.empty()) return;
        auto &r = reports[key];
        r.amount = m.t(3) == "USD" ? m.real(2) : NAN;
        r.fees = " commissionAndFees=" + logNumber(m.real(2)) + " currency=" + m.t(3) +
                 " brokerRealizedPnL=" + logNumber(m.real(4));
        r.emitFees();
    }
    void execution(wire::Msg &x, const string &symbol, const string &source, bool history) {
        string key = x.t(2);
        string identity = symbol + " id=" + (x.ints.count(1) ? to_string(x.n(1)) : "--") +
                          " execId=" + (key.empty() ? "--" : key) + " side=" + x.t(6) +
                          " source=" + source + " replay=" + (history ? "1" : "0");
        string details = " shares=" + x.t(7) + " price=" + logNumber(x.real(8)) +
                         " cumulative=" + x.t(12) + " avg=" + logNumber(x.real(13)) +
                         " exchange=" + x.t(5) + " time=" + x.t(3);
        if (key.empty()) {
            stonkerLog.add("BrokerFill " + identity + details);
            return;
        }
        auto &r = reports[key];
        r.perm = x.ints[9] ? to_string(x.ints[9]) : "";
        r.order = x.ints.count(1) ? x.n(1) : -1;
        r.client = x.n(10);
        r.symbol = symbol;
        r.day = x.t(3).substr(0, 8);
        r.shares = decimal(x.t(7), 0);
        if (r.fill != details) {
            r.identity = identity;
            r.fill = details;
            stonkerLog.add("BrokerFill " + identity + details);
        }
        r.emitFees();
    }
    struct Snapshot {
        uint64_t last = 0;
        string signature, values;
    };
    map<int, Snapshot> snapshots;
    void pnl(int key, const string &scope, double day, double realized, double unrealized,
             uint64_t now, const string &position = "") {
        auto &p = snapshots[key];
        string signature = scope + position + " realized=" + logNumber(realized);
        string values = signature + " daily=" + logNumber(day) + " unrealized=" + logNumber(unrealized);
        // Log position and realized changes immediately. Throttle mark-only changes.
        if (p.values == values || (p.signature == signature && now - p.last < 30000)) return;
        stonkerLog.add("BrokerPnL " + values);
        p = {now, signature, values};
    }
};
