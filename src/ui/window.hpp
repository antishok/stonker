#pragma once
#include "ibkr/link.hpp"
#include <array>
#include <sstream>

#include "ui/layout.hpp"
#include "ui/automation_layout.hpp"
#include "ui/help.hpp"
#include "ui/status_history.hpp"
#include "ui/spinner.hpp"
#include "ui/ticket_tools.hpp"
#include "config/preferences.hpp"

// Single native window. Only the UI thread owns these controls and the latest snapshot.
class StonkerWindow {
  public:
    int run(HINSTANCE instance, WNDPROC callback);
    LRESULT handleMessage(HWND h, UINT m, WPARAM w, LPARAM l);

  private:
    // Trading service and UI snapshot
    Service service;
    HWND recWin = nullptr, recInputs[3]{};
    string recError;
    bool downloadExpanded = false;
    void updateDownloadProgress(bool closing = false);
    UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarButtonCreated");
    HWND progressWindow = nullptr;
    int progressValue = -1;
    struct ITaskbarList3 *taskbar = nullptr;
    void expandDownload(bool expand);
    void showRecorder();
    bool scanTrade=false,scanRecord=false,scanShadow=false,scanTrades=false;
    std::map<std::string,int64_t> scanObserved;
    int scanScroll=0,scanWheel=0;
    HWND scanBar=nullptr;
    void resizeScan();
    void scrollScan(int pos);
    string scanHelp(POINT pt);
    HWND scanWin=nullptr;
    scanner::Frame scanFrame;
    std::array<string,10> paintedGainers{};
    void showScan();
    void paintScan();
    void pollScan();
    void scanAction(int);
    static LRESULT CALLBACK scanProc(HWND,UINT,WPARAM,LPARAM);
    void updateRecorder();
    void recAction(int id);
    void paintRecorder();
    static LRESULT CALLBACK recProc(HWND, UINT, WPARAM, LPARAM);
    Snapshot view;
    const Engine &e = view.state;

    // Window and edit controls
    HWND win = nullptr, ed[16]{};
    HFONT fonts[6]{};
    HBRUSH editBrush = nullptr;
    HICON headerIcon{};
    NOTIFYICONDATAA tray{};
    int W = 930, H = 720;
    int savedW = 930, savedH = 720;
    string ini;
    bool settings = false, live = false, dollars = false, gateway = true;
    int page = 0, hover = -1, down = -1;

    HDC dc = nullptr;
    int editHeight = 23, editorScroll = 0;
    SettingsWheel settingsWheel;
    struct FieldRect {
        int x = 0, y = 0, w = 0;
    };
    array<FieldRect, 16> fields;
    SpinHold spin;
    static constexpr int spinWidth = 24;
    static constexpr UINT spinTimer = 3, spinKey = WM_APP + 80;

    // Settings and shortcuts
    Preferences prefs, pendingPrefs;
    StartupArm startup;
    enum SettingsTab { GeneralTab, HotkeysTab, AdvancedTab };
    SettingsTab tab = GeneralTab;
    string routeChoice, overrideChoice;
    string savedRoute, lastTicker;
    bool savedGateway = true;
    int selected = 0, first = 0, quickPage = 0;
    bool capturing = false;
    array<Preset, N> presets = defaults(), draft;
    Key keys[N]{}, appKeys[3]{};
    array<string, 3> shortcuts{"F5", "F6", "F1"}, draftKeys = shortcuts;
    int captureApp = -1;
    int appAction(UINT key, UINT mods) const {
        if (!settings)
            for (int j = 0; j < 3; ++j)
                if (appKeys[j].key == key && appKeys[j].mods == mods)
                    return j;
        return -1;
    }
    bool priorLive = false;
    string priorAccount;

    // Ticker autocomplete
    Recent recent;
    HWND suggestions = nullptr, mainList = nullptr, autoList = nullptr;
    HWND makeTickerList(HWND parent);
    void completeTicker(HWND input);
    void tickerClick(HWND input);
    bool tickerListEvent(const MSG &msg);
    bool changingTicker = false, typingTicker = false;
    uint64_t tickerDeadline = 0;
    vector<string> choices;
    string typed;
    int pressedChoice = -1;
    POINT lastPick{};
    uint64_t pickedAt = 0;

    // Drawing and hit testing
    string note;
    struct Hit {
        RECT rect;
        int id;
    };
    vector<Hit> hits;
    static constexpr COLORREF bg = RGB(14, 18, 25), panel = RGB(23, 29, 39), field = RGB(33, 42, 56),
                              line = RGB(47, 58, 75), muted = RGB(155, 171, 191),
                              white = RGB(235, 241, 250), mint = RGB(82, 224, 177),
                              red = RGB(255, 119, 137), blue = RGB(132, 181, 255),
                              gold = RGB(255, 200, 112);
    int positionPage = 0;
    struct CloseSelection {
        int id = 0;
        double qty = 0;
        string symbol;
        uint64_t session = 0, revision = 0;
    };
    CloseSelection pressedPosition;
    map<int, CloseSelection> displayed;

