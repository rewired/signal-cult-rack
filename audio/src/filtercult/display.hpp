struct Display:widget::TransparentWidget {
    FilterCult* m=nullptr;
    static constexpr int N=4096, W=290;
    static constexpr float curveHeight=116.f;
    dsp::RealFFT fft{N};
    alignas(16) float in[N]{}, out[2*N]{};
    Sample history[N]{};
    unsigned generation=0;
    FilterCult::Snapshot live[16]{};
    float traces[18][W+1]{};
    struct CurveState {
        std::array<float,COUNT> values{};
        bool gate=false,patched=false,valid=false,visible=false;
        float gain=1.f;
    } previous[16];
    int channels=1,visibleCount=1,front=0,hoverDot=-1;
    int probeCursor=0;
    bool summed=false;
    int source=0;
    unsigned hidden=0;
    float rate=0;
    double last=-1;
    Channel probe;
    Tuning tuning;
    int binStart[W+1]{}, binEnd[W+1]{};
    float binFrac[W+1]{};

    static const std::array<float,N>& hannWindow() {
        static const auto w = [] {
            std::array<float,N> a{};
            for(int i=0;i<N;i++) a[i]=.5f-.5f*cosf(float(2*M_PI*i)/N);
            return a;
        }();
        return w;
    }

    void rebuildBins() {
        float bin=20.f*N/rate;
        for(int x=0;x<=W;x++){
            float next=std::min(float(N/2-2),20.f*N/rate*powf(1000.f,float(x+1)/W));
            int k=int(bin);
            binStart[x]=k;
            binFrac[x]=bin-k;
            binEnd[x]=int(std::ceil(next));
            bin=next;
        }
    }

    void transform(int t) {
        fft.rfft(in,out);
        auto magSq=[&](int i){float r=out[2*i],im=out[2*i+1];return r*r+im*im;};
        const float scale=t>=2?10.f:4.f/(5*N);
        const float offset=t>=2?48.f:72.f;
        const float mult=104.f/(t>=2?60.f:78.f);
        for(int x=0;x<=W;x++){
            int k=binStart[x];
            float amp=k?std::lerp(std::sqrt(magSq(k)),std::sqrt(magSq(k+1)),binFrac[x]):std::sqrt(magSq(1));
            float maxSq=amp*amp;
            for(int j=k+1;j<binEnd[x];j++)maxSq=std::max(maxSq,magSq(j));
            float db=10.f*log10f(std::max(1e-12f,maxSq*(scale*scale)));
            float h=std::clamp((db+offset)*mult,0.f,104.f);
            traces[t][x]=t>=2?h:std::max(h,traces[t][x]-4.f);
        }
    }
    void update(const float* reference=nullptr) {
        const int focus=m?m->foreground():0;
        const unsigned epoch=m?m->scope.generation.load(std::memory_order_acquire):0;
        int n=m?m->voices.load(std::memory_order_acquire):1;
        unsigned mask=n>1?m->hidden.load():0;
        int next=n>1&&m->selected.load()<0?sumTag(n,mask):focus;
        if(next!=source||n!=channels||generation!=epoch){
            if(generation!=epoch){
                generation=epoch;
                for(auto& cache:previous)cache.valid=false;
                for(auto& state:live)state={};
            }
            source=next;
            channels=n;
            summed=source<0;
            front=focus;
            // Do not blend samples or peak decay across different voices.
            std::fill_n(history,N,Sample{});
            for(int t=0;t<2;t++)std::fill_n(traces[t],W+1,0.f);
            last=-1;
        }
        front=focus;
        if(mask!=hidden){hidden=mask;last=-1;}
        double now=system::getTime();
        if(now-last<1./30)return;
        last=now;
        float sr=APP->engine->getSampleRate();
        if(rate!=sr){
            rate=sr;probe.prepare(sr);
            rebuildBins();
            for(auto& cache:previous)cache.valid=false;
        }
        if(m){
            m->scope.latest(history,source);
            const auto& win=hannWindow();
            for(int t=0;t<2;t++){
                for(int i=0;i<N;i++){
                    auto a=history[i];
                    in[i]=(t?a.wet:a.dry)*win[i];
                }
                transform(t);
            }
        }
        // Read every voice before budgeting the expensive impulse responses.
        // SUM ranges and the current model must all describe this UI frame.
        for(int ch=0;ch<channels;ch++){
            auto& state=live[ch];
            if(m)m->view[ch].snapshot(state);
            else{
                std::copy_n(reference?reference:defaults,COUNT,state.values.begin());
                state.visible=true;
            }
            state.values[TYPE]=roundf(safeClamp(state.values[TYPE],0.f,float(ModeCount-1)));
            previous[ch].visible=false;
        }
        visibleCount=summed?0:1;
        int probeBudget=4;
        if(!summed)updateCurve(front,probeBudget,true);
        for(int step=0;step<channels;step++){
            int ch=(probeCursor+step)%channels;
            if((hidden&(1u<<ch))||(!summed&&ch==front)||!live[ch].visible)continue;
            updateCurve(ch,probeBudget,false);
            if(previous[ch].visible)visibleCount++;
        }
        probeCursor=(probeCursor+4)%channels;
    }
    static bool matches(const FilterCult::Snapshot& state,const CurveState& cache){
        if(!cache.valid||state.gate!=cache.gate||state.patched!=cache.patched||
           std::abs(state.gain-cache.gain)>1e-4f)return false;
        for(int i=0;i<COUNT;i++)
            if(std::abs(state.values[i]-cache.values[i])>1e-4f)return false;
        return true;
    }
    void updateCurve(int ch,int& budget,bool priority){
        auto& cache=previous[ch];
        const auto& state=live[ch];
        for(int j=0;j<channels;j++)
            if(j!=ch&&previous[j].visible&&matches(state,previous[j]))return;
        cache.visible=true;
        if(matches(state,cache))return;
        if(!priority&&cache.valid&&budget<=0)return;
        if(!priority&&budget>0)--budget;
        oxo::s2::simd::ScopedNoDenormals noDenormals;
        cache.valid=true;
        cache.gate=state.gate;
        cache.gain=state.gain;
        cache.patched=state.patched;
        cache.values=state.values;
        auto s=FilterCult::setting(state.values.data(),state.gate,tuning);
        s.patched=state.patched;
        const double mix=s.mix;
        s.mix=1;
        probe.reset();
        if(IsGateFilter(s.p.mode)||s.p.mode==kVowelXY)
            for(int i=0;i<int(rate*.012);i++)probe.process(0,s,false);
        if(s.p.mode==kSampleHold)
            for(int i=0,n=FilterModel::HoldWait(s.cutoff,rate);i<n;i++)probe.process(0,s,false);
        for(int i=0;i<N;i++){
            const double dry=i==0?.1:0;
            const double wet=probe.process(dry*state.gain,s,false);
            in[i]=float(dry+mix*(wet-dry));
        }
        transform(2+ch);
    }
    NVGcolor voiceColor(int ch) const {
        return paletteColor(voiceAccentIndex(m,ch),true);
    }
    void drawVoices(NVGcontext* g,float x,float y,float width,float height) const {
        for(int ch=channels-1;ch>=0;ch--){
            if((!summed&&ch==front)||!previous[ch].visible)continue;
            auto color=voiceColor(ch);
            color.a=summed?std::max(.58f,1.f-.026f*visibleCount):std::max(.32f,.78f-.035f*visibleCount);
            nvgBeginPath(g);
            for(int j=0;j<=W;j++){
                float value=y+height*(1-traces[2+ch][j]/104);
                if(j)nvgLineTo(g,x+width*j/W,value);else nvgMoveTo(g,x,value);
            }
            nvgStrokeWidth(g,summed?(visibleCount>6?1.25f:1.65f):(visibleCount>6?1.f:1.25f));
            nvgStrokeColor(g,color);nvgStroke(g);
        }
    }
    float dotPitch() const {return std::min(19.f,150.f/std::max(1,channels-1));}
    float dotX(int ch) const {return 116+(ch-.5f*(channels-1))*dotPitch();}
    void drawDots(NVGcontext* g) const {
        int selected=m->selected.load();
        for(int ch=0;ch<channels;ch++){
            float x=dotX(ch);
            auto color=voiceColor(ch);
            if(selected==ch){
                auto glow=color;
                glow.a=.16f;circle(g,x,58,9.5f,glow);
                glow.a=.38f;circle(g,x,58,6.6f,glow);
                circle(g,x,58,5.2f,rgb(0xffffff));
                circle(g,x,58,4.3f,color);
                circle(g,x,58,2.1f,rgb(0xffffff,210));
            }else{
                if(ch==hoverDot)circle(g,x,58,5.2f,rgb(0xffffff,180));
                color.a=m->view[ch].visible.load()||(!summed&&ch==front)?.92f:.42f;
                if(hidden&(1u<<ch)){
                    color.a=.8f;
                    circle(g,x,58,4.2f,color);
                    line(g,x-3.1f,61.1f,x+3.1f,54.9f,rgb(0),1.9f);
                }else circle(g,x,58,4.2f,color);
            }
        }
    }
    void drawLayer(const DrawArgs& args,int layer) override {
        if(layer!=1)return;
        auto g=args.vg;
        update();
        const auto& v=live[front].values;
        int mode=std::clamp(int(v[TYPE]),0,ModeCount-1);
        auto col=voiceColor(front),muted=rgb(0x989891),grid=rgb(0x343432);
        const auto response=col, input=rgb(0xbabac0), output=col;
        float hz=18*exp2f(10*v[CUT]);
        bool mixed=false;
        float low=hz,high=hz;
        constexpr int controls[]={RES,DRIVE,MIX};
        constexpr const char* names[]={"RES","DRIVE","MIX"};
        int minPct[3]{},maxPct[3]{};
        if(summed){
            low=1e6f;high=0;
            for(int ch=0;ch<channels;ch++){
                if((hidden&(1u<<ch))||!live[ch].visible)continue;
                const auto& values=live[ch].values;
                float f=18*exp2f(10*values[CUT]);
                for(int i=0;i<3;i++){
                    int pct=std::lround(100*values[controls[i]]);
                    if(high==0)minPct[i]=maxPct[i]=pct;
                    else {
                        minPct[i]=std::min(minPct[i],pct);
                        maxPct[i]=std::max(maxPct[i],pct);
                    }
                }
                if(high==0)mode=int(values[TYPE]);
                mixed|=mode!=int(values[TYPE]);
                low=std::min(low,f);high=std::max(high,f);
            }
            if(!high){
                low=high=hz;
                for(int i=0;i<3;i++)minPct[i]=maxPct[i]=std::lround(100*v[controls[i]]);
            }
        }
        auto name=mixed?"Multiple types":modeName(mode);
        float nameSize=std::min(17.f,350.f/name.size());
        label(g,10,16,name,rgb(0xf4f4f4),nameSize,NVG_ALIGN_LEFT,true);
        bool notes=m&&m->notes.load();
        auto freq=cutoffText(low,notes);
        if(high>low){
            auto shortPitch=[&](float f){
                if(notes){
                    auto text=cutoffText(f,true);
                    return text.substr(0,text.find(" "));
                }
                return f>=1000?string::f("%.2fk",f/1000):string::f("%.0f",f);
            };
            freq=shortPitch(low)+" - "+shortPitch(high);
            if(!notes&&high<1000)freq+=" Hz";
        }
        label(g,300,58,freq,col,high>low?13:17,NVG_ALIGN_RIGHT,true);
        label(g,10,33,mixed?"MULTI":string::f("%02d/%d",mode+1,ModeCount),muted,10,NVG_ALIGN_LEFT,true);
        if(!mixed){
            for(const auto& family:families){
                if(std::find(family.modes.begin(),family.modes.end(),mode)==family.modes.end())continue;
                label(g,51,33,family.title,muted,11,NVG_ALIGN_LEFT,true);
                break;
            }
        }
        if(!summed&&(mode==kVowelXY||mode==kClassicDiode))
            label(g,201,33,string::f("CUT %.0f",127*v[CUT]),muted,10,NVG_ALIGN_RIGHT,true);
        label(g,10,205,"IN",input,10,NVG_ALIGN_LEFT,true);
        label(g,29,205,"OUT",output,10,NVG_ALIGN_LEFT,true);
        if(channels>1){
            label(g,20,58,summed?"SUM":string::f("%d/%d",front+1,channels),col,10,NVG_ALIGN_CENTER,true);
            drawDots(g);
        }else label(g,10,58,"CUTOFF",muted,11,NVG_ALIGN_LEFT,true);
        if(summed){
            // Fixed columns keep the voice targets clear even at 16 channels.
            for(int i=0;i<3;i++){
                float x=160+56*i;
                auto value=minPct[i]==maxPct[i]?string::f("%d%%",minPct[i])
                    :string::f("%d-%d%%",minPct[i],maxPct[i]);
                label(g,x,199,names[i],muted,9,NVG_ALIGN_CENTER,true);
                label(g,x,211,value,col,10,NVG_ALIGN_CENTER,true);
            }
        }else{
            label(g,300,205,string::f("RES %.0f%% DRV %.0f%% MIX %.0f%%",100*v[RES],100*v[DRIVE],100*v[MIX]),col,channels>1?10:11,NVG_ALIGN_RIGHT,true);
        }
        auto xpos=[](float f){return 10+W*log10f(f/20)/3;};
        for(int f:{20,50,100,200,500,1000,2000,5000,10000,20000}){
            float x=xpos(f);
            line(g,x,74,x,190,grid,.6);
            line(g,x,220,x,284,grid,.6);
            label(g,x,295,f<1000?std::to_string(f):std::to_string(f/1000)+"k",muted,10,NVG_ALIGN_CENTER,true);
        }
        for(int i=0;i<=5;i++){
            float y=74+curveHeight*i/5;
            line(g,10,y,300,y,i==1?muted:grid,.6);
            if(i<5)label(g,12,y+6,std::to_string(12-12*i),muted,9,NVG_ALIGN_LEFT,true);
        }
        drawVoices(g,10,74,W,curveHeight);
        if(!summed){
            nvgBeginPath(g);
            for(int x=0;x<=W;x++){
                float y=74+curveHeight*(1-traces[2+front][x]/104);
                if(!x)nvgMoveTo(g,10,y);else nvgLineTo(g,10+x,y);
            }
            nvgStrokeWidth(g,1.9f);nvgStrokeColor(g,response);nvgStroke(g);
            if(mode!=kVowelXY&&mode!=kClassicDiode){
                float x=std::clamp(xpos(hz),10.f,300.f);
                line(g,x,74,x,190,rgb(0xffffff,75),.8f);
                line(g,x,220,x,284,rgb(0xffffff,75),.8f);
                circle(g,x,74+curveHeight,2.4f,response);
            }
        }
        // Keep the 5 V spectrum scale separate from the impulse response.
        // Each bar retains the strongest output bin in its frequency interval.
        constexpr float spectrumHeight=64.f;
        nvgBeginPath(g);
        for(int x=0;x<W;x+=5){
            int end=std::min(x+5,W);
            float peak=*std::max_element(traces[1]+x,traces[1]+(end==W?W+1:end));
            float h=spectrumHeight*peak/104;
            if(h>0)nvgRect(g,10+x,284-h,3.5f,h);
        }
        nvgFillColor(g,output);nvgFill(g);
        nvgBeginPath(g);
        for(int x=0;x<=W;x++){
            float y=284-spectrumHeight*traces[0][x]/104;
            if(!x)nvgMoveTo(g,10,y);else nvgLineTo(g,10+x,y);
        }
        nvgStrokeWidth(g,1.f);nvgStrokeColor(g,input);nvgStroke(g);
    }
};


