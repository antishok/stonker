#include "ui/status_history.hpp"
#include <cassert>
#include <iostream>
using namespace std;
int main() {
    StatusHistory log;
    assert(log.current().empty() && log.formatted().empty());
    log.add("", "00");
    assert(log.rows.empty());
    string full = "IB 123 " + string(4096, 'X') + " & full message";
    log.add(full, "12:35:00.123");
    log.add(full, "12:35:00.456");
    assert(log.rows.size() == 1 && log.current() == full);
    // Repaints while moving between buttons keep the underlying message and timestamp.
    for (int i = 0; i < 50; ++i)
        log.add(full, "later");
    assert(log.formatted() == "12:35:00.123    " + full);
    log.add("Sent BUY 51 MEGL", "a");
    log.add("Sent BUY 51 MEGL", "b");
    log.add("IB 202 Order Canceled", "c");
    assert(log.formatted() == "c    IB 202 Order Canceled\r\n\r\na    Sent BUY 51 MEGL\r\n\r\n12:35:00.123    " + full);
    string expected = log.formatted();
    for (int i = 0; i < 999; i++) {
        log.add(to_string(i), "time");
        expected = "time    " + to_string(i) + "\r\n\r\n" + expected;
    }
    assert(log.formatted() == expected);
    for (int w : {600, 930, 1920}) {
        assert(StatusHistory::contains(w - 372, 520, w, 560, false));
        assert(!StatusHistory::contains(w - 371, 520, w, 560, false));
        assert(!StatusHistory::contains(20, 519, w, 560, true));
        assert(StatusHistory::contains(w - 1, 559, w, 560, true));
        assert(!StatusHistory::contains(0, 560, w, 560, true));
    }
    cout << "Full text, duplicate suppression, continuous history and status bar boundaries passed.\n";
}
