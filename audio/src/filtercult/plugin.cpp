#include <sstream>
#include "../shared/plugin.hpp"
#include "../shared/panel.hpp"
#include <bit>
#include <cstring>
#include "channel.hpp"
using namespace rack;
using namespace cult;

namespace {
constexpr int COLOR=2*COUNT, LEFT=COUNT, RIGHT=COUNT+1, GATE=COUNT+2, NOTE=COUNT+3;
constexpr float defaults[]={7, .60f, .22f, 0, .5f, .5f, 1};
const char* titles[]={"Type","Cutoff","Resonance","Drive","Shape","Detail","Mix"};
const char* colors[]={"Red","Yellow","Green","Blue","Turquoise","Purple"};
std::string narrow(const wchar_t* w) {
    return w ? std::string(w,w+std::wcslen(w)) : "";
}
std::string modeName(int mode){
    mode=std::clamp(mode,0,ModeCount-1);
    return mode<kFilterModeCount?narrow(kFilterModeNames[mode]):newModes[mode-kFilterModeCount].title;
}
std::string extra(int mode, int i) {
    mode=std::clamp(mode,0,ModeCount-1);
    if(mode>=kFilterModeCount){
        auto& info=newModes[mode-kFilterModeCount];
        return i==SHAPE?info.shape:info.detail;
    }
    if(mode==kVowelXY) return i==SHAPE?"Vowel X":"Vowel Y";
    auto e=FilterExtraLabels(mode);
    return narrow(i==SHAPE?e.shape:e.detail);
}
inline float finiteOrZero(float x) {
    return std::isfinite(x)?x:0.f;
}
inline float safeClamp(float x,float lo,float hi) {
    return std::isfinite(x)?std::clamp(x,lo,hi):lo;
}
Model* controlModel=nullptr;
#include "sequence.hpp"
struct ExtraQuantity : ParamQuantity {
    std::string getLabel() override;
};
struct Sample { float dry, wet; int channel; };
// Single audio writer, read-only UI. Overwrite old samples, never block the DSP
// or let a suspended display pin the beginning of the history.
struct AnalyzerHistory {
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static constexpr uint64_t capacity=8192;
    struct Slot {
        std::atomic<uint64_t> stamp{0};
        std::atomic<float> dry{0},wet{0};
        std::atomic<int> channel{0};
    } slots[capacity];
    std::atomic<uint64_t> end{0};
    std::atomic<unsigned> generation{0};
    void clear(){
        // Skip a complete turn so no pre-reset stamp can match a new window.
        end.store(end.load(std::memory_order_relaxed)+capacity,std::memory_order_release);
        generation.fetch_add(1,std::memory_order_release);
    }
    void push(const Sample& sample){
        const auto i=end.load(std::memory_order_relaxed);
        auto& slot=slots[i%capacity];
        slot.stamp.store(0,std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        slot.dry.store(sample.dry,std::memory_order_relaxed);
        slot.wet.store(sample.wet,std::memory_order_relaxed);
        slot.channel.store(sample.channel,std::memory_order_relaxed);
        slot.stamp.store(i+1,std::memory_order_release);
        end.store(i+1,std::memory_order_release);
    }
    bool read(uint64_t index,Sample& out) const {
        const auto& slot=slots[index%capacity];
        if(slot.stamp.load(std::memory_order_acquire)!=index+1)return false;
        Sample sample{slot.dry.load(std::memory_order_relaxed),slot.wet.load(std::memory_order_relaxed),
                      slot.channel.load(std::memory_order_relaxed)};
        std::atomic_thread_fence(std::memory_order_acquire);
        if(slot.stamp.load(std::memory_order_relaxed)!=index+1)return false;
        out=sample;
        return true;
    }
    template<size_t N>
    void latest(Sample (&out)[N],int source) const {
        static_assert(N<=capacity/2);
        auto i=end.load(std::memory_order_acquire);
        size_t pos=N;
        Sample sample;
        while(pos&&i&&read(--i,sample)&&sample.channel==source)
            out[--pos]=sample;
        std::fill_n(out,pos,Sample{});
    }
};
// A negative tag identifies the exact set of unhidden channels, including
// the empty sum. Single-voice monitoring uses the channel number instead.
inline int sumTag(int count,unsigned hidden){
    return -1-int(((1u<<count)-1)&~hidden);
}

// Invert the measured LP24 tuning once. Normalized cutoff spans ten octaves.
struct Tuning {
    double ladder[128];
    Tuning() {
        for(int i=0;i<128;i++)ladder[i]=log2(tables::kLadderCutoffHz[i]/18.);
    }
    double knob(int m,double v) const {
        if(m==kClassicLow24) {
            double oct=v*10;
            int k=std::clamp(int(std::lower_bound(ladder,ladder+127,oct)-ladder),1,126);
            return k-1+(oct-ladder[k-1])/(ladder[k]-ladder[k-1]);
        }
        if(m<kClassicDiode)return std::min(125.,12.624*(v*10+log2(18./16.7)));
        if(m==kNjm2069Low24)return std::clamp(36+12.7*(v*10+log2(18./130.81278265)),0.,127.);
        return 127*v;
    }
};
struct FilterRite : sc::ModuleBase {
    PreviewExchange preview;
    Channel channels[32];
#include "sequence.inc"
    int active=0;
    bool stereoConnected=false;
    float envelope[16]{};
    sc::SchmittGate gates[16];
    bool gating[16]{};
    bool bypassedLast=false;
    float attackCoeff=0.025f, releaseCoeff=0.005f;
    struct CutoffCache {
        int mode=-1;
        float cut=-1.f;
        double knob=76.;
    } cutCache[16];
    struct Snapshot {
        std::array<float,COUNT> values{};
        bool gate=true,visible=false,patched=false;
        float gain=1.f;
    };
    struct VoiceView {
        std::atomic<uint32_t> seq{0};
        std::atomic<float> values[COUNT]{},gain{1.f};
        std::atomic<bool> gate{true},visible{false},patched{false};
        int tail=0;
        void publish(const float* v,bool high,bool show,bool cable,float level){
            const auto version=seq.load(std::memory_order_relaxed);
            seq.store(version+1,std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            for(int i=0;i<COUNT;i++)values[i].store(v[i],std::memory_order_relaxed);
            gate.store(high,std::memory_order_relaxed);
            visible.store(show,std::memory_order_relaxed);
            patched.store(cable,std::memory_order_relaxed);
            gain.store(level,std::memory_order_relaxed);
            seq.store(version+2,std::memory_order_release);
        }
        // On contention the caller keeps its last complete snapshot.
        bool snapshot(Snapshot& out) const {
            for(int attempt=0;attempt<4;attempt++){
                const auto before=seq.load(std::memory_order_acquire);
                if(before&1u)continue;
                Snapshot next;
                for(int i=0;i<COUNT;i++)next.values[i]=values[i].load(std::memory_order_relaxed);
                next.gate=gate.load(std::memory_order_relaxed);
                next.visible=visible.load(std::memory_order_relaxed);
                next.patched=patched.load(std::memory_order_relaxed);
                next.gain=gain.load(std::memory_order_relaxed);
                std::atomic_thread_fence(std::memory_order_acquire);
                if(seq.load(std::memory_order_relaxed)==before){
                    out=next;
                    return true;
                }
            }
            return false;
        }
    } view[16];
    std::atomic<int> selected{-1};
    std::atomic<unsigned> hidden{0};
    void toggleVisibility(int ch,bool invert){
        int n=voices.load();
        if(n<2||ch<0||ch>=n)return;
        unsigned bits=invert?(1u<<n)-1:1u<<ch;
        unsigned mask=hidden.fetch_xor(bits)^bits;
        int focus=selected.load();
        if(focus>=0&&(mask&(1u<<focus)))selected=-1;
    }
    void visualSolo(int ch){
        int n=voices.load();
        if(n<2||ch<0||ch>=n)return;
        hidden.store(((1u<<n)-1)&~(1u<<ch));
        selected=-1; // Keep SUM available to restore all voices.
    }
    int foreground() const {
        int ch=selected.load(std::memory_order_relaxed);
        int n=voices.load(std::memory_order_acquire);
        if(ch>=0&&ch<n)return ch;
        unsigned shownMask=((1u<<n)-1)&~hidden.load();
        if(shownMask&&!(shownMask&(shownMask-1)))return std::countr_zero(shownMask);
        return 0;
    }
    float shown(int param) const {
        return view[foreground()].values[param].load(std::memory_order_relaxed);
    }
    std::atomic<int> voices{1};
    Tuning tuning;
    AnalyzerHistory scope;

