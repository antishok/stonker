#include "ui/scanner_layout.hpp"
#include <cassert>
#include <iostream>
int main(){
    using scanui::Layout;
    Layout regular{980,754};
    assert(Layout::hodRows==152);
    assert(std::string(scanui::tips[4]).find("relative volume")!=std::string::npos);
    assert(std::string(scanui::tips[5]).find("cumulative shares")!=std::string::npos);
    assert(regular.visible()==7);
    assert(!regular.inTable(50,129));
    assert(regular.inTable(50,130));
    assert(!regular.inTable(15,195));
    assert(regular.inTable(960,regular.bottom()-1));
    assert(!regular.inTable(960,regular.bottom()));
    assert(!regular.inTable(200,regular.gainY()+30));
    assert(regular.scroll(100,12)==5);
    assert(regular.scroll(-1,12)==0);
    assert(regular.scroll(5,1)==0);
    assert((Layout{1300,900}.visible()==12));
    for(int w:{980,1100,1080,1800,2560})
        for(int h=Layout::minHeight;h<=1600;++h){
            Layout l{w,h};
            assert(l.visible()>=3 && l.visible()<=12);
            assert(l.gainY()+48+10*l.rowHeight()<=l.statusY());
            assert(l.statusY()+131<l.buttonY());
            for(int i=0;i<11;++i){
                int x=20+i*l.inputStep();
                assert(l.fieldAt(x,45)==i && l.fieldAt(x+40,89)==i);
                assert(l.fieldAt(x+20,101)<0 && l.fieldAt(x,44)<0);
                assert(scanui::tips[i][0]);
            }
            int first=l.gainY()+48;
            assert(l.skipRow(l.column(870)-1,first)==-1);
            assert(l.skipRow(l.column(924),first)==-1);
            assert(l.skipRow(l.column(892),first-1)==-1);
            for(int i=0;i<10;i++)assert(l.skipRow(l.column(892),first+i*l.rowHeight())==i);
            assert(l.skipRow(l.column(892),first+10*l.rowHeight())==-1);
            assert(l.column(892)<w-35);
            assert(l.column(924)==w-16);
            assert(l.scroll(7,12)+l.visible()<=12);
        }
    std::cout<<"Scanner layout tests passed\n";
}
