using signalcult::rgb;
using signalcult::ink;
using signalcult::circle;
int accentIndex(FilterRite* m){
    return m?std::clamp(int(m->params[COLOR].getValue()),0,5):0;
}
int voiceAccentIndex(FilterRite* m,int ch){
    if(!ch)return accentIndex(m);
    // Order the other five accents by contrast with the selected base.
    static constexpr int order[6][5]={
        {4,1,5,3,2},{3,5,4,0,2},{5,1,3,0,4},
        {1,4,0,5,2},{0,1,5,3,2},{2,1,4,0,3}
    };
    return order[accentIndex(m)][(ch-1)%5];
}
using signalcult::paletteColor;
NVGcolor accent(FilterRite* m,bool glass=false){
    return paletteColor(accentIndex(m),glass);
}
void line(NVGcontext* g,float x,float y,float u,float v,NVGcolor c,float w=1){
    nvgBeginPath(g);nvgMoveTo(g,x,y);nvgLineTo(g,u,v);nvgStrokeColor(g,c);nvgStrokeWidth(g,w);nvgStroke(g);
}
void label(NVGcontext* g,float x,float y,std::string_view s,NVGcolor c,float sz=10,int align=NVG_ALIGN_CENTER,bool mono=false){
    static const std::string monoPath=asset::system("res/fonts/ShareTechMono-Regular.ttf");
    auto f=mono?APP->window->loadFont(monoPath):APP->window->uiFont;
    if(!f)return;
    nvgFontFaceId(g,f->handle);nvgFontSize(g,sz);nvgTextAlign(g,align|NVG_ALIGN_MIDDLE);
    nvgFillColor(g,c);nvgText(g,x,y,s.data(),s.data()+s.size());
}
constexpr float sweep=2.35619449f;
float angle(float v){return (v*2-1)*sweep;}
#include "browser.hpp"
struct Dial:sc::ui::BaseCenterKnob {
    void onAction(const ActionEvent&) override {
        if(paramId==TYPE)openBrowser(static_cast<FilterRite*>(module));
    }
    Dial(){minAngle=-sweep;maxAngle=sweep;}
};
struct Ring:sc::ui::InfluenceRingKnob {
    // Hit-test the rendered sectors, including radially staggered points.
    struct Target {Vec center; float radius; int sector,parts,ch;};
    std::array<Target,16> targets{};
    int targetCount=0,lastHit=-1,doubleHit=-1;
    void onButton(const ButtonEvent& e) override {
        auto m=static_cast<FilterRite*>(module);
        if(m&&m->voices.load()>1&&e.action==GLFW_PRESS){
            int hit=-1;
            float best=100;
            for(int j=0;j<targetCount;j++){
                auto& t=targets[j];
                auto delta=e.pos.minus(t.center);
                float distance=delta.norm();
                if(distance>t.radius+1.5f||distance>=best)continue;
                double turn=(std::atan2(delta.y,delta.x)+M_PI_2)/(2*M_PI);
                int sector=int((turn-std::floor(turn))*t.parts);
                if(sector!=t.sector)continue;
                hit=t.ch;best=distance;
            }
            if(e.button==GLFW_MOUSE_BUTTON_LEFT){
                doubleHit=hit==lastHit?hit:-1;
                lastHit=hit;
            }
            if(hit>=0&&e.button==GLFW_MOUSE_BUTTON_RIGHT&&(e.mods&GLFW_MOD_CONTROL)){
                m->toggleVisibility(hit,e.mods&GLFW_MOD_ALT);
                e.consume(this);return;
            }
        }
        Knob::onButton(e);
    }
    void onDoubleClick(const DoubleClickEvent& e) override {
        auto m=static_cast<FilterRite*>(module);
        if(m&&m->voices.load()>1&&doubleHit>=0){
            m->visualSolo(doubleHit);
            e.consume(this);
        }else InfluenceRingKnob::onDoubleClick(e);
    }
    void draw(const DrawArgs& args) override {
        auto m=static_cast<FilterRite*>(module);
        int i=paramId-COUNT;
        auto g=args.vg;
        targetCount=0;
        bool cv=m&&m->inputs[i].isConnected();
        bool pitch=m&&i==CUT&&m->inputs[NOTE].isConnected();
        auto col=accent(m);
        const float span=i==TYPE?ModeCount-1:1;
        const float depth=cv?m->params[paramId].getValue():0.f;
        sc::ui::CvKnobVisualState state;
        state.baseNorm=(m?m->params[i].getValue():defaults[i])/span;
        state.cvConnected=cv;
        state.spanLow=std::max(0.f,state.baseNorm-std::abs(depth));
        state.spanHigh=std::min(1.f,state.baseNorm+std::abs(depth));
        state.hideLiveDot=true; // Draw selectable voice sectors above the base mark.
        sc::ui::drawCvKnob(g,geom,state,settings::preferDarkPanels,sc::kAccentColors[accentIndex(m)]);
        if(!cv&&!pitch)return;
        if(cv)label(g,geom.size*.5f,geom.size*.5f+geom.ringRadius-1,depth<0?"-":"+",col,8);
        int count=m->voices.load(std::memory_order_acquire);
        int selected=m->selected.load();
        bool sum=count>1&&selected<0;
        unsigned hidden=count>1?m->hidden.load():0;
        struct Point {float pos; int channel;};
        std::array<Point,16> dots;
        int n=0;
        for(int ch=0;ch<count;ch++){
            if(hidden&(1u<<ch))continue;
            if(sum?!m->view[ch].visible.load(std::memory_order_acquire):ch!=std::max(0,selected))continue;
            float v=m->view[ch].values[i].load(std::memory_order_relaxed);
            dots[n++]={angle((i==TYPE?roundf(v):v)/span),ch};
        }
        std::sort(dots.begin(),dots.begin()+n,[](const Point& a,const Point& b){
            return a.pos==b.pos?a.channel<b.channel:a.pos<b.pos;
        });
        // Keep equal values at the same angle. Stagger close neighbours radially.
        float previous=-10,offset=0;
        for(int first=0;first<n;){
            int end=first+1;
            float a=dots[first].pos;
            while(end<n&&dots[end].pos-a<.001f)++end;
            bool closePrev=a-previous<.27f;
            bool closeNext=end<n&&dots[end].pos-a<.27f;
            offset=closePrev?-offset:(closeNext?-1.3f:0.f);
            previous=a;
            const float center=geom.size*.5f, r=geom.ringRadius+offset;
            float x=center+r*sin(a),y=center-r*cos(a);
            float radius=closePrev||closeNext?1.65f:(end-first>1?2.7f:2.f);
            for(int j=first;j<end;j++)
                targets[targetCount++]={{x,y},radius,j-first,end-first,dots[j].channel};
            auto color=[&](int j){return paletteColor(voiceAccentIndex(m,dots[j].channel),true);};
            auto glow=color(first);
            glow.a=settings::preferDarkPanels?.23f:.13f;
            circle(g,x,y,radius+2.3f,glow);
            circle(g,x,y,radius+.55f,rgb(0x141414));
            if(end==first+1){
                circle(g,x,y,radius,color(first));
            }else{
                float step=2*M_PI/(end-first);
                for(int j=first;j<end;j++){
                    float start=-M_PI_2+(j-first)*step;
                    nvgBeginPath(g);nvgMoveTo(g,x,y);
                    nvgArc(g,x,y,radius,start,start+step,NVG_CW);
                    nvgClosePath(g);nvgFillColor(g,color(j));nvgFill(g);
                }
            }
            first=end;
        }
    }
};


