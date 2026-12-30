#include "ui/automation_layout.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace autoLayout;
    static_assert(layout.page[autom::kmode] == Shadow);
    static_assert(layout.page[autom::kshadowBook] == Shadow);
    static_assert(layout.page[autom::kshadowDelay] == Shadow);
    static_assert(layout.page[autom::kshadowSlip] == Shadow);
    static_assert(layout.page[autom::kfeeCents] == Risk && layout.page[autom::kfeeMin] == Risk);
    static_assert(layout.page[autom::ktrailPeriod] == Exit);
    static_assert(layout.page[autom::kchopMode] == Filters);
    static_assert(layout.page[kcooldownWin] == Entry && layout.page[kcooldownLoss] == Entry);
    static_assert(layout.page[kstopRun] == Risk);
    static_assert(layout.page[kfloorStart] == Exit && layout.page[kfloorGap] == Exit);
    static_assert(layout.page[kminPrint] == Entry);
    int bottoms[pageCount]{};
    for (auto &g : groups) {
        assert(*g.title && g.count > 0);
        assert(layout.y[g.members[0]] - headingHeight >= bottoms[g.page]);
        for (int j = 0; j < g.count; ++j) {
            int i = g.members[j];
            assert(layout.y[i] >= bottoms[g.page]);
            bottoms[g.page] = layout.y[i] + 26;
        }
    }
    for (int page = Entry; page < pageCount; ++page) {
        assert(bottoms[page] > 0 && bottoms[page] <= layout.height[page]);
        for (int height : {632, 700, 960, 1200}) {
            int viewport = height - 152;
            int bottom = std::max(0, layout.height[page] + 12 - viewport);
            assert(bottoms[page] - bottom <= viewport);
        }
    }
    assert(layout.height[Filters] > 700 - 152);
    assert(layout.height[Shadow] < 632 - 152);
    std::cout << "Settings groups, field coverage and scroll reach passed.\n";
}
