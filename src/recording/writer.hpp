#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
#include <string>
#include <mutex>
#include <ctime>
using namespace std;
namespace recording {
namespace fs = std::filesystem;
using Clock = chrono::steady_clock;
inline int64_t micros() {
    return chrono::duration_cast<chrono::microseconds>(Clock::now().time_since_epoch()).count();
}
inline string clean(string x) {
    for (char &c : x)
        if ((unsigned char)c < 32)
            c = ' ';
    return x;
}
struct Event {
    int64_t us;
    int id;
    string symbol, source, payload;
    uint64_t workerMs = 0;
    int64_t brokerMs = 0;
};
// Single producer. The writer owns directory creation, encoding, flushing and close.
class Writer {
    thread worker;
    mutex guard;
    condition_variable wake;
    vector<Event> queue;
    size_t bytes = 0;
    int64_t origin = 0, epoch = 0;
    string reason, summary;
    bool ending = false;
    void run(fs::path root, string metadata) {
        try {
            fs::create_directories(root);
            fs::path path = root / folder;
            if (!fs::create_directory(path))
                throw runtime_error("folder exists");
            ofstream meta, market, actions, halts, decisions, dispatch;
            for (auto f : {&meta, &market, &actions, &halts})
                f->exceptions(ios::failbit | ios::badbit);
            meta.open(path / "session.txt", ios::binary);
            halts.open(path / "halts.tsv", ios::binary);
            halts << "seq\telapsed_us\tsymbol\tevent\treason\tdetected_ms\tindicative_price\n" << flush;
            market.open(path / "market.tsv", ios::binary);
            actions.open(path / "actions.tsv", ios::binary);
            meta << "version=2\nstart_utc_us=" << epoch << "\n" << metadata << flush;
            market << "seq\telapsed_us\tsymbol\tstream\tmessage_id\tprotobuf_hex\n" << flush;
            actions
                << "seq\telapsed_us\tsymbol\tevent\torder_"
                   "id\tside\tqty\tlimit\troute\tstatus\tfilled\tleft\tavg\twhyHeld\tsource\tposition\n"
                << flush;
            if (metadata.find("automation=1\n") != string::npos || metadata.find("scanner=1\n") != string::npos) {
                decisions.exceptions(ios::failbit | ios::badbit);
                decisions.open(path / (metadata.find("scanner=1\n")!=string::npos?"scanner.tsv":"automation.tsv"), ios::binary);
                decisions << "seq\telapsed_us\tsymbol\tevent\tdetail\n" << flush;
            }
            if (metadata.find("dispatch=1\n") != string::npos) {
                dispatch.exceptions(ios::failbit | ios::badbit);
                dispatch.open(path / "dispatch.tsv", ios::binary);
                dispatch << "seq\telapsed_us\tworker_ms\tbroker_ms\tkind\tdetail\n" << flush;
            }
            opened = true;
            vector<Event> batch;
            uint64_t seq = 0;
            auto last = Clock::now();
            for (;;) {
                bool done;
                {
                    unique_lock<mutex> lock(guard);
                    wake.wait_for(lock, chrono::milliseconds(250),
                                  [&] { return ending || queue.size() >= 512; });
                    batch.swap(queue);
                    bytes = 0;
                    done = ending;
                }
                for (auto &v : batch) {
                    if (v.id == -2) {
                        meta << "symbols_at_us=" << v.us << " symbols=" << v.payload << "\n" << flush;
                        continue;
                    }
                    if (dispatch.is_open() && (v.id > 0 || v.id == -4)) {
                        bool step = v.id == -4;
                        dispatch << (step ? seq : seq+1) << '\t' << v.us << '\t' << v.workerMs
                                 << '\t' << v.brokerMs << (step ? "\tstep\t" : "\tinput\t")
                                 << (step ? v.payload : v.symbol) << '\n';
                    }
                    if (v.id == -4) continue;
                    auto &out = v.id == -3 ? decisions : v.id < 0 ? halts : v.id ? market : actions;
                    out << ++seq << '\t' << v.us << '\t' << v.symbol << '\t' << v.source << '\t';
                    if (v.id > 0) {
                        static constexpr char digits[] = "0123456789abcdef";
                        string hex;
                        hex.reserve(v.payload.size() * 2);
                        for (unsigned char c : v.payload) {
                            hex += digits[c >> 4];
                            hex += digits[c & 15];
                        }
                        out << v.id << '\t' << hex;
                    } else
                        out << v.payload;
                    out << '\n';
                }
                batch.clear();
                if (done || Clock::now() - last >= chrono::seconds(1)) {
                    market.flush();
                    actions.flush();
                    halts.flush();
                    if (decisions.is_open()) decisions.flush();
                    if (dispatch.is_open()) dispatch.flush();
                    last = Clock::now();
                }
                if (done) {
                    market.close();
                    actions.close();
                    halts.close();
                    if (decisions.is_open()) decisions.close();
                    if (dispatch.is_open()) dispatch.close();
                    meta << summary << "events=" << seq
                         << "\nend=" << (overflow ? "queue overflow" : reason) << "\n";
                    meta.close();
                    break;
                }
            }
        } catch (...) {
            failed = true;
        }
        finished = true;
    }

  public:
    atomic<bool> opened{false}, failed{false}, overflow{false}, finished{false};
    string folder;
    Writer(fs::path root, string metadata, int64_t startUs, string suffix = {}) {
        origin = micros();
        epoch = startUs;
        time_t t = epoch / 1000000;
        tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &t);
#else
        gmtime_r(&t, &utc);
#endif
        char b[32]{};
        strftime(b, sizeof b, "%Y-%m-%d_%H%M%S", &utc);
        folder = string(b) + "Z_" + to_string(epoch % 1000000) + suffix;
        worker = thread(&Writer::run, this, root, metadata);
    }
    void changeSymbols(const string &names) { push(-2, "", "", names); }
    void push(int id, const string &sym, const string &source, const string &payload,
              int64_t atUs = -1, uint64_t workerMs = 0, int64_t brokerMs = 0) {
        if (overflow || failed)
            return;
        lock_guard<mutex> lock(guard);
        if (ending)
            return;
        if (queue.size() >= 65536 || bytes + payload.size() > 32 * 1024 * 1024) {
            overflow = true;
            return;
        }
        bytes += payload.size();
        queue.push_back({atUs < 0 ? micros() - origin : atUs, id, sym, source, payload, workerMs, brokerMs});
        if (queue.size() == 512)
            wake.notify_one();
    }
    void close(string why, string details = {}) {
        lock_guard<mutex> lock(guard);
        if (!ending) {
            ending = true;
            reason = why;
            summary = std::move(details);
            wake.notify_one();
        }
    }
    ~Writer() {
        close("shutdown");
        if (worker.joinable())
            worker.join();
    }
};
} // namespace recording
