// 48 kHz mono input, stereo wet output. Julian Parker (2011), sections 2, 3.1
// https://doi.org/10.1155/2011/646134 . Full rate, custom tank and decay.
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

struct Delay {
    float z[4096]{};
    int i=0;
    float tick(float x, int length) {
        float y=z[i];
        z[i]=x;
        if (++i==length) i=0;
        return y;
    }
};

template<int M, int MaxK>
struct Cascade {
    float z[MaxK][M]{};
    int i=0;
    float tick(float x, int k, float a) {
        for (auto& s : z[i]) {
            float y=s+a*x;
            s=x-a*y;
            x=y;
        }
        if (++i==k) i=0;
        return x;
    }
};

struct Biquad {
    double b=0, b1=0, a1=0, a2=0, s=0, t=0;
    void setup(double hz, double q, bool high=false) {
        double w=6.283185307179586*hz/48000, c=cos(w), alpha=sin(w)/(2*q);
        b=(1+(high?c:-c))/(2*(1+alpha));
        b1=(high?-2:2)*b;
        a1=-2*c/(1+alpha);
        a2=(1-alpha)/(1+alpha);
    }
    double tick(double x) {
        double y=b*x+s;
        s=b1*x-a1*y+t;
        t=b*x-a2*y;
        return y;
    }
};

// Fourth-order Butterworth, twice in series for each LR8 crossover arm.
struct Butter {
    Biquad p,q;
    void setup(double f,bool hp=false) {
        p.setup(f,.5411961,hp);
        q.setup(f,1.306563,hp);
    }
    double tick(double x) {return q.tick(p.tick(x));}
};

#ifdef DUB
constexpr bool dub=true;
#else
constexpr bool dub=false;
#endif

struct Spring {
    // Additional full-band stretched cascade for the first bouncing chirps.
    Cascade<112,8> splash;
    Biquad bite;
    Butter cut,cut2;
    Delay bounce;
    float drip=0;
    int k, length, align;
    float a, low=0, high=0, damp=0, air=0;
    Delay travel, bypass, fast;
    Cascade<50,16> chirp;
    Cascade<200,1> wide;
    Butter lp[2],hp[2],limit[2];

    Spring(int stretch,int samples,float coeff): k(stretch),length(samples),a(coeff) {
        double fc=24000.0/k;
        bite.setup(fc*.37,.85,true);
        cut.setup(fc*.98);
        cut2.setup(fc*.98);
        align=int(std::round(100*k*(1-a)/(1+a)));
        for(int i=0;i<2;++i) {
            lp[i].setup(fc/2);
            hp[i].setup(fc/2,true);
            limit[i].setup(fc*.97);
        }
    }
    float tick(float x) {
        float v=travel.tick(x-(dub?.956f:.858f)*low,length);
        float lo=float(lp[1].tick(lp[0].tick(v)));
        float hi=float(hp[1].tick(hp[0].tick(v)));
        float y=bypass.tick(lo,align)+chirp.tick(hi,2*k,-a);
        y=float(limit[1].tick(limit[0].tick(y)));
        damp+=(dub?.79f:.56f)*(y-damp);
        low=damp;
        // The quieter broadband branch retains the original full cascade.
        high=wide.tick(fast.tick(x-(dub?.90f:.73f)*high,length/2+17),1,-.62f);
        air+=.67f*(high-air);
        if (!dub) return y+.19f*air;
        float attack=std::tanh(3.8f*float(bite.tick(x)));
        float hit=bounce.tick(attack-.78f*drip,length/2+131);
        drip=float(cut2.tick(cut.tick(splash.tick(hit,k,.70f))));
        return y+.25f*air+1.35f*drip;
    }
};

struct Tank {
#ifdef DUB
    Spring a{6,1891,.66f}, b{7,2183,.63f}, c{8,2459,.61f};
#else
    Spring a{6,1261,.60f}, b{7,1543,.57f}, c{8,1847,.55f};
#endif
    Biquad driver;
    Tank(){driver.setup(155,.707,true);}
    std::array<float,2> tick(float in) {
        float x=float(driver.tick(in));
        if (dub) x=std::tanh(2.4f*x);
        float l=a.tick(x), mid=b.tick(x), r=c.tick(x);
        return {l+.68f*mid+.23f*r, r+.68f*mid+.23f*l};
    }
};

// Offline harness: mono float32 in, interleaved stereo float32 out.
int main(int argc,char** argv) {
    if(argc!=3) return 1;
    auto tank=std::make_unique<Tank>();
    using File = std::unique_ptr<FILE, decltype(&fclose)>;
    File in(fopen(argv[1],"rb"), fclose);
    if (!in) return 2;
    File out(fopen(argv[2],"wb"), fclose);
    if(!out) return 2;
    float x;
    while(fread(&x,sizeof x,1,in.get())==1) {
        auto y=tank->tick(x);
        if(fwrite(y.data(),sizeof(float),2,out.get())!=2) return 3;
    }
    return ferror(in.get()) || fclose(out.release());
}
