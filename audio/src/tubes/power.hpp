#pragma once
#include "triode.hpp"
#include "pentodes.hpp"
#include "beams.hpp"
#include "direct.hpp"
#include <array>

namespace tubes {
namespace power {
enum Type { EL84Type, V6Type, EL34Type, KTType, Direct, Types };
struct Rating {
    double plate, screen, bias, load, peak, sourceR, screenR;
};
// Positive bias magnitude. Load is plate-to-plate for push-pull.
inline constexpr Rating single[] = {
    {250,250,7.3,5200,6.08,300,1000}, {250,250,12.5,5000,12.5,593,5000},
    {250,250,13.5,2000,12.3,180,470}, {250,250,15,1600,15,120,470},
    {350,0,74,3000,74,280,0}
};
inline constexpr Rating pair[] = {
    {300,300,9.36,8000,14.14,240,1000}, {285,285,19,8000,19,593,5000},
    {332.5,341.7,22.49,3400,29.7,180,470}, {552,300,34,4500,33.5,120,470},
    {350,0,74,6000,74,180,0}
};
struct Options {
    int type = 0;
    bool push = false, cathode = true;
    double sag = 1, reserve = 1, screen = 1, tap = 0, core = 1;
    Rating rating() const { return (push ? pair : single)[type >= 0 && type < Types ? type : Direct]; }
};
using Flow = std::array<double,2>;
inline Flow law(int type, double a, double g, double s) {
    switch (type) {
        case EL84Type: return EL84(a,g,s);
        case V6Type: return V6V6GT(a,g,s);
        case EL34Type: return EL34(a,g,s);
        case KTType: return KT88(a,g,s);
        default: return V300B(a,g,s);
    }
}

// Screen and reservoir voltage drops relative to the loaded quiescent rails.
// Resolve a backward Euler step of both RC nodes together.
struct Rails {
    double b = 0, screen = 0;
    void update(double ia, double is, double rb, double rs, double cap, double rate) noexcept {
        double k = rate * cap;
        if (rb <= 0) { b = screen = 0; return; }
        if (rs <= 0) { b = screen = (k*b + ia + is)/(k + 1/rb); return; }
        double x = k + 1/rb + 1/rs, y = k + 1/rs;
        double u = k*b + ia, v = k*screen + is;
        double det = x*y - 1/(rs*rs);
        b = (y*u + v/rs)/det;
        screen = (x*v + u/rs)/det;
    }
};

struct Stage {
    struct Settings { double supply, bias, load; };
    struct Sample { double audio; OperatingPoint tube; };
    Options opt;
    Rails rails;
    double charge[2]{}, shift=0, flux=0, last=0, idle=0, idleScreen=0, screenCurrent=0;
    bool ready = false;
    // 22 nF / 220k return with 10k driver. Positive grid conduction is
    // extrapolated with a quadratic diode. Eliminate the series resistor.
    double grid(int i, double input, double bias, double rate, double& ig) noexcept {
        double k = rate*22e-9, r = 10000 + 1/k;
        double open = bias + (input-charge[i])/(1+r/220000);
        double resistance = r/(1+r/220000);
        double g = open > 0 ? 2*open/(1+std::sqrt(1+.0016*resistance*open)) : open;
        ig = (open-g)/resistance;
        charge[i] += (g-bias)/220000/k + ig/k;
        return g;
    }
    Sample process(Settings cfg, double input, double rate) noexcept {
        if (!std::isfinite(input) || !std::isfinite(rate) || rate<1000 ||
            !std::isfinite(cfg.bias) || !std::isfinite(cfg.supply) || !std::isfinite(cfg.load) ||
            cfg.load<=0 || cfg.supply<=0) return {};
        auto r = opt.rating();
        auto read=[&](double a,double g,double s) { return law(opt.type,a,std::min(0.,g),s); };
        double nominalScreen = opt.screen*cfg.supply*r.screen/r.plate;
        double tap = opt.type == Direct ? 0 : opt.tap;
        if (tap > 0) nominalScreen = cfg.supply;
        double count=opt.push ? 2. : 1.;
        bool common=opt.push && opt.cathode && !tap && opt.screen==1 &&
                    (opt.type==EL84Type || opt.type==EL34Type);
        if (!ready) {
            // Reference the component values to the rated DC point. Never
            // capture the first sample of an external CV as a permanent trim.
            auto dc = read(r.plate,-r.bias,tap ? r.plate : opt.screen*r.screen);
            if (common)
                dc = opt.type==EL84Type ? Flow{.036,.004} : Flow{.075,.0115};
            idle = dc[0]; idleScreen = dc[1];
            auto start=read(cfg.supply,cfg.bias,nominalScreen);
            flux = opt.push ? 0 : start[0]+tap*start[1];
            ready = true;
        }
        double b = std::clamp(cfg.supply-rails.b-shift, .08*r.plate, 1.45*r.plate);
        double s = tap ? b : std::clamp(nominalScreen-rails.screen-shift,0.,1.5*r.screen);
        double ig=0, ig2=0;
        double g=grid(0,input,cfg.bias-shift,rate,ig);
        double h=opt.push ? grid(1,-input,cfg.bias-shift,rate,ig2) : 0;
        double load=cfg.load*(opt.push?.25:1.);
        // Primary current balance. Flux is stored in equivalent linear
        // magnetising amperes, with a saturating branch about the DC bias.
        double center=opt.push ? 0 : idle+tap*idleScreen;
        double ac=flux-center;
        double q=ac*r.load/r.plate*opt.core;
        double magnet=flux+ac*q*q*2;
        Flow left{},right{};
        auto residual=[&](double v) {
            left=read(b-v,g,s-tap*v);
            if (opt.push) right=read(b+v,h,s+tap*v);
            return v-load*(left[0]-right[0]+tap*(left[1]-right[1])-magnet);
        };
        double lo=-b, hi=b, v=std::clamp(last,lo,hi);
        double f=residual(v);
        // Safeguarded secant iteration, bounded even for a CV discontinuity.
        double slope=1.5;
        for (int n=0; n<12 && std::abs(f)>.00001; ++n) {
            if (f>0) hi=v; else lo=v;
            double next=v-f/slope;
            if (next<lo || next>hi) next = n==0 ? std::clamp(next,lo,hi) : .5*(lo+hi);
            if (next==v) break;
            double err=residual(next);
            slope=std::clamp((err-f)/(next-v),.5,80.);
            f=err; v=next;
        }
        last=v;
        double ia=left[0]+right[0], is=left[1]+right[1];
        screenCurrent=is;
        double da=ia-count*idle, ds=is-count*idleScreen;
        rails.update(da+tap*ds,(1-tap)*ds,r.sourceR*opt.sag,(tap ? 0 : r.screenR)*opt.sag,
                     opt.reserve*16e-6,rate);
        if (opt.cathode) {
            double rk=common ? 130. : r.bias/std::max(.01,count*(idle+idleScreen));
            shift+=(rk*(da+ds+ig+ig2)-shift)/(1+rate*rk*220e-6);
        }
        // A linear primary must also accommodate the full quiescent
        // current at the extremes of supply and bias, without rectifying DC.
        double limit=opt.core==0 ? 4. : 2*r.plate/r.load;
        flux=std::clamp(flux+v*(6.28318530718*16/(rate*(opt.push?.25:1.)*r.load)),
                        center-limit,center+limit);
        return {-v,{b-v,g,{ia/count,ig+ig2},true}};
    }
};
} // namespace power
} // namespace tubes
