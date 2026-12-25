#pragma once
#include <algorithm>
constexpr int MinW = 600, MinH = 560;
enum class SettingsArea { Neither, List, Editor };
struct SettingsWheel {
    SettingsArea last = SettingsArea::Neither;
    int remainder = 0;
    int steps(SettingsArea area, int delta) {
        if (area != last) {
            last = area;
            remainder = 0;
        }
        if (area == SettingsArea::Neither)
            return 0;
        remainder -= delta;
        int steps = remainder / 120;
        remainder %= 120;
        return steps;
    }
};
struct Layout {
    int w, h;
    int pad() const { return w < 760 ? 12 : 20; }
    int sizeW() const { return std::clamp(w / 3, 236, 354); }
    int unitW() const { return w < 760 ? 40 : 62; }
    int inputW() const { return (sizeW() - unitW() - 14) / 2; }
    int priceX() const { return pad() + inputW() + unitW() + 14; }
    int symbolW() const { return std::clamp(w / 5, 120, 220); }
    // Give Advanced more breathing room on taller windows.
    int advancedGap() const { return std::clamp((h - MinH) / 12, 0, 10); }
    int stepY(int row) const { return 130 + row * (46 + advancedGap()); }
    int optionY(int row) const {
        return stepY(1) + 48 + advancedGap() + row * (42 + advancedGap()) +
               std::max(0, row - 1) * (26 + advancedGap());
    }
    int split() const { return std::clamp(w * 40 / 100, 225, 440); }
    int portfolioW() const {
        int room = w - 2 * pad() - 20;
        return std::min(room - 330, std::max(448, room / 2));
    }
    bool stacked() const { return portfolioW() < 430; }
    int portfolioTop() const { return stacked() ? 454 : 440; }
    int portfolioRow() const { return stacked() ? 48 : rowH(); }
    int portfolioRows() const { return std::max(1, (h - portfolioTop() - 40) / portfolioRow()); }
    int ordersX() const { return pad() + portfolioW() + 20; }
    int ordersW() const { return w - pad() - ordersX(); }
    int rowH() const { return ordersW() < 720 ? 40 : 32; }
    int rows() const { return std::max(1, (h - 440 - 40) / rowH()); }
    int pages(int count) const { return std::max(1, (count + rows() - 1) / rows()); }
    int presets() const { return std::clamp((h - 170 - 100) / 36, 1, 15); }
    static constexpr int editorTop = 145;
    int editorBottom() const { return h - 95; }
    int maxScroll(bool order) const { return std::max(0, (order ? 549 : 467) - editorBottom()); }
    SettingsArea settingsArea(int x, int y) const {
        if (x >= pad() && x < split() - 16 && y >= 170 && y < 170 + 36 * presets())
            return SettingsArea::List;
        if (x >= split() && x < w && y >= editorTop && y < editorBottom())
            return SettingsArea::Editor;
        return SettingsArea::Neither;
    }
    int quick() const { return std::clamp((w - 2 * pad() - 72) / 125, 3, 12); }
    int primaryW() const { return (w - 2 * pad() - sizeW() - 10) / 3; }
    int rightW() const { return w - pad() - split(); }
};
