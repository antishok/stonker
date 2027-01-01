#pragma once
#include <algorithm>

namespace scanui {
struct Layout {
    static constexpr int minWidth=980, minHeight=662;
    static constexpr int hodTitle=104, hodHeader=hodTitle+26, hodRows=hodHeader+22;
    int w,h;
    int inputStep() const {return (w-28)/11;}
    int buttonStep() const {return (w-30)/5;}
    int buttonY() const {return h-51;}
    int statusY() const {return h-192;}
    int rowHeight() const {return std::clamp((h-402)/22,20,34);}
    int visible() const {return std::clamp((h-402)/rowHeight()-10,3,12);}
    int gainY() const {return hodRows+2+visible()*rowHeight();}
    int bottom() const {return gainY()-2;}
    bool inTable(int x,int y) const {return x>=16 && x<w-16 && y>=hodHeader && y<bottom();}
    int skipRow(int x,int y) const {
        int offset=y-gainY()-48;
        if(x<column(870) || x>=column(924) || offset<0 || offset>=10*rowHeight())return -1;
        return offset/rowHeight();
    }
    int scroll(int pos,int total) const {return std::clamp(pos,0,std::max(0,total-visible()));}
    int fieldAt(int x,int y) const {
        if(x<20 || y<45 || y>=101)return -1;
        int i=(x-20)/inputStep();
        return i<11 && (x-20)%inputStep()<inputStep()-8?i:-1;
    }
    int column(int original) const {return 20+(original-20)*(w-36)/904;}
};
inline constexpr const char *tips[]={
    "Highest allowed Top Gainers rank, from 1 to 10. A setting of 5 includes ranks 1 through 5. Eligible stocks can warm up before a High of Day alert.",
    "Minimum price in US dollars, inclusive. Uses the current Top Gainers price.",
    "Maximum price in US dollars, inclusive. Uses the current Top Gainers price.",
    "Maximum public float in millions of shares. Enter 10 for 10 million. Missing float fails this filter.",
    "Minimum daily relative volume. Enter 5 for five times normal volume. Uses Daily Rate, not the five-minute percentage.",
    "Minimum cumulative shares traded today in millions, from Top Gainers. Enter 15 for 15 million. Zero disables this filter.",
    "Minimum percentage gain from the previous close. Enter 10 for a gain of at least 10%.",
    "Seconds after a High of Day alert (including recent history at load) when the symbol has priority and Pullback may enter. Premarket Squeeze uses its own breakout during pre-HOD watch too. A new alert restarts the timer. Zero removes the entry gate and keeps 60 seconds of priority.",
    "Enter 1 to require a news flame of any color, or 0 to allow stocks with or without news.",
    "Full IBKR feeds (1 to 10). Four leaves one of five for separate Automation. Other eligible Top N stocks stay on dashboard-only light watch.",
    "Optional next stop in US Eastern time (24-hour H:MM or HH:MM). Blank runs until stopped. Stops Scanner and ends unfinished simulations. Independent Automation continues."
};
}