constexpr int mainIds[]={CUT,RES,DRIVE,MIX};
constexpr float mainX[]={91,91,48,134},mainY[]={101,178,241,241};
constexpr int mainSize[]={78,54,42,42};
constexpr int inputIds[]={NOTE,GATE,CUT,RES,LEFT,RIGHT,DRIVE,MIX};
constexpr float inputX[]={26,68,114,156};
constexpr const char* portText[]={"NOTE","GATE","CUT","RES","IN L","IN R","DRV","MIX"};
struct Print:widget::TransparentWidget {
    FilterRite* m=nullptr;
    void draw(const DrawArgs& args) override {
        auto g=args.vg;
        for(int j=0;j<8;j++)label(g,inputX[j%4],276+42*(j/4),portText[j],ink(),10);
        for(int j=0;j<2;j++)label(g,380+42*j,318,j?"OUT R":"OUT L",settings::preferDarkPanels?rgb(0x252525):rgb(0xefefed),10);
        for(int i=0;i<4;i++)label(g,mainX[i],mainY[i]-mainSize[i]*.5f-8,titles[mainIds[i]],ink(),11);
        bool on=m&&m->running;
        label(g,266,16,on?m->listName.substr(0,22):"ALL MODELS",ink(),11);
        label(g,266,31,on?string::f("%02d / %02d",m->cursor.load()+1,m->length.load()):"LIST OFF",on?accent(m):ink(),10);

    }
};
FilterRite* adjacent(ControlModule* c){
    return c?sc::findModule<FilterRite>(c->rightExpander.moduleId):nullptr;
}
struct ControlPrint:widget::TransparentWidget {
    ControlModule* control=nullptr;
    void draw(const DrawArgs& args) override {
        auto g=args.vg;auto m=adjacent(control);
        int n=m?m->selectedStep():-1;
        label(g,60,55,!m?"CONNECT RIGHT":n<0?"LIST OFF":string::f("MODEL %02d / %02d",n+1,m->length.load()),ink(),10);
        const char* inputs[]={"CV","STEP","RST"};
        for(int i=0;i<3;i++)label(g,23+37*i,74,inputs[i],ink(),10);
        for(int i=0;i<4;i++){
            int y=158+58*i;
            auto name=m?auxName(m->modelAt(n),i):"";
            label(g,20,y-25,std::string(1,'A'+i),ink(),11);
            label(g,73,y-25,name.empty()?"-":name,ink(),name.size()>12?8:10);
            label(g,54,y,name.empty()?"-":string::f("%.0f%%",100*m->params[auxParam(n,i)].getValue()),ink(),10);
        }
    }
};
struct ControlWidget:ModuleWidget {
    ControlWidget(ControlModule* c){
        setModule(c);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/FilterRiteCV.svg"),asset::plugin(pluginInstance,"res/FilterRiteCV-dark.svg")));
        sc::ui::addPanelScrews(*this,c);
        sc::ui::addPanelBrand(*this,pluginInstance,"filter rite cv",14.f,110.f,true,"SIGNAL CULT AUDIO");
        auto print=new ControlPrint;print->control=c;print->box.size=box.size;addChild(print);
        for(int i=0;i<3;i++)addInput(createInputCentered<sc::ui::InputPort>({23.f+i*37,95},c,i));
        for(int i=0;i<4;i++){
            float y=158+58*i;
            addInput(createInputCentered<sc::ui::InputPort>({20,y},c,3+i));
            auto dial=new sc::ui::DynamicCvKnob;
            dial->geom=sc::ui::encoderGeometry(36);dial->box.size={36,36};dial->box.pos={76,y-18};
            auto mapped=[=](){auto m=adjacent(c);return m&&!auxName(m->modelAt(m->selectedStep()),i).empty();};
            dial->isMappedFn=mapped;
            dial->accentFn=[=]() -> const sc::AccentSpec& {
                auto m=adjacent(c);
                const int idx=m?std::clamp(int(std::lround(m->params[COLOR].getValue())),0,5):4;
                return sc::kAccentColors[idx];
            };
            dial->stateFn=[=](){
                sc::ui::CvKnobVisualState s;s.active=mapped();
                auto m=adjacent(c);if(!m)return s;
                int n=m->selectedStep();
                s.baseNorm=m->params[auxParam(n,i)].getValue();
                float d=m->params[auxParam(n,i,true)].getValue();
                s.spanLow=std::max(0.f,s.baseNorm-std::abs(d));s.spanHigh=std::min(1.f,s.baseNorm+std::abs(d));
                s.cvConnected=m->plugged[i]&&s.active;
                s.liveNorm=std::clamp(s.baseNorm+d*m->auxCv[i]*.1f,0.f,1.f);
                return s;
            };
            dial->tooltipTextFn=[=](){
                auto m=adjacent(c);if(!mapped())return std::string("Unassigned");
                int n=m->selectedStep();
                return auxName(m->modelAt(n),i)+string::f(" %.1f%% / Influence %+.1f%%",100*m->params[auxParam(n,i)].getValue(),100*m->params[auxParam(n,i,true)].getValue());
            };
            struct Drag {int64_t module=-1;int param=0;float before=0;};
            auto drag=std::make_shared<Drag>();
            dial->onDragBeginFn=[=](bool ring){
                if(auto m=adjacent(c)){
                    drag->module=m->id;drag->param=auxParam(m->selectedStep(),i,ring);
                    drag->before=m->params[drag->param].getValue();
                }
            };
            dial->onDragDeltaFn=[=](bool ring,float delta){
                if(auto m=sc::findModule<FilterRite>(drag->module)){
                    auto q=m->getParamQuantity(drag->param);
                    q->setImmediateValue(q->getValue()+delta*(ring?2.f:1.f));
                }
            };
            dial->onDragFinishFn=[=](bool){
                auto m=sc::findModule<FilterRite>(drag->module);if(!m)return;
                const float after=m->params[drag->param].getValue();
                if(after==drag->before)return;
                auto h=new history::ParamChange;h->moduleId=m->id;h->paramId=drag->param;h->name="change filter rite cv parameter";
                h->oldValue=drag->before;h->newValue=after;APP->history->push(h);
            };
            dial->onDoubleClickResetFn=[=](bool ring){
                if(auto m=adjacent(c)){
                    dial->onDragBeginFn(ring);m->getParamQuantity(drag->param)->reset();dial->onDragFinishFn(ring);
                }
            };
            addChild(dial);
        }
    }
};
struct FilterWidget:ModuleWidget {
    FilterWidget(FilterRite* m){
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/FilterRite.svg"),asset::plugin(pluginInstance,"res/FilterRite-dark.svg")));
        sc::ui::addPanelScrews(*this,m);
        sc::ui::addPanelBrand(*this,pluginInstance,"filter rite",20.f,150.f,true,"SIGNAL CULT AUDIO");
        auto print=new Print;print->m=m;print->box.size=box.size;addChild(print);
        for(int i=0;i<3;i++){
            auto b=new sc::ui::PanelActionButton;b->box.pos={206.f+i*48,319};
            b->text=i==0?"Browse models":i==1?"Step editor":"Toggle model list";
            b->icon=sc::ui::PanelIcon(pluginInstance,i==0?"search":i==1?"tune":"library_books");
            b->activate=[=](){if(m){if(i==2)m->running=!m->running;else openBrowser(m,i==1);}};
            addChild(b);
        }
        auto zoom=new widget::ZoomWidget;zoom->box.pos={182,47};zoom->box.size={262,259};zoom->setZoom(262.f/310);addChild(zoom);
        auto display=new Display;display->m=m;display->box.size={310,304};zoom->addChild(display);
        for(int ch=0;ch<16;ch++){auto dot=new VoiceDot;dot->display=display;dot->ch=ch;zoom->addChild(dot);}
        auto sum=createWidgetCentered<SumButton>({20,58});sum->m=m;zoom->addChild(sum);
        auto curve=createWidget<CurveDrag>({10,74});curve->display=display;zoom->addChild(curve);
        auto units=createWidget<UnitsButton>({196,47});units->m=m;zoom->addChild(units);
        for(int j=0;j<4;j++){
            int i=mainIds[j];
            sc::ui::addCvKnobPair<Ring,Dial>(*this,{mainX[j],mainY[j]},m,i,COUNT+i,{},{},sc::ui::encoderGeometry(mainSize[j]));
        }
        for(int j=0;j<8;j++)addInput(createInputCentered<sc::ui::InputPort>({inputX[j%4],296.f+42*(j/4)},m,inputIds[j]));
        for(int i=0;i<2;i++)addOutput(createOutputCentered<sc::ui::OutputPort>({380.f+42*i,338},m,i));
    }
    void appendContextMenu(Menu* menu) override {
        auto m=static_cast<FilterRite*>(module);
        if(!m)return;
        int64_t modId=m->id;
        menu->addChild(new MenuSeparator);
        for(int id:{int(TYPE),COLOR}){
            auto q=static_cast<engine::SwitchQuantity*>(m->getParamQuantity(id));
            menu->addChild(createIndexSubmenuItem(q->name,q->labels,
                [modId,id](){
                    auto* mod=APP->engine->getModule(modId);
                    return mod?size_t(mod->getParamQuantity(id)->getValue()):0;
                },
                [modId,id](size_t i){
                    auto* mod=dynamic_cast<FilterRite*>(APP->engine->getModule(modId));
                    if(!mod)return;
                    if(id==TYPE){selectFilter(mod,int(i));return;}
                    auto* pq=mod->getParamQuantity(id);
                    float before=pq->getValue();
                    if(before==float(i))return;
                    auto* h=new history::ParamChange;
                    h->name="change accent color";
                    h->moduleId=modId;h->paramId=id;
                    h->oldValue=before;h->newValue=float(i);
                    pq->setValue(float(i));
                    APP->history->push(h);
                }));
        }
    }
};