    std::atomic<bool> notes{false};
    std::atomic<bool> installing{false};
    StepData lastStep{};
    int divider=0;
    FilterRite() {
        config(PARAM_END,NOTE+1,2);initSequence();
        for(int ch=0;ch<16;ch++){
            channels[2*ch].setFreezePhase(ch*16);alternate[2*ch].setFreezePhase(ch*16);alternate[2*ch+1].setFreezePhase(ch*16);
            channels[2*ch+1].setFreezePhase(ch*16);
        }
        attackCoeff=1.f/(1.f+48000.f*.0008f);
        releaseCoeff=1.f/(1.f+48000.f*.004f);
        std::vector<std::string> names;
        for(int i=0;i<ModeCount;i++)names.push_back(modeName(i));
        configSwitch(TYPE,0,ModeCount-1,defaults[TYPE],titles[TYPE],names);
        configParam(CUT,0,1,defaults[CUT],"Nominal cutoff"," Hz",1024,18);
        for(int i=RES;i<COUNT;i++) {
            if(i==SHAPE||i==DETAIL)configParam<ExtraQuantity>(i,0,1,defaults[i],titles[i]," %",0,100);
            else configParam(i,0,1,defaults[i],titles[i]," %",0,100);
        }
        for(int i=0;i<COUNT;i++) {
            configParam(COUNT+i,-1,1,i==CUT?1:0,std::string(titles[i])+" CV depth"," %",0,100);
            configInput(i,i==CUT?"Cutoff (1 V/oct)":std::string(titles[i])+" CV");
            for(auto& voice:view)voice.values[i]=defaults[i];
        }
        configSwitch(COLOR,0,5,0,"Accent",{colors,colors+6})->randomizeEnabled=false;
        configInput(LEFT,"Left / mono"); configInput(RIGHT,"Right");
        configInput(GATE,"Gate / pluck / freeze");
        configInput(NOTE,"Polyphonic pitch (1 V/oct, C4 at default cutoff)");
        configOutput(0,"Left"); configOutput(1,"Right");
        configBypass(LEFT,0); configBypass(RIGHT,1);
    }
    json_t* dataToJson() override {
        auto j=json_object();
        json_object_set_new(j,"hiddenVoices",json_integer(hidden.load()));
        json_object_set_new(j,"notes",json_boolean(notes.load()));
        json_object_set_new(j,"playlist",snapshot().encode());
        json_object_set_new(j,"active",json_boolean(running.load()));
        json_object_set_new(j,"cursor",json_integer(cursor.load()));
        json_object_set_new(j,"defaultExit",json_integer(fallback.load()));
        return j;
    }
    void dataFromJson(json_t* j) override {
        install(Playlist::decode(json_object_get(j,"playlist")),int(json_integer_value(json_object_get(j,"cursor"))));
        running=json_is_true(json_object_get(j,"active"));
        if(auto v=json_object_get(j,"defaultExit"))fallback=std::clamp(int(json_integer_value(v)),1,4);
        hidden=json_integer_value(json_object_get(j,"hiddenVoices"))&0xffffu;
        selected=-1;
        notes=json_is_true(json_object_get(j,"notes"));
    }
    void onSampleRateChange(const SampleRateChangeEvent& e) override {
        attackCoeff=1.f/(1.f+e.sampleRate*.0008f);
        releaseCoeff=1.f/(1.f+e.sampleRate*.004f);
        for(auto& c:channels)c.prepare(e.sampleRate);
        for(auto& c:alternate)c.prepare(e.sampleRate);
        for(auto& t:tails)t={};
        scope.clear();
        divider=31;
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        active=0;
        stereoConnected=false;
        selected=-1;
        hidden=0;
        notes=false;
        bypassedLast=false;
        voices=1;
        divider=31;
        scope.clear();
        for(int ch=0;ch<16;ch++){
            resetGate(ch);
            view[ch].tail=0;
            view[ch].publish(defaults,true,false,false,1.f);
        }
        for(auto& cc:cutCache)cc={};
        for(auto& c:channels)c.reset();
        for(auto& c:alternate)c.reset();
        for(auto& t:tails)t={};
        running=false;fallback=Smooth;install(factoryLists()[0]);stepGate.reset();rstTrigger.reset();
    }
    static inline int fastRoundPos(float x){
        return int(x+.5f);
    }
    static Setting setting(const float* v,bool gate,const Tuning& tuning,CutoffCache* cache=nullptr) {
        Setting s;
        s.p.mode=std::clamp(fastRoundPos(safeClamp(v[TYPE],0.f,float(ModeCount-1))),0,ModeCount-1);
        float cut=safeClamp(v[CUT],0.f,1.f);
        if(cache&&cache->mode==s.p.mode&&cache->cut==cut){
            s.cutoff=cache->knob;
        }else{
            s.cutoff=tuning.knob(s.p.mode,cut);
            if(cache){cache->mode=s.p.mode;cache->cut=cut;cache->knob=s.cutoff;}
        }
        s.p.resonance=safeClamp(v[RES],0.f,1.f)*127;
        s.p.drive=fastRoundPos(safeClamp(v[DRIVE],0.f,1.f)*127);
        s.p.shape=fastRoundPos(safeClamp(v[SHAPE],0.f,1.f)*127);
        s.p.detail=fastRoundPos(safeClamp(v[DETAIL],0.f,1.f)*127);
        s.mix=safeClamp(v[MIX],0.f,1.f); s.held=gate;
        return s;
    }
    int voiceCount(){
        int n=1;
        for(auto& input:inputs)n=std::max(n,input.getChannels());
        return std::min(n,16);
    }
    void resetGate(int ch){
        gates[ch].reset();
        gates[ch].process(0.f);
        gating[ch]=false;
        envelope[ch]=0;
    }
    // Normalled HIGH opens the filter but is never a physical pluck edge.
    bool updateGate(int ch,bool patched,bool pitched){
        float volts=patched?finiteOrZero(inputs[GATE].getPolyVoltage(ch)):0.f;
        const bool rising=gates[ch].process(volts);
        const bool enabled=pitched&&patched;
        const bool high=gates[ch].isHigh();
        float& env=envelope[ch];
        if(!enabled||!gating[ch])env=0.f;
        if(enabled)env+=((high?1.f:0.f)-env)*(high?attackCoeff:releaseCoeff);
        gating[ch]=enabled;
        return rising;
    }
    void resetVoice(int ch) {
        for (auto* bank : {channels, alternate}) {
            bank[2*ch].reset();
            bank[2*ch+1].reset();
        }
        tails[ch] = {};
        resetGate(ch);
        cutCache[ch] = {};
        view[ch].tail = 0;
    }
    void process(const ProcessArgs& args) override {
        bypassedLast=false;
        int n=voiceCount();
        bool rightConnected=inputs[RIGHT].isConnected();
        if(rightConnected&&!stereoConnected){
            for(int i=0;i<active;i++){channels[2*i+1].reset();alternate[2*i+1].reset();}
        }
        stereoConnected=rightConnected;
        for(int i=active;i<n;i++)resetVoice(i);
        int monitor=selected.load(std::memory_order_relaxed);
        if(monitor>=n||(n==1&&monitor==0)){selected.store(-1,std::memory_order_relaxed);monitor=-1;}
        unsigned mask=hidden.load(std::memory_order_relaxed);
        if(monitor<0)monitor=n>1?sumTag(n,mask):0;
        Sample tap{0,0,monitor};
        bool leftTap=inputs[LEFT].isConnected();
        active=n;
        outputs[0].setChannels(n);outputs[1].setChannels(n);
        bool pitched=inputs[NOTE].isConnected(),patched=inputs[GATE].isConnected();
        float baseVal[COUNT], depthVal[COUNT];
        bool cvConn[COUNT];
        for(int i=0;i<COUNT;i++){
            baseVal[i]=params[i].getValue();
            depthVal[i]=params[COUNT+i].getValue()*.1f*(i==TYPE?float(ModeCount-1):1.f);
            cvConn[i]=inputs[i].isConnected();
        }
        const auto cv = controlFrame();
        const bool updating = installing.load(std::memory_order_acquire);
        const int playing = updating ? -1 : advanceList(cv);
        const auto& audition=preview.read();
        const int slot=audition.active?-1:playing;
        const auto step=audition.active?audition.step:(updating?lastStep:(lastStep=readStep(slot)));
        if(audition.active){
            for(int i=0;i<4;i++){
                baseVal[browserParam(i)]=audition.main[i];
                depthVal[browserParam(i)]=audition.main[i+4]*.1f;
            }
        }
        if(slot>=0||audition.active){baseVal[TYPE]=float(step.mode);cvConn[TYPE]=false;}
        float aux[4];
        for(int i=0;i<4;i++)aux[i]=modulatedAux(step,i,cv);
        baseVal[SHAPE]=aux[0];baseVal[DETAIL]=aux[1];
        const Channel* fractalSource=nullptr;
        Setting fractalSettings;
        const int tailSamples=int(.06f*args.sampleRate);
        if(++divider==32)divider=0;
        for(int ch=0;ch<n;ch++){
            float v[COUNT];
            float noteV=pitched?finiteOrZero(inputs[NOTE].getPolyVoltage(ch)):0.f;
            for(int i=0;i<COUNT;i++){
                float val=baseVal[i];
                if(cvConn[i])val+=finiteOrZero(inputs[i].getPolyVoltage(ch))*depthVal[i];
                if(i==CUT&&pitched){
                    constexpr float base=.38614347f; // log2(C4 / 18 Hz) / 10
                    val+=base-defaults[CUT]+.1f*noteV;
                }
                v[i]=safeClamp(val,0.f,i==TYPE?float(ModeCount-1):1.f);
            }
            const bool rising=updateGate(ch,patched,pitched);
            bool gate=!patched||gates[ch].isHigh();
            auto s=setting(v,gate,tuning,&cutCache[ch]);
            s.patched=patched;s.c=aux[2];s.d=aux[3];
            auto& tail=tails[ch];
            bool previous=tail.second;
            int kind=step.kind?step.kind:(slot<0?Hard:fallback.load());
            tail.change(s,slot,kind,step.kind?step.ms:(kind==Spillover?2000:250),args.sampleRate);
            auto* current=tail.second?alternate:channels;
            auto* outgoing=tail.second?channels:alternate;
            if(previous!=tail.second){current[2*ch].mode=-1;current[2*ch+1].mode=-1;}
            float l=finiteOrZero(inputs[LEFT].getPolyVoltage(ch));
            float r=rightConnected?finiteOrZero(inputs[RIGHT].getNormalPolyVoltage(l,ch)):l;
            float dryL=l,dryR=r;
            // Gate the excitation, leaving the resonator free to ring on release.
            const bool useEnvelope=gating[ch]&&!IsGateFilter(s.p.mode)&&s.p.mode!=Freeze;
            const float gain=useEnvelope?envelope[ch]:1.f;
            l*=gain;r*=gain;
            double mix=s.mix;
            s.mix=1;
            // Reuse the last matching bank within this sample, including stereo.
            if(s.p.mode==Fractal&&(!fractalSource||s.cutoff!=fractalSettings.cutoff||
               s.p.resonance!=fractalSettings.p.resonance||s.p.shape!=fractalSettings.p.shape||
               s.p.detail!=fractalSettings.p.detail)){
                fractalSource=&current[2*ch];
                fractalSettings=s;
            }
            // Each bank owns its stereo layout. A mono bank must advance only once,
            // even while its partner renders a separate right channel.
            const bool stereo = rightConnected || s.p.mode == StereoOrbit;
            const bool oldStereo = rightConnected || tail.old.p.mode == StereoOrbit;
            double monoWet = 0, monoOld = 0;
            auto render=[&](int side,float dry,float excitation){
                auto& channel=current[2*ch+side];
                const Channel* shared=nullptr;
                if(s.p.mode==Fractal&&fractalSource!=&channel)shared=fractalSource;
                if(s.p.mode==kClassicDiode&&side)shared=&current[2*ch];
                s.right=side!=0;
                const double t=tail.left?std::min(1.,double(tail.total-tail.left)/tail.ramp):1.;
                if (!side || stereo)
                    monoWet = 5 * channel.process(excitation*.2, s, rising, shared);
                double wet = monoWet * t;
                if(tail.left){
                    auto old=tail.old;old.mix=1;old.right=side!=0;
                    // Freeze sustains the captured spectrum until the outgoing fade ends.
                    if(tail.spill && old.p.mode != Freeze){old.held=false;old.patched=true;}
                    if (!side || oldStereo)
                        monoOld = 5 * outgoing[2*ch+side].process(tail.spill?0.:excitation*.2,old,false);
                    wet+=monoOld*(tail.spill?std::min(1.,double(tail.left)/tail.ramp):1.-t);
                }
                const double out=dry+mix*(wet-dry);
                return std::isfinite(out)?float(std::clamp(out,-12.,12.)):0.f;
            };
            float a=render(0,dryL,l);
            float b=(stereo || (tail.left && oldStereo))?render(1,dryR,r):a;
            if(!rightConnected&&s.p.mode!=StereoOrbit&&current[2*ch+1].mode==StereoOrbit)
                current[2*ch+1].mode=-1;
            if(tail.left)--tail.left;
            bool visible;
            {
                auto& snapshot=view[ch];
                bool gated=patched&&(IsGateFilter(s.p.mode)||(pitched&&s.p.mode!=Freeze));
                if(gated&&!gate&&std::max(std::abs(a),std::abs(b))>.002f)
                    snapshot.tail=tailSamples;
                else if(snapshot.tail>0)--snapshot.tail;
                visible=!gated||gate||snapshot.tail>0;
                if(!divider)snapshot.publish(v,gate,visible,patched,gain);
            }
            outputs[0].setVoltage(a,ch);outputs[1].setVoltage(b,ch);
            if(ch==monitor||(monitor<0&&visible&&!(mask&(1u<<ch)))){
                tap.dry+=leftTap?dryL:dryR;
                tap.wet+=leftTap?a:b;
            }
        }
        scope.push(tap);
        if(!divider)voices.store(n,std::memory_order_release);
    }
    void processBypass(const ProcessArgs&) override {
        const int n=voiceCount();
        const bool patched=inputs[GATE].isConnected(),pitched=inputs[NOTE].isConnected();
        if(!bypassedLast)scope.clear();
        bypassedLast=true;
        outputs[0].setChannels(n);outputs[1].setChannels(n);
        // Observe the active step without advancing the sequencer in bypass.
        const float baseShape = modulatedAux(readStep(selectedStep()), 0, controlFrame());
        for(int ch=0;ch<n;ch++){
            if(ch>=active)resetVoice(ch);
            updateGate(ch,patched,pitched);
            // A release during bypass must discard a held spectrum, even if the
            // gate rises again before processing resumes.
            auto* current=tails[ch].second?alternate:channels;
            if(current[2*ch].mode==Freeze){
                float shape=baseShape;
                if(inputs[SHAPE].isConnected())
                    shape+=finiteOrZero(inputs[SHAPE].getPolyVoltage(ch))*params[COUNT+SHAPE].getValue()*.1f;
                const bool hold=freezeHeld(patched,gates[ch].isHigh(),fastRoundPos(safeClamp(shape,0.f,1.f)*127));
                if(!hold){
                    current[2*ch].exotic.spectral->release();
                    current[2*ch+1].exotic.spectral->release();
                }
            }
            float l=finiteOrZero(inputs[LEFT].getPolyVoltage(ch));
            outputs[0].setVoltage(l,ch);
            outputs[1].setVoltage(finiteOrZero(inputs[RIGHT].getNormalPolyVoltage(l,ch)),ch);
        }
        active=n;
        if(!inputs[RIGHT].isConnected())stereoConnected=false;
    }
};
std::string ExtraQuantity::getLabel() {
    auto title=extra(std::lround(static_cast<FilterRite*>(module)->shown(TYPE)),paramId);
    return title.empty()?name+" (inactive)":title;
}
static Model* filterRiteModel=nullptr;
void ControlModule::process(const ProcessArgs&){
    if(!rightExpander.module||rightExpander.module->model!=filterRiteModel)return;
    auto* host=static_cast<FilterRite*>(rightExpander.module);
    auto& msg=*static_cast<CvFrame*>(host->leftExpander.producerMessage);
    msg.addressed=inputs[0].isConnected();msg.address=finiteOrZero(inputs[0].getVoltage());
    msg.step=finiteOrZero(inputs[1].getVoltage());msg.rst=finiteOrZero(inputs[2].getVoltage());
    for(int i=0;i<4;i++){msg.connected[i]=inputs[3+i].isConnected();msg.cv[i]=finiteOrZero(inputs[3+i].getVoltage());}
    host->leftExpander.messageFlipRequested=true;
}
#include "panel.hpp"
}
void registerFilterRite(Plugin* p) {
    filterRiteModel=createModel<FilterRite,FilterWidget>("FilterRite");p->addModel(filterRiteModel);
    controlModel=createModel<ControlModule,ControlWidget>("FilterRiteCV");p->addModel(controlModel);
}
