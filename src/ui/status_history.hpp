#pragma once
#include <string>
#include <vector>

// UI thread only. Keep underlying statuses before transient UI hints, independently
// of the more verbose diagnostics written to stonker.log.
struct StatusHistory {
    static bool contains(int x, int y, int w, int h, bool settings) {
        return y >= h - 40 && y < h && x >= 0 && x < (settings ? w : w - 371);
    }
    struct Entry {
        std::string stamp, text;
    };
    std::vector<Entry> rows;
    const std::string &current() const {
        static const std::string empty;
        return rows.empty() ? empty : rows.back().text;
    }
    bool changed(const std::string &text) const {
        return !text.empty() && text != current();
    }
    void add(const std::string &text, const std::string &stamp) {
        if (changed(text))
            rows.push_back({stamp, text});
    }
    std::string formatted() const {
        std::string out;
        for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            const auto &r = *it;
            if (!out.empty())
                out += "\r\n\r\n";
            out += r.stamp + "    " + r.text;
        }
        return out;
    }
};
