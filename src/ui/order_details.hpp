#pragma once
#include "trading/engine.hpp"

// Sort display indices only. Trading and Cancel keep their original row identities.
inline void sortOrderList(vector<int> &list, const vector<Row> &rows) {
    stable_sort(list.begin(), list.end(), [&](int i, int j) {
        const Row &a = rows[i], &b = rows[j];
        if (a.done != b.done) return !a.done;
        if (!a.done) return i > j;
        if (a.restored != b.restored) return !a.restored;
        if (!a.restored) return i > j;
        if (a.historyTime() != b.historyTime()) return a.historyTime() > b.historyTime();
        int aid = a.executionOrder > 0 ? a.executionOrder : a.id;
        int bid = b.executionOrder > 0 ? b.executionOrder : b.id;
        if (aid != bid) return aid > bid;
        if (a.perm.size() != b.perm.size()) return a.perm.size() > b.perm.size();
        return a.perm > b.perm;
    });
}

inline string orderFeeText(const Row &r) {
    if (r.feePending()) return "...";
    return r.feeShares > 0 ? "$" + fmt(r.fees) : "--";
}
inline bool showOrderCancel(const Row &r) {
    return !r.done && r.client == Engine::client && r.id >= 0;
}

// Fit whole fields in priority order. Only working orders with a Cancel button
// need to leave space at the right edge of the second line.
template <class Measure>
string orderDetails(const Row &r, int width, Measure measure) {
    const int available = width - (showOrderCancel(r) ? 66 : 0);
    const bool hasAverage = r.avg > 0;
    const string limit = "Limit " + price(r.limit);
    string text = hasAverage ? "Avg " + price(r.avg) : limit;
    auto append = [&](const string &part) {
        if (part.empty())
            return true;
        string next = text + "  " + part;
        if (measure(next) > available)
            return false;
        text = std::move(next);
        return true;
    };
    if ((r.filled > 0 || r.feeShares > 0) && !append("Fee " + orderFeeText(r)))
        return text;
    if (!append("Filled " + shares(r.filled)) || !append("Left " + shares(r.left)))
        return text;
    if (hasAverage && !r.done && !append(limit))
        return text;
    if (append(r.route) && hasAverage && r.done)
        append(limit);
    return text;
}