// Separate Rack click targets prevent rapid clicks on different voices
// from being recognized as a double-click on one voice.
struct VoiceDot:widget::OpaqueWidget {
    Display* display=nullptr;
    int ch=0;
    void step() override {
        visible=display->m&&display->channels>1&&ch<display->channels;
        if(visible){
            box.size={display->dotPitch(),23};
            box.pos=display->box.pos.plus({display->dotX(ch)-box.size.x/2,47});
        }
        OpaqueWidget::step();
    }
    void onEnter(const EnterEvent&) override {display->hoverDot=ch;}
    void onLeave(const LeaveEvent&) override {
        if(display->hoverDot==ch)display->hoverDot=-1;
    }
    void onButton(const ButtonEvent& e) override {
        auto m=display->m;
        if(e.button==GLFW_MOUSE_BUTTON_RIGHT&&(e.mods&GLFW_MOD_CONTROL)){
            if(e.action==GLFW_PRESS)m->toggleVisibility(ch,e.mods&GLFW_MOD_ALT);
            e.consume(this);
        }else if(e.button==GLFW_MOUSE_BUTTON_LEFT){
            if(e.action==GLFW_PRESS){
                m->hidden.fetch_and(~(1u<<ch));
                m->selected=m->selected.load()==ch?-1:ch;
            }
            e.consume(this);
        }
    }
    void onDoubleClick(const DoubleClickEvent& e) override {
        display->m->visualSolo(ch);
        e.consume(this);
    }
};
// Separate target so a preceding click on a voice dot cannot count as
// the first click of the SUM gesture.
struct SumButton:widget::OpaqueWidget {
    FilterCult* m=nullptr;
    bool hover=false;
    SumButton(){box.size={24,20};}
    void step() override {
        visible=m&&m->voices.load()>1&&m->selected.load()<0;
        OpaqueWidget::step();
    }
    void onEnter(const EnterEvent&) override {hover=true;}
    void onLeave(const LeaveEvent&) override {hover=false;}
    void onDoubleClick(const DoubleClickEvent& e) override {
        if(m&&m->voices.load()>1&&m->selected.load()<0){
            m->hidden.store(0);
            e.consume(this);
        }
    }
    void drawLayer(const DrawArgs& args,int layer) override {
        if(layer==1&&hover)line(args.vg,4,16,20,16,accent(m,true),.8f);
    }
};
// Relative XY editing keeps the base controls independent of live CV offsets.
struct CurveDrag:widget::Widget {
    Display* display=nullptr;
    bool dragging=false,hover=false;
    float before[2]{};
    CurveDrag(){box.size={Display::W,Display::curveHeight};}
    void onHover(const HoverEvent& e) override {e.consume(this);}
    void onEnter(const EnterEvent&) override {hover=true;}
    void onLeave(const LeaveEvent&) override {hover=false;}
    void onButton(const ButtonEvent& e) override {
        if(display->m&&e.button==GLFW_MOUSE_BUTTON_LEFT)e.consume(this);
    }
    void onDragStart(const DragStartEvent&) override {
        auto m=display->m;
        if(!m)return;
        dragging=true;
        before[0]=m->getParamQuantity(CUT)->getValue();
        before[1]=m->getParamQuantity(RES)->getValue();
    }
    void onDragMove(const DragMoveEvent& e) override {
        if(!dragging)return;
        Vec d=e.mouseDelta.div(getAbsoluteZoom());
        float speed=(APP->window->getMods()&GLFW_MOD_SHIFT)?.1f:1.f;
        // Match horizontal motion to the plot's three decades and ten cutoff octaves.
        auto move=[&](int id,float amount){
            if(amount==0)return;
            auto q=display->m->getParamQuantity(id);
            q->setValue(std::clamp(q->getValue()+speed*amount,0.f,1.f));
        };
        move(CUT,d.x*std::log2(1000.f)/(10*box.size.x));
        move(RES,-d.y/box.size.y);
    }
    void onDragEnd(const DragEndEvent&) override {
        if(!dragging)return;
        dragging=false;
        auto m=display->m;
        auto edit=new history::ComplexAction;
        edit->name="adjust filter curve";
        for(int i=0;i<2;i++){
            int id=i?RES:CUT;
            float after=m->getParamQuantity(id)->getValue();
            if(after==before[i])continue;
            auto change=new history::ParamChange;
            change->moduleId=m->id;change->paramId=id;
            change->oldValue=before[i];change->newValue=after;
            edit->push(change);
        }
        if(edit->isEmpty())delete edit;
        else APP->history->push(edit);
    }
    void drawLayer(const DrawArgs& args,int layer) override {
        auto m=display->m;
        if(layer!=1||!m||display->summed||(!hover&&!dragging))return;
        float cut=safeClamp(m->shown(CUT),0.f,1.f);
        float hz=18*exp2f(10*cut);
        float x=safeClamp(box.size.x*log10f(hz/20)/3,0.f,box.size.x);
        int xi=std::clamp(int(std::lround(x)),0,Display::W);
        float y=box.size.y-box.size.y/104*display->traces[2+display->front][xi];
        auto col=display->voiceColor(display->front);
        auto g=args.vg;
        circle(g,x,y,dragging?5:4,rgb(0x10100e));
        circle(g,x,y,dragging?3.6f:2.8f,col);
        circle(g,x,y,1.3f,rgb(0xffffff));
    }
};
