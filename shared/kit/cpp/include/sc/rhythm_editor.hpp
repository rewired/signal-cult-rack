#pragma once
#include "rhythm.hpp"
#include "meter.hpp"
#include "ui.hpp"
#include <functional>
#include <cmath>

namespace sc {
struct RhythmEdit {
    Rhythm pattern;
    int beat=0, swing=2;
    bool operator==(const RhythmEdit& b) const {
        return pattern==b.pattern && beat==b.beat && swing==b.swing;
    }
};
struct RhythmPosition {
    Meter meter;
    int length=1, head=-1;
};

// One modal, shared by Studio and the Drift track editor. A draft never touches DSP.
struct RhythmEditor : rack::widget::OpaqueWidget {
    using Vec=rack::math::Vec;
    using Rect=rack::math::Rect;
    using Text=std::string;
    RhythmEdit edit;
    RhythmPosition pos;
    Text title, status;
    bool drift=false, groups=true;
    int hits=3;
    float scale=1;
    Vec origin, hover{-1,-1};
    std::function<bool(RhythmPosition&)> poll;
    std::function<bool(const RhythmEdit&)> commit;
    struct Hit { Rect rect; std::function<void()> run; };
    std::vector<Hit> targets;
    void step() override {
        if(!parent || !poll(pos)) { requestDelete(); return; }
        box.size=parent->box.size;
        scale=std::max(.01f,std::min({1.f,box.size.x/960,box.size.y/620}));
        origin=box.size.minus(Vec(936,596).mult(scale)).mult(.5f);
        auto& r=edit.pattern;
        if(r.follow) r.size=std::clamp(pos.length,1,64);
        hits=std::min(hits,r.size);
        OpaqueWidget::step();
    }
    void enable() { if(!edit.pattern.form) edit.pattern.form=1; }
    void resizeGrid(int size) {
        enable();
        edit.pattern.size=std::clamp(size,1,64);
        edit.pattern.follow=false;
    }
    void apply() {
        if(commit(edit)) requestDelete();
        else status="Cannot apply. Check the source or cancel and reopen.";
    }
    void copyGrid() {
        auto r=edit.pattern;
        if(!r.form) { status="Choose a subdivision before copying."; return; }
        r.follow=false;
        glfwSetClipboardString(APP->window->win,r.code().c_str());
        status="Copied "+std::to_string(r.size)+" steps";
    }
    void pasteGrid() {
        const char* t=glfwGetClipboardString(APP->window->win);
        Rhythm r;
        if(!t || !r.parse(t)) {status="Copy a rhythm first, for example @e:XxXxx"; return;}
        edit.pattern=r;
        status="Pasted "+std::to_string(r.size)+" steps";
    }
    void onHover(const HoverEvent& e) override {
        hover=e.pos.minus(origin).div(scale);
        e.consume(this);
    }
    void onHoverScroll(const HoverScrollEvent& e) override {
        e.consume(this);
    }
    void onButton(const ButtonEvent& e) override {
        e.consume(this);
        if(e.action!=GLFW_PRESS || e.button!=GLFW_MOUSE_BUTTON_LEFT) return;
        auto point=e.pos.minus(origin).div(scale);
        for(auto& h:targets) if(h.rect.contains(point)) {
            status.clear();
            h.run();
            return;
        }
    }
    void onHoverKey(const HoverKeyEvent& e) override {
        e.consume(this);
        if(e.action!=GLFW_PRESS) return;
        if(e.key==GLFW_KEY_ESCAPE) requestDelete();
        else if(e.key==GLFW_KEY_ENTER || e.key==GLFW_KEY_KP_ENTER) apply();
        else if(e.mods&RACK_MOD_CTRL) {
            if(e.key==GLFW_KEY_C) copyGrid();
            if(e.key==GLFW_KEY_V) pasteGrid();
        }
    }
    void draw(const DrawArgs& a) override {
        if(!APP || !APP->window || !APP->window->uiFont) return;
        auto g=a.vg;
        auto p=surfacePalette();
        auto accent=displayAccent(4);
        auto& r=edit.pattern;
        auto rect=[&](float x,float y,float w,float h,NVGcolor c,float round=3) {
            nvgBeginPath(g); nvgRoundedRect(g,x,y,w,h,round); nvgFillColor(g,c); nvgFill(g);
        };
        auto text=[&](float x,float y,Text s,NVGcolor c,float size=13,bool center=false) {
            nvgFontFaceId(g,APP->window->uiFont->handle);
            nvgFontSize(g,size);
            nvgTextAlign(g,(center?NVG_ALIGN_CENTER:NVG_ALIGN_LEFT)|NVG_ALIGN_MIDDLE);
            nvgFillColor(g,c); nvgText(g,x,y,s.c_str(),nullptr);
        };
        auto button=[&](float x,float y,float w,Text label,bool selected,std::function<void()> action) {
            Rect b{{x,y},{w,28}};
            targets.push_back({b,action});
            nvgSave(g); nvgTranslate(g,x,y);
            sc::ui::drawPanelControl(g,b.size,label,{}, {},accent,true,b.contains(hover),false,selected);
            nvgRestore(g);
        };
        targets.clear();
        nvgSave(g);
        rect(0,0,box.size.x,box.size.y,nvgRGBA(0,0,0,174),0);
        nvgTranslate(g,origin.x,origin.y); nvgScale(g,scale,scale);
        rect(0,0,936,596,p.panelTop,9);
        rect(0,0,936,53,p.displayGlass,7);
        text(22,26,"RHYTHM",accent,19);
        nvgSave(g);
        nvgIntersectScissor(g,140,0,372,53);
        text(144,26,title,nvgRGB(235,235,235),15);
        nvgRestore(g);
        text(520,26,pos.meter.name()+"     "+pos.meter.groups(),accent,15);
        text(799,26,pos.head<0?"STOP":"STEP  "+std::to_string(pos.head+1),nvgRGB(235,235,235),14);
        text(22,84,"LENGTH",p.mutedInk);
        button(92,70,34,"-",false,[this]{resizeGrid(edit.pattern.size-1);});
        text(151,84,std::to_string(r.size),p.panelInk,17,true);
        button(176,70,34,"+",false,[this]{resizeGrid(edit.pattern.size+1);});
        button(222,70,126,"Follow Length",r.follow,[this]{edit.pattern.follow=!edit.pattern.follow;});
        button(356,70,118,"Follow Meter",groups,[this]{groups=!groups;});
        button(482,70,110,"Fit to Bar",r.base==6 && r.form,[this]{edit.pattern.base=6;edit.pattern.form=1;});
        for(int i=0;i<6;++i) button(618+i*50,70,46,Rhythm::bases[i],r.base==i && r.form,[this,i]{enable();edit.pattern.base=i;});
        for(int i=0;i<8;++i) button(22+i*112,109,108,i==3?"Double dot":Rhythm::names[i],
            (!i && !r.form) || (r.base!=6 && r.form==i),[this,i]{
                edit.pattern.form=i;
                if(i && edit.pattern.base==6) edit.pattern.base=3;
            });
        rect(16,151,904,237,p.displayGlass);
        auto meter=pos.meter.valid()?pos.meter:Meter{};
        for(int i=0;i<64;++i) {
            float x=22+(i%16)*56,y=159+(i/16)*56;
            bool active=i<r.size;
            double u=r.units(meter.units());
            auto groupIndex=[&](int k){
                int n=int(std::floor(k*u*meter.denominator/32.+1e-8));
                int start=n%meter.count;
                while(start>0 && !(meter.starts&(1u<<start))) --start;
                return n/meter.count*meter.count+start;
            };
            bool start=groups && (!i || groupIndex(i)!=groupIndex(i-1));
            bool bar=start && groupIndex(i)%meter.count==0;
            Rect b{{x,y},{52,51}};
            int value=r.level(i);
            bool strong=active && value==1;
            auto ink=strong?nvgRGB(12,27,25):!active?nvgRGB(108,110,113):nvgRGB(238,238,238);
            rect(x,y,52,51,strong?accent:b.contains(hover)?nvgRGB(66,72,74):
                !active?nvgRGB(25,26,28):value==3?nvgRGB(31,32,34):nvgRGB(49,51,54));
            if(start && active) rect(x,y,bar?4:2,51,bar?nvgRGB(255,201,112):nvgRGB(225,227,230),1);
            text(x+26,y+13,std::to_string(i+1),ink,12,true);
            if(active) text(x+26,y+33,Text(1,"xXo-"[value]),ink,19,true);
            if(i==pos.head) rect(x,y+47,52,5,nvgRGB(255,193,83),1);
            targets.push_back({b,[this,i]{
                enable();
                if(i>=edit.pattern.size) resizeGrid(i+1);
                else edit.pattern.toggle(i);
            }});
        }
        text(22,404,"x   Normal      X   Accent      o   Soft      -   Rest",p.panelInk);
        text(478,404,groups?"Gold   Bar / playhead        White   Group start":"Gold   Playhead",p.mutedInk);
        button(22,427,96,"Rotate left",false,[this]{enable();edit.pattern.rotate(-1);});
        button(124,427,98,"Rotate right",false,[this]{enable();edit.pattern.rotate(1);});
        button(228,427,93,"Duplicate",false,[this]{enable();edit.pattern.duplicate();});
        button(327,427,70,"Clear",false,[this]{edit.pattern.cells=edit.pattern.upper=0;});
        button(403,427,66,"Copy",false,[this]{copyGrid();});
        button(475,427,66,"Paste",false,[this]{pasteGrid();});
        text(571,441,"HITS",p.mutedInk);
        button(623,427,32,"-",false,[this]{hits=std::max(0,hits-1);});
        text(678,441,std::to_string(hits),p.panelInk,15,true);
        button(701,427,32,"+",false,[this]{hits=std::min(edit.pattern.size,hits+1);});
        button(741,427,173,"Euclidean Fill",false,[this]{enable();edit.pattern.fill(hits);});
        rect(18,470,900,1,p.divider);
        text(22,499,"BEAT",p.mutedInk);
        for(int i=0;i<4;++i) button(87+i*60,485,54,Rhythm::beats[i],edit.beat==i,[this,i]{edit.beat=i;});
        text(372,499,"SWING GRID",p.mutedInk);
        for(int i=drift?0:1;i<4;++i) {
            int v=i==3?4:i;
            button(476+i*62,485,56,i==0?"Step":i==1?"z":i==2?"s":"e",edit.swing==v,[this,v]{edit.swing=v;});
        }
        text(757,499,"Module-wide",p.mutedInk);
        rect(18,529,900,1,p.divider);
        text(22,562,status.empty()?(!r.form?"Off   /   Original timing":r.code()):status,p.panelInk,13);
        button(650,548,104,"Cancel",false,[this]{requestDelete();});
        button(762,548,152,"Apply rhythm",true,[this]{apply();});
        nvgRestore(g);
    }
};
inline void rhythmEditor(std::string title,RhythmEdit edit,bool drift,
                         std::function<bool(RhythmPosition&)> poll,std::function<bool(const RhythmEdit&)> commit) {
    if(auto* existing=APP->scene->getFirstDescendantOfType<RhythmEditor>())
        existing->requestDelete();
    auto w=new RhythmEditor;
    w->title=title; w->edit=edit; w->drift=drift; w->poll=poll; w->commit=commit;
    APP->scene->addChild(w);
}
}