    inline static const vector<string> advancedChoices[Advanced::Count] = {
        {"150 ms", "250 ms", "400 ms", "500 ms", "750 ms", "1 second"},
        {"Last", "Bid", "Ask", "Midpoint", "Manual only"},
        {"Off", "On"},
        {"Off", "On"},
        {"Off", "On"},
        {"Ticker", "Order size", "Price"},
        {"Off", "On"},
        {"All tickers", "This ticker", "Hidden"},
        {"100 ms", "250 ms", "500 ms", "750 ms", "1 second", "Off"}};
    inline static const char *const advancedLabels[Advanced::Count] = {
        "Repeat arrows after",   "Start price from",  "Select all on focus",
        "Mouse wheel steps",     "Inline completion", "Focus after load",
        "Show closed positions", "Completed orders",  "Tooltip delay"};
    static constexpr int statusId = 84;
    bool onStatus(int x, int y) const { return StatusHistory::contains(x, y, W, H, settings); }
    StatusHistory statuses;
    HWND historyWin = nullptr, historyText = nullptr;
    string footerText;
    size_t historyCount = 0;
    bool historyPaused = false;
    void rememberStatus(const string &text);
    void showHistory();
    void refreshHistory(bool latest);
    void layoutHistory();
    static LRESULT CALLBACK historyProc(HWND, UINT, WPARAM, LPARAM);
    string tipDisplay;
    HWND tipWindow = nullptr;
    help::Hover tip;
    string helpText(HWND owner, POINT pt);
    void updateHelp();
    void hideHelp();
    static LRESULT CALLBACK tipProc(HWND, UINT, WPARAM, LPARAM);

    HWND autoWin = nullptr, autoFields[autom::fieldCount]{}, autoLabels[autom::fieldCount]{}, autoButtons[13]{};
    HWND autoViewport = nullptr, autoSheet = nullptr;
    int autoScroll[autoLayout::pageCount]{}, autoSettingsWheel = 0;
    void scrollAutoSettings(int pos);
    void revealAutoField(int fieldIndex);
    static LRESULT CALLBACK autoPaneProc(HWND, UINT, WPARAM, LPARAM);
    int autoTab = 0, autoWheel = 0;
    HWND decisionScroll = nullptr;
    HWND logTabs[2]{}, autoUnits[autom::fieldCount]{}, autoValues[autom::fieldCount]{};
    int autoWidth = 750, autoHeight = 700, logRows = 6, logTab = 0;
    static constexpr int logY = 456;
    uint64_t logAnchors[4]{};
    int autoMode() const;
    const autom::DecisionLog &currentLog() const;
    uint64_t &logAnchor();
    void layoutAuto();
    void scrollDecisions(int top);
    bool autoDirty = false, autoLoading = false;
    autom::Config autoConfig;
    string autoError;
    void showAuto();
    void autoPage(int page);
    void autoToggle();
    void autoAction(int id);
    void paintAuto();
    void resetAuto();
    static LRESULT CALLBACK autoProc(HWND, UINT, WPARAM, LPARAM);
    // window.cpp
    HICON appIcon(int size);
    bool armed();
    uint64_t inputTime();
    void submit(Command c);
    void ticketChanged();
    void refresh();
    void init();
    void restore();

    // controls.cpp
    bool validSymbol(const string &sym);
    string upper(string s);
    string value(int idx);
    void put(int idx, string s);
    void focus(int n);
    void repaint();
    void setTicker(const string &s);
    void loadTicker(const string &sym, bool fromAuto);
    HWND autoTicker = nullptr;
    bool autoEditing = false, syncingAutoTicker = false;
    void syncAutoTicker();
    void finishAutoTicker(bool commit);
    void hideList();
    void endTickerEdit();
    void revertTicker();
    void positionList();
    void showList(string prefix, bool fromAuto = false);
    void beginTickerEdit();
    void moveChoice(int direction, bool fromAuto = false);
    bool numeric(int index);
    int arrowAt(int x, int y);
    void stopSpin();
    int spinMod();
    int mouseMod(WPARAM w);
    bool spinOnce(int mod);
    void startSpin(int signedIndex, bool mouse, int mod);
    void repeatSpin();
    void relayout();
    int over(LPARAM l);

    // settings.cpp
    string readIni(string key, string def);
    void saveIni(string key, string v);
    string pref(int i, string suffix);
    void applyWindowPrefs();
    void save();
    void readPresets();
    string portKey();
    void resetPort();
    int port();
    Key parse(string text);
    string keyName(int key, UINT mods);
    bool installKeys();
    void keepSelected();
    void stash();
    void selectSlot(int i);
    void fillBindings(Command &c);
    void fillSteps();
    bool readSteps();
    void showPage(bool config);
    void config();

    // drawing.cpp
    Layout layout();
    void box(int x, int y, int w, int h, COLORREF c, int radius = 0);
    void label(int x, int y, int w, int h, string str, COLORREF c = white, int font = 1,
               UINT align = DT_LEFT);
    void button(int id, int x, int y, int w, int h, string str, COLORREF c = white,
                COLORREF fill = field, int font = 1);
    void input(int x, int y, int w);
    void metric(int x, int y, int w, string key, string v, COLORREF c, int f = 3);
    COLORREF tone(double n);
    void fieldBoxes();
    string keyText(const Preset &p);
    COLORREF tint(int k);
    void ticket();
    void paint();

    // actions.cpp
    int choose(vector<string> items, int current);
    void action(int id);
    void keypress(int key);
};
