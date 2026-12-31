#pragma once
#include <string>
#include <algorithm>
#include <atomic>
#include <cstdint>
namespace sc {
struct Rhythm {
    static constexpr int ticks = 1260; // 10080 per quarter, including ninths.
    static constexpr const char* forms[] = {"","",".","..","t","5t","7t","9t"};
    static constexpr const char* names[] = {"Off","Straight","Dotted","Double dotted","Triplet 3:2","5:4","7:4","9:8"};
    static constexpr const char* bases[] = {"w","h","q","e","s","z","bar"};
    static constexpr const char* beats[] = {"q","q.","e","h"};
    static constexpr double factors[] = {1,1.5,.5,2};
    int base=3, form=0, size=8;
    uint64_t cells=0, upper=0;
    bool follow=false;
    int level(int j) const {
        if (size <= 0) return 0;
        int i=((j%size)+size)%size;
        return ((i<32?cells:upper) >> (2*(i%32))) & 3;
    }
    void set(int i,int value) {
        auto& word=i<32?cells:upper;
        int shift=2*(i%32);
        word=(word & ~(uint64_t(3)<<shift)) | (uint64_t(value&3)<<shift);
    }
    void toggle(int i) { set(i,level(i)+1); }
    void rotate(int amount) {
        if (size <= 0) return;
        auto original=*this;
        int shift=((amount%size)+size)%size;
        for(int i=0;i<size;++i) set(i,original.level(i+size-shift));
    }
    void duplicate() {
        int old=size;
        size=std::min(64,2*size);
        for(int i=old;i<size;++i) set(i,level(i-old));
        follow=false;
    }
    void fill(int hits) {
        hits=std::clamp(hits,0,size);
        for(int i=0;i<size;++i) set(i,(i*hits)%size<hits?0:3);
    }
    double units(int bar) const {
        constexpr double mul[]={1,1,1.5,1.75,2./3,4./5,4./7,8./9};
        return base==6 ? double(bar)/size : (32>>base)*mul[form];
    }
    // The first editor saved up to 20 cells as a JSON integer.
    static Rhythm legacy(int64_t v) {
        Rhythm r{int(v>>4&15),int(v&15),int(v>>8&255),uint64_t(v)>>16};
        if (v<=0 || r.base>6 || !r.form || r.form>7 || r.size<1 || r.size>20 || v>>56) return {};
        return r;
    }
    bool operator==(const Rhythm& r) const {
        return base==r.base && form==r.form && size==r.size && follow==r.follow &&
               cells==r.cells && upper==r.upper;
    }
    std::string code() const {
        if (!form) return {};
        std::string s=std::string("@")+bases[base]+(base==6?"":forms[form])+(follow?"+:":":");
        for(int i=0;i<size;++i) s+="xXo-"[level(i)];
        return s;
    }
    bool parse(const std::string& token) {
        auto sep=token.find(':');
        if(token.empty() || token[0]!='@' || sep==std::string::npos) return false;
        Rhythm tmp;
        tmp.size=int(token.size()-sep-1);
        if(tmp.size<1 || tmp.size>64) return false;
        tmp.follow=sep>1 && token[sep-1]=='+';
        tmp.cells=tmp.upper=0;
        for(int i=0;i<tmp.size;++i) {
            auto k=std::string("xXo-").find(token[sep+i+1]);
            if(k==std::string::npos) return false;
            tmp.set(i,int(k));
        }
        for(int b=0;b<=6;++b)
            for(int f=1;f<=7;++f) {
                tmp.base=b; tmp.form=f;
                if(tmp.code()==token) { *this=tmp; return true; }
            }
        return false;
    }
    static double duration(const std::string& t) {
        if(t.empty() || t.size()>3) return 0;
        auto b=std::string("whqesz").find(t[0]);
        if(b>=6) return 0;
        for(int f=1;f<=7;++f) if(t.substr(1)==forms[f]) return Rhythm{int(b),f}.units(0);
        return 0;
    }
};

// Single editor writer. The audio thread keeps its last snapshot during a write.
struct RhythmSlot {
    std::atomic<uint64_t> low{0},high{0};
    std::atomic<unsigned> version{0},meta{0};
    void store(Rhythm r) {
        ++version;
        low=r.cells;
        high=r.upper;
        meta=r.form|(r.base<<4)|(r.size<<8)|(unsigned(r.follow)<<16);
        ++version;
    }
    bool read(Rhythm& out) const {
        unsigned a=version.load();
        if(a&1) return false;
        unsigned v=meta.load();
        Rhythm r{int(v>>4&15),int(v&15),int(v>>8&255),low.load(),high.load(),bool(v>>16)};
        if(version.load()!=a) return false;
        out=r.form?r:Rhythm{};
        return true;
    }
    // UI/JSON-thread blocking read; audio thread must use non-blocking read().
    Rhythm loadBlocking() const {
        Rhythm r;
        while(!read(r)) {}
        return r;
    }
    Rhythm load() const { return loadBlocking(); }
};
}
