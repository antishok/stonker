#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>
#include <string>
#include <cstdio>

class StonkerLog {
    using Clock = std::chrono::system_clock;
    struct Event {
        Clock::time_point time;
        std::string text;
    };
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<Event> queue;
    std::thread writer;
    bool stopping = false;
    size_t skipped = 0;
    static std::string line(Event &v) {
        auto stamp = Clock::to_time_t(v.time);
        std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &stamp);
#else
        gmtime_r(&stamp, &utc);
#endif
        char b[64];
        auto ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(v.time.time_since_epoch()).count() %
            1000;
        std::snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ ", utc.tm_year + 1900,
                      utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec, int(ms));
        for (auto &c : v.text)
            if (c == '\n' || c == '\r')
                c = ' ';
        return b + v.text + "\r\n";
    }
    void run(std::filesystem::path path, size_t limit) {
        std::ofstream out(path, std::ios::binary | std::ios::app);
        if (!out) {
            failed = true;
            return;
        }
        out.seekp(0, std::ios::end);
        size_t bytes = size_t(out.tellp());
        std::vector<Event> batch;
        batch.reserve(1024);
        for (;;) {
            batch.clear();
            size_t lost;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&] { return stopping || !queue.empty(); });
                if (queue.empty() && stopping)
                    break;
                queue.swap(batch);
                lost = skipped;
                skipped = 0;
            }
            if (lost)
                batch.push_back(
                    {Clock::now(), "Queue full, skipped " + std::to_string(lost) + " events"});
            for (auto &ev : batch) {
                auto data = line(ev);
                if (bytes + data.size() > limit) {
                    out.close();
                    auto old = path;
                    old += ".1";
                    std::filesystem::remove(old);
                    std::filesystem::rename(path, old);
                    out.open(path, std::ios::binary | std::ios::trunc);
                    bytes = 0;
                }
                out << data;
                bytes += data.size();
            }
            out.flush();
            if (!out) {
                failed = true;
                return;
            }
        }
    }

  public:
    std::atomic<bool> failed{false};
    void start(std::filesystem::path path, size_t limit = 2 * 1024 * 1024) noexcept {
        try {
            queue.reserve(1024);
            writer = std::thread([this, path, limit] {
                try {
                    run(path, limit);
                } catch (...) {
                    failed = true;
                }
            });
        } catch (...) {
            failed = true;
        }
    }
    void add(std::string text) noexcept {
        try {
            if (!writer.joinable() || failed)
                return;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (stopping)
                    return;
                if (queue.size() >= 1024) {
                    ++skipped;
                    return;
                }
                queue.push_back({Clock::now(), std::move(text)});
            }
            wake.notify_one();
        } catch (...) {
            failed = true;
        }
    }
    void stop() {
        if (!writer.joinable())
            return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        writer.join();
    }
    ~StonkerLog() { stop(); }
};
inline StonkerLog stonkerLog;
