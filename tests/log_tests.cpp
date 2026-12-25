#include "trading/engine.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
int main() {
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() /
               ("stonker-test-" + to_string(chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    auto file = dir / "stonker.log";
    stonkerLog.start(file);
    Engine e;
    e.transmit = [](string) {};
    e.account = "DU9999999";
    e.load("OMSW");
    auto req = i(1, e.lookup);
    e.receive(10,
              req + s(2, stock("OMSW", "SMART", 953157470)) + s(3, s(2, "0.0001") + s(4, "ARCA,SMART")),
              100);
    e.receive(52, req, 100);
    auto feed = i(1, e.feed);
    for (int n = 0; n < 10000; n++) {
        e.receive(1, feed + i(2, 1 + n % 2) + d(3, .96 + (n % 2) * .01 + (n % 7) * .0001), 100 + n);
        e.checkConfirmation(100 + n);
    }
    e.receive(58, feed + i(2, 1), 10101);
    e.receive(4, feed + i(3, 10197) + s(4, "DU9999999"), 10102);
    stonkerLog.stop();
    assert(!stonkerLog.failed);
    ifstream f(file);
    string log((istreambuf_iterator<char>(f)), {});
    f.close();
    int lines = count(log.begin(), log.end(), '\n');
    cout << "10000 ticks / " << lines << " lines\n";
    assert(lines == 8 && log.find("DU9999999") == string::npos);
    for (string key :
         {"First book", "Missing feed confirmation", "Type callback", "Reset feed", "ARCA,SMART"})
        assert(log.find(key) != string::npos);
    StonkerLog extra;
    extra.start(file, 300);
    for (int i = 0; i < 30; i++)
        extra.add("Test rotation " + to_string(i));
    extra.stop();
    assert(!extra.failed && fs::file_size(file) <= 300 && fs::file_size(dir / "stonker.log.1") <= 300);
    fs::remove_all(dir);
    cout << "Log rotation, feed sequence and privacy checks passed.\n";
}
