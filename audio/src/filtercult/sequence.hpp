#pragma once
#include "catalogue.hpp"

constexpr int MaxSteps=64;
enum ExitKind { Default, Hard, Smooth, Crossfade, Spillover };
constexpr const char* exitNames[]={"Default","Hard","Smooth","Crossfade","Spillover"};
constexpr int durations[]={50,250,500,1000,2000,5000,10000};
struct StepData {
    int mode=7,kind=Default,ms=250;
    float base[4]={.5f,.5f,.5f,.5f},amount[4]={};
    bool operator==(const StepData& other) const {
        return mode==other.mode&&kind==other.kind&&ms==other.ms&&
            std::equal(base,base+4,other.base)&&std::equal(amount,amount+4,other.amount);
    }
};
constexpr int browserParam(int i){return (i%4==3?MIX:CUT+i%4)+(i>=4?COUNT:0);}
struct FilterPreview {
    StepData step;
    std::array<float,8> main{};
    bool active=false;
};
// UI and engine each own one buffer. Exchange the third to transfer a
// complete selection without waiting or touching patch parameters.
struct PreviewExchange {
    static constexpr int ready=4;
    FilterPreview frames[3];
    int writer=0,reader=1;
    std::atomic<int> pending{2};
    void publish(const FilterPreview& frame){
        frames[writer]=frame;
        writer=pending.exchange(writer|ready,std::memory_order_acq_rel)&~ready;
    }
    const FilterPreview& read(){
        if(pending.load(std::memory_order_relaxed)&ready)
            reader=pending.exchange(reader,std::memory_order_acq_rel)&~ready;
        return frames[reader];
    }
};
struct Playlist {
    std::string name="Changing Textures",tags;
    std::vector<StepData> steps;
    bool operator==(const Playlist&) const = default;
    json_t* encode() const {
        auto a=json_array();
        for(auto& s:steps){
            auto row=json_pack("[iii]",s.mode,s.kind,s.ms);
            for(float b:s.base)json_array_append_new(row,json_real(b));
            for(float d:s.amount)json_array_append_new(row,json_real(d));
            json_array_append_new(a,row);
        }
        return json_pack("{s:s,s:s,s:o}","name",name.c_str(),"tags",tags.c_str(),"steps",a);
    }
    static Playlist decode(json_t* j){
        Playlist out;
        if(auto p=json_string_value(json_object_get(j,"name")))out.name=p;
        if(auto p=json_string_value(json_object_get(j,"tags")))out.tags=p;
        auto rows=json_object_get(j,"steps");
        for(size_t n=0;n<json_array_size(rows)&&n<MaxSteps;n++){
            auto row=json_array_get(rows,n);
            if(json_array_size(row)!=11)continue;
            auto at=[&](int i){return json_number_value(json_array_get(row,i));};
            StepData s;
            s.mode=int(std::clamp(at(0),0.,double(ModeCount-1)));
            s.kind=int(std::clamp(at(1),0.,4.));
            s.ms=int(std::clamp(at(2),10.,10000.));
            for(int i=0;i<4;i++){s.base[i]=std::clamp(at(i+3),0.,1.);s.amount[i]=std::clamp(at(i+7),-1.,1.);}
            out.steps.push_back(s);
        }
        return out;
    }
};
inline std::vector<Playlist> factoryLists(){
    std::vector<Playlist> v;
    auto add=[&](std::string name,std::string tags,std::initializer_list<int> ids){
        Playlist l{name,tags,{}};
        for(int id:ids)l.steps.push_back({id-1});
        v.push_back(l);
    };
    add("Changing Textures","Performance Varied",{46,61,67,60,35,57,81,65});
    add("Resonant Bodies","Resonant Metallic",{64,65,35,63,76,81});
    add("Buzz / Ladder","Analog A/B",{61,46});
    add("Freeze Variations","Spectral Ambient",{67,67,67});
    for(int i=0;i<3;i++){v.back().steps[i].base[0]=i?1:0;v.back().steps[i].base[1]=.25f*(i+1);}
    add("Tail test","Test Resonant",{67,8,64,3,65,41});
    auto& t=v.back().steps;
    t[0].kind=Spillover;t[0].ms=5000;t[0].base[0]=1;t[1].kind=Smooth;
    t[2].base[0]=.18f;t[2].base[1]=.98f;t[2].kind=Spillover;t[2].ms=2000;
    t[3].kind=Hard;t[4].kind=Crossfade;t[4].ms=500;
    return v;
}
struct CvFrame {
    float address=0,step=0,rst=0,cv[4]={};
    bool addressed=false,connected[4]={};
};
struct ControlModule:sc::ModuleBase {
    ControlModule(){
        config(0,7,0);
        const char* labels[]={"List address (0–10 V)","Step","Reset","A","B","C","D"};
        for(int i=0;i<7;i++)configInput(i,labels[i]);
    }
    void process(const ProcessArgs&) override;
};
constexpr int MORE=COLOR+1, SLOTS=MORE+4, STRIDE=11, PARAM_END=SLOTS+STRIDE*MaxSteps;
inline int auxParam(int n,int i,bool depth=false){
    if(n>=0)return SLOTS+n*STRIDE+3+i+(depth?4:0);
    if(i<2)return SHAPE+i+(depth?COUNT:0);
    return MORE+i-2+(depth?2:0);
}
inline std::string auxName(int mode,int i){
    if(i<2)return extra(mode,SHAPE+i);
    return i==2?modelTags[mode].c:modelTags[mode].d;
}
struct TailState {
    Setting now{},old{};
    int previous=-2,kind=0,ms=0,left=0,total=0,ramp=0;
    bool second=false,spill=false;
    void change(const Setting& next,int slot,int exit,int duration,float rate){
        if(previous!=-2&&(next.p.mode!=now.p.mode||(previous!=slot&&kind!=Default))){
            old=now;
            spill=kind==Spillover;
            total=left=kind==Hard?0:int(rate*(kind>=Crossfade?ms*.001f:.010f));
            ramp=spill?std::max(1,int(rate*.010f)):total;
            second=kind==Hard?false:!second;
        }
        previous=slot;now=next;kind=exit;ms=duration;
    }
};
