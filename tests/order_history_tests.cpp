#include "ui/order_details.hpp"
#include <cassert>
#include <iostream>
using namespace wire;
int main() {
    Engine e;
    vector<string> out;
    e.transmit = [&](string packet) { out.push_back(packet); };
    auto receive = [&](int id, string data = "") { e.receive(id, data, 1000); };
    receive(9, i(1, 91));
    receive(15, s(1, "DU123"));
    e.today = "20261224";
    receive(62);
    receive(53);
    string c = stock("ABC", "SMART", 123);
    auto completed = [&](int perm, string side, string stamp, string state, string qty) {
        receive(101, s(1, c) + s(2, i(1, 37) + i(3, perm) + s(5, side) +
                                   s(6, qty) + s(12, "DU123") + d(9, 5.5)) +
                     s(3, s(29, stamp) + s(30, state)));
    };
    // Newest arrives first, with no average or total. A partial execution is also replayed.
    completed(500, "SELL", "20261224  09:22:31 US/Eastern", "Filled", "0");
    completed(501, "BUY", "20261224 09:21:49 US/Eastern", "Filled", "200");
    completed(502, "BUY", "", "Cancelled", "500");
    completed(503, "BUY", "20261223 09:21:49", "Filled", "90");
    assert(e.rows.size() == 3 && e.rows[1].filled == 200);
    receive(102);
    assert(e.ready() && number(out.back().substr(4)) == 207);
    Msg request(out.back().substr(8)), filter(request.t(2));
    assert(filter.t(2) == "DU123" && filter.t(5) == "STK" && request.n(1) > 0);
    int req = request.n(1), actions = 0;
    e.recordAction = [&](const Row &, const string &) { ++actions; };
    auto execution = [&](int perm, int qty, double average, string side, string acct = "DU123",
                         string day = "20261224") {
        string x = i(1, 80) + s(3, day + " 09:18:00") + s(4, acct) + s(6, side) +
                   i(9, perm) + i(10, 37) + s(12, to_string(qty)) + d(13, average);
        receive(11, i(1, req) + s(2, c) + s(3, x));
    };
    execution(500, 50, 5.14, "SLD");
    execution(500, 200, 5.17, "SLD");
    execution(500, 50, 5.14, "SLD");
    execution(501, 200, 4.98, "BOT");
    execution(501, 200, 4.98, "BOT");
    execution(502, 80, 4.92, "BOT");
    execution(502, 180, 1., "BOT", "DU999");
    execution(502, 180, 1., "BOT", "DU123", "20261223");
    execution(502, 180, 1., "SLD");
    execution(999, 200, 1., "BOT");
    receive(55, i(1, req));
    assert(e.rows.size() == 3 && actions == 0 && e.pos.empty());
    assert(e.rows[0].avg == 5.17 && e.rows[0].filled == 200 && e.rows[0].qty == 200);
    assert(e.rows[1].avg == 4.98 && e.rows[1].filled == 200);
    assert(e.rows[2].avg == 4.92 && e.rows[2].filled == 80 && e.rows[2].status == "Cancelled");
    assert(orderDetails(e.rows[0], 330, [](const string &v){ return int(v.size())*7; })
               .find("Avg 5.17  Fee ...  Filled 200") == 0);
    vector<int> list{2,1,0};
    sortOrderList(list, e.rows);
    assert((list == vector<int>{0,1,2}));
    Row current;
    current.done = true;
    e.rows.push_back(current);
    e.rows.emplace_back();
    list = {0,1,2,3,4};
    sortOrderList(list, e.rows);
    assert((list == vector<int>{4,3,0,1,2}));
    assert(e.rows[0].side == "SELL" && e.rows[1].side == "BUY");
    std::cout << "Reconnect history, execution matching, replay isolation and sorting passed.\n";
}
