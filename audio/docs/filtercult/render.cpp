#include <iostream>
#include <memory>
#include <fstream>
#include <vector>
#include <random>
#include "../../src/filtercult/channel.hpp"
using namespace cult;
#include "../../build/catalogue.inc"
#include "../../src/filtercult/catalogue.hpp"

#include "response.hpp"

namespace panelPrint {
constexpr int LEFT=COUNT,RIGHT=COUNT+1,GATE=COUNT+2,NOTE=COUNT+3;
#include "../../build/panel-geometry.inc"
struct Ink { const char* role; float a = 1.f; };
Ink ink() { return {"panel"}; }
Ink rgb(int) { return {"output"}; }
namespace settings { constexpr bool preferDarkPanels = true; }

void write(std::ostream& out, int mode) {
    auto label = [mode](std::ostream& stream, float x, float y, std::string_view text, Ink color, float size) {
        stream << mode << '\t' << x << '\t' << y << '\t' << size << '\t' << color.role
               << '\t' << color.a << '\t' << text << '\n';
    };
    auto& g = out;
    #include "../../build/panel-print.inc"
}
}

int main(){
    std::ofstream print("build/panel-print.tsv");
    for (int i = 0; i < ModeCount; ++i)
        panelPrint::write(print, i);
    std::ofstream curves("build/curves.txt");
    std::ofstream out("build/clips.pcm",std::ios::binary);
    std::ofstream table("build/labels.tsv");
    auto probe=std::make_unique<Channel>();
    probe->prepare(48000);
    Channel c,right;
    c.prepare(48000);
    for(auto& family:families)for(int m:family.modes)
        table<<m<<"\t"<<family.title<<"\t"<<modeName(m)<<"\t"<<extra(m,SHAPE)<<"\t"<<extra(m,DETAIL)<<"\t"<<modelTags[m].c<<"\t"<<modelTags[m].d<<"\n";
    for(int m=0;m<=ModeCount;m++){
        std::mt19937 rng(456);
        c.reset();
        Setting s;
        s.p.mode=m;
        s.p.resonance=64;
        s.p.drive=0;
        s.p.shape=s.p.detail=64;
        if(m<ModeCount){
            response(curves,*probe,s);
            c.reset();
        }
        s.patched=true;
        const uint8_t channels=m==StereoOrbit?2:1;
        out.put(char(channels));
        if(channels==2)right.reset();
        std::vector<double> samples;
        double peak=0;
        for(int i=0;i<76800;i++){
            int beat=i/19200;
            double t=i%19200/48000.;
            double f=110*std::pow(2.,std::array<int,4>{0,7,12,3}[beat]/12.);
            double x=(.45*(2*std::fmod(t*f,1.)-1)+.32*(2.*rng()/rng.max()-1))*exp(-7*t);
            s.held=m==Freeze?(i>9500&&i<58000):t<.22;
            for(int side=0;side<channels;side++){
                s.right=side!=0;
                double y=m==ModeCount?x:(side?right:c).tick(x,s);
                y*=std::min({1.,i/120.,(76799-i)/1200.});
                if(!std::isfinite(y))return 1;
                peak=std::max(peak,std::abs(y));
                samples.push_back(y);
            }
        }
        if(peak<1e-8){std::cerr<<"Silent "<<m<<"\n";return 2;}
        for(double y:samples){
            int16_t v=std::lround(20000*y/peak);
            out.write((char*)&v,2);
        }
    }
    return out&&table&&curves?0:3;
}
