using signalcult::rgb;
using signalcult::ink;
using signalcult::circle;
int accentIndex(FilterCult* m){
    return m?std::clamp(int(m->params[COLOR].getValue()),0,5):0;
}
int voiceAccentIndex(FilterCult* m,int ch){
    if(!ch)return accentIndex(m);
    // Order the other five accents by contrast with the selected base.
    static constexpr int order[6][5]={
        {4,1,5,3,2},{3,5,4,0,2},{5,1,3,0,4},
        {1,4,0,5,2},{0,1,5,3,2},{2,1,4,0,3}
    };
    return order[accentIndex(m)][(ch-1)%5];
}
using signalcult::paletteColor;
NVGcolor accent(FilterCult* m,bool glass=false){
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
constexpr float sweep=2.55f;
float angle(float v){return (v*2-1)*sweep;}
#include "browser.hpp"
struct Dial:sc::ui::BaseCenterKnob {
    void onAction(const ActionEvent&) override {
        if(paramId==TYPE)openBrowser(static_cast<FilterCult*>(module));
    }
    Dial(){minAngle=-sweep;maxAngle=sweep;}
};
struct Ring:sc::ui::InfluenceRingKnob {
    // Hit-test the rendered sectors, including radially staggered points.
    struct Target {Vec center; float radius; int sector,parts,ch;};
    std::array<Target,16> targets{};
    int targetCount=0,lastHit=-1,doubleHit=-1;
    void onButton(const ButtonEvent& e) override {
        auto m=static_cast<FilterCult*>(module);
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
        auto m=static_cast<FilterCult*>(module);
        if(m&&m->voices.load()>1&&doubleHit>=0){
            m->visualSolo(doubleHit);
            e.consume(this);
        }else InfluenceRingKnob::onDoubleClick(e);
    }
    void draw(const DrawArgs& args) override {
        auto m=static_cast<FilterCult*>(module);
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


constexpr float cvX=23.f;
constexpr float rowY(int i){return 65.f+37.f*i;}
constexpr float inputX(int side){return 42.f+70.f*side;}
constexpr float outputX(int side){return 338.f+70.f*side;}
constexpr float patchY=338.f;
struct Print:widget::TransparentWidget {
    FilterCult* m=nullptr;
    void draw(const DrawArgs& args) override {
        auto g=args.vg;
        label(g,190,319,"NOTE",ink(),10);
        label(g,260,319,"GATE",ink(),10);
        for(int j=0;j<2;j++){
            label(g,inputX(j),319,j?"IN R":"IN L",ink(),10);
            label(g,outputX(j),319,j?"OUT R":"OUT L",settings::preferDarkPanels?rgb(0x252525):rgb(0xefefed),10);
        }
        int mode=m?std::lround(m->shown(TYPE)):7;
        for(int i=0;i<COUNT;i++){
            const char* names[]={"TYPE","CUTOFF","RES","DRIVE","SHAPE","DETAIL","MIX"};
            bool aux=i==SHAPE||i==DETAIL;
            auto sub=aux?extra(mode,i):i==CUT?"1 V/OCT":"";
            auto c=ink();
            if(aux&&sub.empty())c.a=.5;
            if(sub=="Pre / Post Filter")sub="Pre/Post";
            if(sub=="LP / Notch / HP")sub="LP/N/HP";
            label(g,64,rowY(i)-(sub.empty()?0:6),names[i],c,10);
            if(!sub.empty())label(g,64,rowY(i)+7,sub,c,sub.size()>8?8:9);
        }
    }
};
struct FilterWidget:ModuleWidget {
    FilterWidget(FilterCult* m){
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/FilterCult.svg"),asset::plugin(pluginInstance,"res/FilterCult-dark.svg")));
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addPanelBrand(*this, pluginInstance, "filter cult", 20.f, 127.f, true, "SIGNAL CULT AUDIO");
        auto print=new Print;print->m=m;print->box.size=box.size;addChild(print);
        for(int dir : {-1,0,1}){
            auto* button=new sc::ui::PanelActionButton;
            button->box.pos={382.f+28*dir,9.f};
            button->text=dir<0?"Previous filter":dir>0?"Next filter":"Browse filter types";
            button->icon=sc::ui::PanelIcon(pluginInstance,
                dir<0?"chevron_left":dir>0?"chevron_right":"search");
            button->activate=[m,dir]{
                if(!m)return;
                if(!dir){openBrowser(m);return;}
                int current=std::lround(m->params[TYPE].getValue());
                selectFilter(m,(current+dir+ModeCount)%ModeCount);
            };
            addChild(button);
        }
        auto display=new Display;display->m=m;display->box.pos={134,2};display->box.size={310,304};addChild(display);
        for(int ch=0;ch<16;ch++){
            auto dot=new VoiceDot;dot->display=display;dot->ch=ch;addChild(dot);
        }
        auto sum=createWidgetCentered<SumButton>({154,60});sum->m=m;addChild(sum);
        auto curve=createWidget<CurveDrag>({144,76});curve->display=display;addChild(curve);
        auto units=createWidget<UnitsButton>({330,49});units->m=m;addChild(units);
        for(int i=0;i<COUNT;i++){
            float x=cvX, y=rowY(i);
            constexpr sc::ui::CvKnobGeometry geometry{36,15,11,3,3,2,5,
                                                      -sweep-sc::kFullRotation/4,2*sweep,11.f};
            auto pair=sc::ui::addCvKnobPair<Ring,Dial>(*this,{x+84,y},m,i,COUNT+i,{},{},geometry);
            if(i==TYPE){pair.center->snap=true;pair.center->smooth=false;}
            addInput(createInputCentered<sc::ui::InputPort>({x,y},m,i));
        }
        addInput(createInputCentered<sc::ui::InputPort>({190,patchY},m,NOTE));
        addInput(createInputCentered<sc::ui::InputPort>({260,patchY},m,GATE));
        for(int i=0;i<2;i++){
            addInput(createInputCentered<sc::ui::InputPort>({inputX(i),patchY},m,LEFT+i));
            addOutput(createOutputCentered<sc::ui::OutputPort>({outputX(i),patchY},m,i));
        }
    }
    void appendContextMenu(Menu* menu) override {
        auto m=static_cast<FilterCult*>(module);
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
                    auto* mod=dynamic_cast<FilterCult*>(APP->engine->getModule(modId));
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
