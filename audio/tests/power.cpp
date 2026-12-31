#include "../src/tubes/power.hpp"
#include <cassert>
#include <cstdio>

using namespace tubes::power;
constexpr double tau=6.283185307179586;
void sweep(int type, bool push, bool sag) {
    Stage stage;
    stage.opt.type=type;
    stage.opt.push=push;
    stage.opt.sag=sag;
    stage.opt.cathode=sag;
    auto r=stage.opt.rating();
    double cs[11]{}, sn[11]{}, screen=0,ia=0, early=0,late=0, drop=0, shift=0;
    for (int i=0; i<96000; ++i) stage.process({r.plate,-r.bias,r.load},0,96000);
    auto baseline=stage.rails;
    double initialShift=stage.shift;
    for (int i=0; i<96000; ++i) {
        double phase=tau*i/96;
        auto y=stage.process({r.plate,-r.bias,r.load},i<19200 ? 1.048*r.peak*std::sin(phase) : 0.,96000);
        assert(y.tube.valid && std::isfinite(y.audio));
        if (i>=96 && i<1056) early+=y.audio*y.audio;
        if (i>=18240 && i<19200) {
            ia+=y.tube.current.plate/960;
            screen+=stage.screenCurrent/960;
            late+=y.audio*y.audio;
            for (int j=1; j<=10; ++j) {
                cs[j]+=y.audio*std::cos(j*phase)/480;
                sn[j]+=y.audio*std::sin(j*phase)/480;
            }
            drop=type==Direct ? 0 : stage.rails.screen-baseline.screen;
            shift=stage.shift-initialShift;
        }
    }
    double v=cs[1]*cs[1]+sn[1]*sn[1], h=0;
    for(int j=2; j<=10; ++j) h+=cs[j]*cs[j]+sn[j]*sn[j];
    assert(v>1 && std::abs(stage.last)<.1 && std::abs(stage.rails.b-baseline.b)<.1);
    assert(type!=Direct || screen==0);
    // A reproduced result must remain within the current regression
    // envelope, independent of how closely it matches the hardware.
    constexpr double watts[5][4]={{5.90,5.38,26.36,19.22},{4.68,4.29,14.20,9.27},
        {9.17,8.48,49.67,32.36},{14.16,12.74,95.12,33.16},{8.57,7.49,17.60,16.33}};
    assert(std::abs(v*(push?2.:.5)/r.load-watts[type][2*push+sag])<.08);
    if (sag) assert(late<early && shift>0 && (type==Direct || drop>0));
    printf("%d %s %s %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n",type,push?"PP":"SE",sag?"RC":"fixed",
           v*(push?2.:.5)/r.load,100*std::sqrt(h/v),1000*ia,1000*screen,drop,shift,10*std::log10(late/early));
}
int main(){
    Options invalid;
    for (int i : {-1, int(Types)}) {
        invalid.type = i;
        assert(invalid.rating().bias == single[Direct].bias);
        assert(invalid.rating().load == single[Direct].load);
    }
    Rails supply;
    for (int i=0;i<9600;++i) supply.update(.046,.008,593,5000,16e-6,48000);
    printf("5E3 drops %.3f %.3f\n",supply.b,supply.screen);
    assert(std::abs(supply.b-31.06)<.02 && std::abs(supply.screen-63.8)<.02);
    puts("Type Mode Rails W THD% Ia_mA Ig2_total_mA ScreenDrop_V BiasShift_V Late/Early_dB");
    for(int t=0;t<Types;++t) for(bool pp:{false,true}) {
        for(bool sag:{false,true}) sweep(t,pp,sag);
        for(double tap:{0.,.4,1.}) {
            Stage dc;
            dc.opt={t,pp,false,0,1,1.1,tap,0};
            auto r=dc.opt.rating();
            for(int i=0;i<40000;++i) {
                auto p=dc.process({r.plate*1.432,-r.bias*.52,r.load},0,88200);
                if (i>39000) assert(std::abs(p.audio)<.01);
            }
        }
        for(double tap:{0.,.4,1.}) for(double rate:{88200.,384000.}) {
            Stage x;
            x.opt={t,pp,true,2,.5,1.1,tap,2};
            auto r=x.opt.rating();
            for(int i=0;i<24000;++i) {
                auto p=x.process({r.plate*(1+.4*std::sin(i*.003)),-r.bias*(1+.8*std::cos(i*.01)),
                                  r.load*(.7+.3*std::sin(i*.033))},6*r.peak*std::sin(i*.19),rate);
                assert(std::isfinite(p.audio) && std::abs(p.audio)<1.5*r.plate);
                assert(std::isfinite(x.rails.screen) && p.tube.current.plate>=0 && x.screenCurrent>=0);
            }
        }
    }
}
