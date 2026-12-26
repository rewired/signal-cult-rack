#pragma once
#include <rack.hpp>
#include "meter.hpp"
#include <functional>
namespace sc {
inline void meterMenu(rack::ui::Menu* menu, int stored, std::function<void(int)> set, bool inherit) {
    using namespace rack;
    Meter m = Meter::unpack(stored);
    if (inherit) menu->addChild(createMenuItem("Follow global", CHECKMARK(!stored), [set]{set(0);}));
    auto add = [set,stored](rack::ui::Menu* list,Meter value) {
        list->addChild(createMenuItem(value.name()+"   "+value.groups(),CHECKMARK(stored==value.pack()),
            [value,set]{set(value.pack());}));
    };
    for (Meter a : {Meter{}, Meter::standard(3,4), Meter::standard(5,4),Meter{5,8,5},Meter{5,8,9},
                    Meter::standard(6,8),Meter{7,8,21},Meter{7,8,37},Meter{7,8,41},
                    Meter::standard(9,8),Meter::standard(11,8),Meter::standard(12,8)}) add(menu,a);
    for (int d : {2,4,8,16})
        menu->addChild(createSubmenuItem("Custom /"+std::to_string(d),"",[add,d](rack::ui::Menu* list){
            for (int n=1;n<=16;++n) {
                auto a=Meter::standard(n,d);
                if (a.valid()) add(list,a);
            }
        }));
    if (stored) menu->addChild(createSubmenuItem("Group starts",m.groups(),[m,set](rack::ui::Menu* list){
        for (int i=1;i<m.count;++i) {
            Meter next=m;
            next.starts ^= 1u<<i;
            list->addChild(createMenuItem("Start at "+std::to_string(i+1),CHECKMARK(m.starts & (1u<<i)),
                [next,set]{set(next.pack());}));
        }
    }));
}
}
