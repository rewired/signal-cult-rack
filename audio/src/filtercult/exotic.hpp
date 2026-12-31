#pragma once
#include "oxo/FilterModels.hpp"
#include "freeze.hpp"
#include <memory>

namespace cult {
using namespace oxo::s2;
enum NewMode {
    K35=kFilterModeCount,Wasp,Steiner,Dispersive,Modal,Pluck,ShiftFeedback,
    Freeze,DynamicNotch,Chaos,Fractal,Sideband,
    VectorFilter,TwinResonance,StereoOrbit,TiltEQ,HarmonicComb,MovingFormants,
    SpectralGate,FeedbackMatrix,DynamicTilt,ResonantCluster,ModeCount
};
inline bool freezeHeld(bool patched, bool gate, int shape) {
    return patched ? gate : shape > 95;
}
struct Description {const char* title;const char* shape;const char* detail;};
inline constexpr Description newModes[]={
    {"Soft 2-Pole","LP to HP","Clip"},
    {"CMOS Buzz","LP to HP","Bias"},
    {"Steiner-Parker style","Mode","Diodes"},
    {"Dispersive Comb","Disperse","Damping"},
    {"Modal Resonator","Material","Decay"},
    {"Karplus-Strong","Damping","Pluck"},
    {"Shift Feedback","Shift","Delay"},
    {"Spectral Freeze","Freeze","Tilt"},
    {"Dynamic Notch","Follow","Release"},
    {"Chaotic Filter","Chaos","Speed"},
    {"Fractal Bank","Spread","Balance"},
    {"Hilbert Sideband","Sideband","Shift"},
    {"Vector Filter","X","Y"},
    {"Twin Resonance","Spacing","Balance"},
    {"Stereo Orbit","Width","Phase"},
    {"Tilt EQ","Tilt","Width"},
    {"Harmonic Comb","Harmonics","Detune"},
    {"Moving Formants","Vowel","Spacing"},
    {"Spectral Gate","Threshold","Release"},
    {"Feedback Matrix","Routing","Saturation"},
    {"Dynamic Tilt","Sensitivity","Release"},
    {"Resonant Cluster","Density","Spread"}
};
static_assert(std::size(newModes)+kFilterModeCount==ModeCount);

// Fast rational Padé approximation of tanh (matches Lambert's continued fraction, |err| < 1e-4).
inline double fastTanh(double x) {
    const double x2=x*x;
    if(x2>24.7)return x>0?1.:-1.;
    return x*(135135.+x2*(17325.+x2*(378.+x2)))/(135135.+x2*(62370.+x2*(3150.+28.*x2)));
}

// Independent two-integrator sections. Bound the frequency below Nyquist
// and use energy-preserving state updates during parameter modulation.
struct Section {
    double z1=0,z2=0;
    struct Tap {double lp,bp,hp;};
    static inline double coeffG(double f){
        return std::tan(M_PI*std::clamp(f,1e-6,.435));
    }
    inline Tap runG(double x,double g,double invDenom,double damping){
        double bp=(z1+g*(x-z2))*invDenom;
        double lp=z2+g*bp;
        z1=2*bp-z1;z2=2*lp-z2;
        return {lp,bp,x-lp-damping*bp};
    }
    inline double runBp(double x,double g,double invDenom){
        double bp=(z1+g*(x-z2))*invDenom;
        double lp=z2+g*bp;
        z1=2*bp-z1;z2=2*lp-z2;
        return bp;
    }
    Tap run(double x,double f,double damping){
        double g=coeffG(f);
        return runG(x,g,1./(1+g*(g+damping)),damping);
    }
};

// Quadrature pair of second-order allpass cascades, coefficients
// after Olli Niemitalo. The two paths differ by one sample.
struct Quadrature {
    double mem[2][8]{},last=0;
    double oscRe=1,oscIm=0,cosStep=1,sinStep=0,lastStep=-1e9;
    int slot=0;
    uint8_t normCount=0;
    double shift(double x,double step,double side){
        static constexpr double c[]={.479400835,.876218494,.976597590,.997499256,
                                     .161758498,.733028932,.945349700,.990599157};
        auto branch=[&](int start){
            double v=x;
            for(int j=start;j<start+4;j++){
                double y=c[j]*v+mem[slot][j];
                mem[slot][j]=c[j]*y-v;
                v=y;
            }
            return v;
        };
        double i=last;last=branch(0);
        double q=branch(4);slot^=1;
        if(step!=lastStep){
            lastStep=step;
            const double angle=2*M_PI*step;
            cosStep=std::cos(angle);
            sinStep=std::sin(angle);
        }
        const double nr=oscRe*cosStep-oscIm*sinStep;
        const double ni=oscRe*sinStep+oscIm*cosStep;
        oscRe=nr;oscIm=ni;
        if(++normCount==0){
            const double inv=1./std::sqrt(oscRe*oscRe+oscIm*oscIm);
            oscRe*=inv;oscIm*=inv;
        }
        return i*oscRe+side*q*oscIm;
    }
};

struct Exotic {
    struct State {
        Section bank[15];
        Quadrature iq;
        double a=0,b=0,c=0,env=0,ap[4]{},wander=.3127,time=0;
        int write=0,valid=0,burst=0;
        uint32_t seed=0x9e3779b9u;
    } z;
    struct Cache {
        double lastCut=-1e9,f=0.01;
        double k35F=-1,k35G=0;
        double waspF=-1,waspG=0;
        double steinerF=-1,steinerR=-1,steinerG=0,steinerInv=1;
        double shiftF=-1,shiftG=0,shiftInv=1;
        double sideF=-1,sideR=-1,sideG=0,sideInv=1;
        double dispB=-1,dispAlpha=1;
        double modalU=-1,modalV=-1,modalF=-1,modalR=-1,modalA=-1,modalB=-1;
        int modalCount=0;
        double modalG[8]{},modalInv[8]{},modalW[8]{};
        double fracF=-1,fracR=-1,fracA=-1,fracB=-1,fracNorm=1;
        int fracCount=0,fracIdx[15]{};
        double fracG[15]{},fracInv[15]{},fracW[15]{},fracRatio[15]{};
    } cache;
    double rate=48000;
    int freezePhase=0;
    std::unique_ptr<SpectralFreeze> spectral;
    std::vector<float> delay;
    Exotic() : spectral(std::make_unique<SpectralFreeze>()) {}
    void setFreezePhase(int phase){
        freezePhase=phase;
        if(spectral)spectral->setPhase(phase);
    }
    void prepare(double sr){
        rate=sr;delay.resize(size_t(sr/12)+4);
        if(!spectral)spectral=std::make_unique<SpectralFreeze>();
        spectral->setPhase(freezePhase);
        spectral->prepare();
        cache={};
        reset();
    }
    void reset(bool clearSpectrum=true){z={};cache={};if(clearSpectrum&&spectral)spectral->reset();}
    double read(double n){
        if(delay.size()<4)return 0;
        n=std::isfinite(n)?std::clamp(n,1.,double(delay.size()-2)):1.;
        int a=int(n);
        auto at=[&](int lag){
            if(lag>z.valid)return 0.f;
            int k=z.write-lag;
            return delay[k<0?k+int(delay.size()):k];
        };
        return std::lerp(double(at(a)),double(at(a+1)),n-a);
    }
    void write(double x){
        if(delay.empty())return;
        delay[z.write]=float(x);
        if(++z.write==int(delay.size()))z.write=0;
        z.valid=std::min(z.valid+1,int(delay.size()));
    }
    static double pole(double x,double g,double& s){
        double y=s+g*(x-s);
        s=2*y-s;
        return y;
    }
    double tick(double x,double cutoff,const FilterSlotSettings& p,bool held,bool patched,bool pluck,const Exotic* shared,bool right=false,double u=.5,double v2=.5){
        double safeCut=std::isfinite(cutoff)?std::clamp(cutoff,0.,127.):0.;
        if(safeCut!=cache.lastCut){
            cache.lastCut=safeCut;
            cache.f=std::min(.43,18*std::exp2(safeCut/12.7)/rate);
        }
        const double f=cache.f;
        const double r=p.resonance/127.,a=p.shape/127.,b=p.detail/127.;
        x=FilterModel::Drive(x,p.drive);
        switch(p.mode){
        case K35:{
            // Cascaded low passes with a high-passed positive feedback path.
            if(f!=cache.k35F){
                cache.k35F=f;
                double t=std::tan(M_PI*f);
                cache.k35G=t/(1+t);
            }
            const double g=cache.k35G;
            double first=pole(x,g,z.a);
            double gain=1+6*b;
            double k=2.15*r;
            double u=(first+k*(1-g)*((1-g)*z.b-z.c))/(1-k*g*(1-g));
            double low=pole(fastTanh(gain*u)/gain,g,z.b);
            pole(low,g,z.c);
            return std::lerp(low,x-2*first+low,a);
        }
        case Wasp:{
            // Biased inverter-like saturation in a two-integrator loop.
            const double bias=(b-.5)*1.6;
            const double tanhBias=fastTanh(bias);
            auto inv=[&](double v){return fastTanh(2.4*v+bias)-tanhBias;};
            if(f!=cache.waspF){
                cache.waspF=f;
                cache.waspG=std::min(1.,2*std::sin(M_PI*f*.5));
            }
            const double g=cache.waspG;
            const double damp=1.25-1.42*r;
            double hp=0;
            for(int j=0;j<2;j++){
                hp=inv(x-z.b-damp*z.a)*.55;
                z.a=std::clamp(z.a+g*(hp-.08*z.a*z.a*z.a),-2.,2.);
                z.b=std::clamp(z.b+g*.55*inv(z.a),-2.,2.);
            }
            return std::lerp(z.b,hp,a);
        }
        case Steiner:{
            // LP, BP and HP injection points with a nonlinear diode return.
            const double k=1.6-1.53*r;
            if(f!=cache.steinerF||r!=cache.steinerR){
                if(f!=cache.steinerF){
                    cache.steinerF=f;
                    cache.steinerG=std::tan(M_PI*f);
                }
                cache.steinerR=r;
                cache.steinerInv=1./(1+cache.steinerG*(k+cache.steinerG));
            }
            const double g=cache.steinerG;
            const double d=1+5*b;
            const double lp=std::max(0.,1-2*a),hp=std::max(0.,2*a-1);
            const double bp=1-lp-hp;
            const double drive=std::asinh(d*(x+.42*r*z.c))/d;
            const double v=(z.a+g*(drive-z.b))*cache.steinerInv;
            const double low=z.b+g*v;
            z.a=2*v-z.a;z.b=2*low-z.b;
            const double high=drive-low-k*v;
            z.c=fastTanh(lp*low+bp*v+hp*high);
            return z.c;
        }
        case Dispersive:{
            double v=read(1/f);
            double k=.02+.94*std::pow(a,.5+u);
            for(double& s:z.ap){
                double y=s-k*v;s=v+k*y;v=y;
            }
            if(b!=cache.dispB){
                cache.dispB=b;
                cache.dispAlpha=b>0?1.-std::pow(.96*b,48000./rate):1.;
            }
            z.a+=cache.dispAlpha*(v-z.a);
            write(fastTanh(x+.992*r*z.a));
            return .5*(x+v);
        }
        case Modal:{
            if(u!=cache.modalU||v2!=cache.modalV||f!=cache.modalF||r!=cache.modalR||a!=cache.modalA||b!=cache.modalB){
                cache.modalU=u;cache.modalV=v2;cache.modalF=f;cache.modalR=r;cache.modalA=a;cache.modalB=b;
                int count=0;
                const double baseDamp=(1-r)*(.012+.27*(1-b));
                for(int i=1;i<=8;i++){
                    double partial=f*i*std::sqrt(1+.12*a*a*(i*i-1));
                    if(partial>.435)break;
                    double damp=.001+baseDamp*(1+.24*(1-v2)*i);
                    double g=Section::coeffG(partial);
                    cache.modalG[count]=g;
                    cache.modalInv[count]=1./(1+g*(g+damp));
                    cache.modalW[count]=(.05+std::sqrt(damp))*(1-.75*std::pow(std::sin(M_PI*(u-.5)*i),2))/i;
                    ++count;
                }
                cache.modalCount=count;
            }
            double sum=0;
            for(int i=0;i<cache.modalCount;i++)
                sum+=z.bank[i].runBp(x,cache.modalG[i],cache.modalInv[i])*cache.modalW[i];
            return fastTanh(sum);
        }
        case Pluck:{
            if(pluck)z.burst=std::max(2,int(1/f));
            double excitation=0;
            if(z.burst>0){
                z.seed=z.seed*1664525u+1013904223u;
                excitation=(double(z.seed)/2147483648.-1)*b;
                z.c+=std::min(1.,.04+1.92*v2)*(excitation-z.c);
                excitation=(v2>.5?excitation+(v2-.5)*(excitation-z.env):z.c)*(.6+.8*u);
                z.env=z.c;
                excitation*=1+.45*std::sin((u-.5)*2*M_PI*z.burst*f);
                --z.burst;
            }
            double y=read(1/f-.5*a);
            double loss=std::lerp(y,z.a,.5*a);z.a=y;
            double value=x+excitation+(.68+.318*r)*loss;
            write(value/(1+.08*std::abs(value)));
            return y;
        }
        case ShiftFeedback:{
            double echo=read(1+b*b*rate*.045);
            double shift=a<.5?-1:1;
            z.a+=std::min(1.,.01+1.98*u)*(echo-z.a);
            double shifted=z.iq.shift(u>.5?echo+(u-.5)*(echo-z.b):z.a,(.005+std::abs(2*a-1))*f,shift);
            z.b=echo;
            if(f!=cache.shiftF){
                cache.shiftF=f;
                cache.shiftG=Section::coeffG(f);
                cache.shiftInv=1./(1+cache.shiftG*(cache.shiftG+.85));
            }
            double y=z.bank[0].runG(x+.98*r*fastTanh(shifted),cache.shiftG,cache.shiftInv,.85).lp;
            write(y);return y+.4*shifted;
        }
        case Freeze:
            return spectral?spectral->tick(x,f,r,b,freezeHeld(patched,held,p.shape),-1,rate,u,v2):x;
        case DynamicNotch:{
            double level=std::abs(x);
            double tau=level>z.env?.000125*std::exp2(8*u):.01+.65*b*b;
            z.env+=(level-z.env)/(1+tau*rate);
            double center=f*std::exp2((a-.5)*8*std::min(1.,z.env*std::exp2(6*(.5-v2))));
            auto y=z.bank[0].run(x,center,1.8-1.77*r);
            return y.lp+y.hp;
        }
        case Chaos:{
            const double rateStep=(.4+250*b*b)/rate;
            z.time+=rateStep;
            if(z.time>=1){
                z.time-=1;z.wander=3.97*z.wander*(1-z.wander);
            }
            z.a+=(z.wander-z.a)*std::min(1.,rateStep*5*std::exp2(6*(.5-u)));
            auto y=z.bank[0].run(fastTanh(x+.6*r*z.b),f*std::exp2(5*a*(z.a-.5)),1.6-1.53*r);
            z.b=fastTanh(y.bp);
            return fastTanh(y.lp);
        }
        case Fractal:{
            // The binary tree's pitch offsets and depths do not depend on cutoff.
            // Reuse coefficients across identical voices, never the filter states.
            const Cache* c=shared?&shared->cache:&cache;
            if(!shared){
                if(a!=cache.fracA||b!=cache.fracB){
                    static constexpr auto tree=[] {
                        struct Node {double offset; int depth;};
                        std::array<Node,15> nodes{};
                        for(int i=1;i<15;i++){
                            const auto parent=nodes[(i-1)/2];
                            nodes[i]={((i&1)?-1.:1.)+.38*parent.offset,parent.depth+1};
                        }
                        return nodes;
                    }();
                    double weights[4]={1};
                    for(int i=1;i<4;i++)weights[i]=weights[i-1]*(.22+.48*b);
                    for(int i=0;i<15;i++){
                        if(a!=cache.fracA)cache.fracRatio[i]=std::exp2(tree[i].offset*(.3+1.7*a));
                        cache.fracW[i]=weights[tree[i].depth];
                    }
                    if(a!=cache.fracA)cache.fracF=-1;
                    cache.fracA=a;cache.fracB=b;
                }
                if(f!=cache.fracF||r!=cache.fracR){
                    const double damp=.04+1.1*(1-r);
                    cache.fracNorm=std::sqrt(damp);
                    int count=0;
                    for(int i=0;i<15;i++){
                        const double freq=f*cache.fracRatio[i];
                        if(freq>=.435)continue;
                        const double g=f==cache.fracF?cache.fracG[count]:Section::coeffG(freq);
                        cache.fracIdx[count]=i;
                        cache.fracG[count]=g;
                        cache.fracInv[count]=1./(1+g*(g+damp));
                        ++count;
                    }
                    cache.fracCount=count;
                    cache.fracF=f;cache.fracR=r;
                }
            }
            double sum=0;
            for(int k=0;k<c->fracCount;k++){
                const int i=c->fracIdx[k];
                if(i<(u<.25?3:u<.5?7:15))sum+=c->fracW[i]*z.bank[i].runBp(x,c->fracG[k],c->fracInv[k]);
            }
            return fastTanh(sum*c->fracNorm);
        }
        case Sideband:{
            const double damp=1.5-1.45*r;
            if(f!=cache.sideF||r!=cache.sideR){
                if(f!=cache.sideF){
                    cache.sideF=f;
                    cache.sideG=Section::coeffG(f);
                }
                cache.sideR=r;
                cache.sideInv=1./(1+cache.sideG*(cache.sideG+damp));
            }
            double bp=z.bank[0].runBp(x,cache.sideG,cache.sideInv);
            return z.iq.shift(fastTanh(bp),f*b,2*a-1);
        }
        case VectorFilter:{
            // Bilinear surface: LP/BP on the first edge, notch/HP opposite.
            const double d=1.6-1.54*r;
            auto t=z.bank[0].run(x,f,d);
            return std::lerp(std::lerp(t.lp,d*t.bp,a),std::lerp(t.lp+t.hp,t.hp,a),std::pow(b,.5+u));
        }
        case TwinResonance:{
            const double ratio=std::exp2(2*a),d=1.1-1.06*r;
            const double lo=z.bank[0].run(x,f/ratio,d*(.5+u)).bp;
            const double hi=z.bank[1].run(x,f*ratio,d*(1.5-u)).bp;
            return std::sqrt(d)*std::lerp(lo,hi,b);
        }
        case StereoOrbit:{
            // Mirror the two phase networks around cutoff, even with mono input.
            const double side=right?1.:-1.,d=1.4-1.3*r;
            auto t=z.bank[0].run(x,f*std::exp2(side*a),d);
            const double allpass=x-2*d*t.bp;
            const double g=Section::coeffG(f*std::exp2(side*a*(4*b-2)+(u-.5)*2));
            return 2*pole(allpass,g/(1+g),z.a)-allpass;
        }
        case TiltEQ:
        case DynamicTilt:{
            const bool dynamic=p.mode==DynamicTilt;
            double tilt=2*a-1;
            if(dynamic){
                const double level=std::abs(x);
                const double tau=level>z.env?.0001875*std::exp2(8*u):.015+.985*b*b;
                z.env+=(level-z.env)/(1+tau*rate);
                tilt=2*v2*(2*std::clamp(z.env*std::exp2(6*a-1),0.,1.)-1);
            }
            const double width=dynamic?1:std::exp2(3*b);
            const double d=1.8-1.25*r,gain=std::exp2(1.5*tilt);
            const double low=z.bank[0].run(x,f/width,d).lp;
            const double high=z.bank[1].run(x,f*width,d).hp;
            return x+(gain-1)*high+(1/gain-1)*low;
        }
        case HarmonicComb:{
            const double ratio=std::exp2((2*b-1)/24);
            double taps=std::lerp(read(1/(f*ratio)),read((.25+.5*u)*ratio/f),a);
            z.a+=std::min(1.,2.05-2*v2)*(taps-z.a);
            write(x+.96*r*fastTanh(v2<.5?taps+(.5-v2)*(taps-z.b):z.a));z.b=taps;
            return .5*(x+taps);
        }
        case MovingFormants:{
            // Three continuous trajectories in log-frequency space.
            const double phase=2*M_PI*a,spread=.55+.9*b,d=.35-.31*r;
            double sum=0;
            for(int i=0;i<3;i++){
                double oct=(i-1)*spread+.42*std::cos(phase-2*M_PI*i/3);
                sum+=(1-.44*(1-u)*i)*z.bank[i].run(x,f*std::exp2(oct),d).bp;
            }
            return .55*std::sqrt(d)*sum;
        }
        case SpectralGate:
            return spectral ? spectral->tick(x,f,r,b,false,a,rate,u,v2) : x;
        case FeedbackMatrix:{
            // Rotate the previous band outputs before bounded feedback.
            const double angle=M_PI*a,c=std::cos(angle),s=std::sin(angle);
            const double drive=1+9*b*b;
            auto loop=[&](double v){return .94*r*fastTanh(drive*v)/drive;};
            double l=x+loop(c*z.a-s*z.b),h=x+loop(s*z.a+c*z.b);
            z.a=z.bank[0].run(l,f*(.96-.48*u),1.8-1.6*v2).bp;
            z.b=z.bank[1].run(h,f*(1.04+.7*u),1.8-1.6*v2).bp;
            return .5*(z.a+z.b);
        }
        case ResonantCluster:{
            // Fade partials in continuously without leaving dormant filter states.
            double sum=0,norm=0,d=.5-.47*r;
            for(int i=0;i<9;i++){
                const double w=std::clamp(1+8*a-i,0.,1.);
                const int step=(i%2?1:-1)*((i+1)/2);
                sum+=w*(1+(v2-.5)*step*.4)*z.bank[i].run(x,f*std::exp2(u*step*b),d).bp;
                norm+=w;
            }
            return std::sqrt(d)*sum/norm;
        }
        default:return x;
        }
    }
};
}
