#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
#include <string>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
using namespace std;

// TWS v223-228. Only the scalar fields used by this ticket are decoded.
// Protobuf fixed64 is little-endian, TWS envelope is big-endian.
namespace wire {
using U = uint64_t;
inline string var(U n) {
    string s;
    while (n >= 128) {
        s += char((n & 127) | 128);
        n >>= 7;
    }
    s += char(n);
    return s;
}
inline string i(int k, U n) { return var(k * 8) + var(n); }
inline string s(int k, const string &v) { return var(k * 8 + 2) + var(v.size()) + v; }
inline string d(int k, double v) { return var(k * 8 + 1) + string((char *)&v, 8); }
inline string be(unsigned n) { return {char(n >> 24), char(n >> 16), char(n >> 8), char(n)}; }
inline unsigned number(const string &b) {
    unsigned n = 0;
    for (int j = 0; j < 4; j++)
        n = n * 256 + (unsigned char)b.at(j);
    return n;
}
inline string packet(string body) { return be(unsigned(body.size())) + body; }
inline string hello() { return string("API\0", 4) + packet("v223..228"); }
inline string frame(int id, const string &data) { return packet(be(200 + id) + data); }
struct Msg {
    map<int, U> ints;
    map<int, string> strs;
    map<int, double> dbl;
    explicit Msg(const string &b, vector<string> *repeated = nullptr, int field = 2) {
        size_t p = 0;
        auto read = [&]() {
            U v = 0;
            for (int shift = 0; shift <= 63; shift += 7) {
                unsigned x = (unsigned char)b.at(p++);
                if (shift == 63 && x > 1)
                    throw runtime_error("overflow");
                v |= U(x & 127) << shift;
                if (x < 128)
                    return v;
            }
            throw runtime_error("varint");
        };
        while (p < b.size()) {
            U tag = read();
            int k = int(tag >> 3);
            if (k <= 0)
                throw runtime_error("tag");
            switch (tag & 7) {
            case 0:
                ints[k] = read();
                break;
            case 1:
                if (b.size() - p < 8)
                    throw runtime_error("double");
                memcpy(&dbl[k], b.data() + p, 8);
                p += 8;
                break;
            case 2: {
                U len = read();
                if (len > b.size() - p)
                    throw runtime_error("length");
                strs[k] = b.substr(p, len);
                if (repeated && k == field)
                    repeated->push_back(strs[k]);
                p += len;
                break;
            }
            case 5:
                p += 4;
                if (p > b.size())
                    throw runtime_error("fixed32");
                break;
            default:
                throw runtime_error("wire type");
            }
        }
    }
    int n(int k) { return int(ints[k]); }
    string t(int k) { return strs[k]; }
    double real(int k, double fallback = NAN) {
        return dbl.count(k) && isfinite(dbl[k]) && abs(dbl[k]) < 1e20 ? dbl[k] : fallback;
    }
};
// ContractDetails field 58 repeats IneligibilityReason { id, description }.
// Preserve all reasons, including unfamiliar broker codes. Never infer a ban from missing data.
struct Restriction {
    string text, label;
    explicit operator bool() const { return !text.empty(); }
};
inline Restriction restriction(const string &details) {
    vector<string> reasons;
    Msg decoded(details, &reasons, 58);
    Restriction out;
    for (auto &raw : reasons) {
        Msg reason(raw);
        string id = reason.t(1), desc = reason.t(2);
        if (id.empty() && desc.empty()) continue;
        for (char &c : desc) if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (!out.text.empty()) out.text += " / ";
        out.text += (id.empty() ? "" : id + " ") + desc;
        if (out.label.empty())
            out.label = id == "i125" ? "NT / Clearing" : id == "i69" ? "NT / Microcap" :
                        id == "i128" ? "NT / Closing only" :
                        id == "i189" ? "NT / Compliance" : "NT / IBKR " + id;
    }
    return out;
}
inline string stock(string symbol, string route, int con = 0) {
    return (con ? i(1, con) : "") + s(2, symbol) + s(3, "STK") + s(8, route) + s(10, "USD");
}
inline string limit(int client, int id, string account, string contract, string side, int qty,
                    double price) {
    auto order = i(1, client) + i(2, id) + s(5, side) + s(6, to_string(qty)) + s(8, "LMT") +
                 d(9, price) + s(11, "DAY") + s(12, account) + i(19, 1) + s(28, "stonker") + i(66, 1);
    return i(1, id) + s(2, contract) + s(3, order);
}
} // namespace wire
