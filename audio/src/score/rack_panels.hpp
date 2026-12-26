// Shared geometry for Score and its two dedicated Rack neighbors.
struct Screen : widget::TransparentWidget {
    Score* m = nullptr;
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        sc::ui::drawDisplayGlass(vg,0,0,252,156);
        if (!APP->window->uiFont) return;
        auto pal = sc::surfacePalette(true);
        auto a = sc::displayAccent(m ? m->getAccentIndex() : sc::defaultAccentIndex(sc::ProductId::Audio));
        nvgFontFaceId(vg,APP->window->uiFont->handle);
        auto text = [&](float x,float y,const string& v,NVGcolor c,float size=10) {
            nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
            nvgFillColor(vg,c);
            nvgFontSize(vg,size);
            nvgText(vg,x,y,v.c_str(),nullptr);
        };
        static const Edit blank;
        const Edit& edit = m ? m->edit : blank;
        int section = m ? m->section.load() : 0;
        const char* drives[] = {"PLAY","CLOCK","PHASE","FOLLOW"};
        string statusText = std::to_string(edit.tempo)+" BPM   "+(m && m->transport ? drives[m->driven] : "STOP");
        if (m && m->driven == Score::Clocked) {
            float bpm = m->externalTempo.load();
            statusText = !m->transport ? (m->state == 6 ? (m->clockHeld ? "EXT HOLD" : "EXT WAIT") : "EXT STOP") :
                bpm > 0 ? rack::string::f("EXT  %.1f BPM", bpm) : "EXT SYNC";
        }
        nvgSave(vg); nvgIntersectScissor(vg,8,2,132,22);
        text(9,14,edit.title,a,12);
        nvgRestore(vg);
        text(149,14,statusText,a,10);
        auto bar = [&](float x,float y,float w,float h,NVGcolor c) {
            nvgBeginPath(vg); nvgRect(vg,x,y,w,h); nvgFillColor(vg,c); nvgFill(vg);
        };
        bar(9,27,234,1,pal.divider);
        bar(9,128,234,1,pal.divider);
        for (int i = 0; i < 8; ++i) {
            float x = 9+121*(i/4), y = 42+23*(i%4);
            int src = edit.graph.route(polyIndex(i));
            bool offline = i >= 4 && (!m || !m->hasOut);
            text(x,y,string(1,char('A'+i)),offline ? pal.mutedInk : a);
            string label = src < 0 ? (offline ? "Offline" : "--") : edit.ref(src);
            nvgSave(vg); nvgIntersectScissor(vg,x+13,y-9,45,18);
            text(x+14,y,label,offline ? pal.mutedInk : pal.panelInk,10);
            nvgRestore(vg);
            int mask = m ? m->meters[i].load() : 0;
            for (int j = 0; j < voices; ++j)
                bar(x+60+j*3.25f,y-3,2.4f,7,(!offline && (mask & (1<<j))) ? a : pal.divider);
        }
        if (!m) return;
        const char* status[] = {"","Missing source","Keep a take first","Capture overflow",
                                 "Invalid input","Route cycle / limit","Waiting for clock"};
        string warning = m->warning.empty() ? status[m->state.load()] : m->warning;
        if (!warning.empty()) text(9,143,warning.substr(0,40),a);
        else {
            text(9,143,rack::string::f("%02d held   CV 1  %.2f V",m->held.load(),10.f*m->level.load()),pal.panelInk,9);
            text(135,143,section < int(edit.sections.size()) ? edit.sections[section].first.substr(0,14) :
                rack::string::f("KEEP  %d   SAVED  %d",m->events.load(),m->kept.size),a,9);
        }
    }
};
struct DockLight : widget::TransparentWidget {
    const std::atomic<bool>* link = nullptr;
    bool left = false;
    void draw(const DrawArgs& args) override {
        auto vg=args.vg;
        const bool active = link && link->load(std::memory_order_relaxed);
        auto c = active ? sc::displayAccent(sc::productAccent(sc::ProductId::Audio)) : nvgRGB(42,43,44);
        if (active) {
            nvgBeginPath(vg); nvgRect(vg,left?0:10,5,10,2); nvgFillColor(vg,c); nvgFill(vg);
        }
        nvgBeginPath(vg); nvgCircle(vg,10,6,5); nvgFillColor(vg,nvgRGB(14,15,16)); nvgFill(vg);
        nvgBeginPath(vg); nvgCircle(vg,10,6,3.3f); nvgFillColor(vg,c); nvgFill(vg);
    }
};
struct DockDisplay : widget::TransparentWidget {
    engine::Module* owner = nullptr;
    BankMeter* meter = nullptr;
    const std::atomic<bool>* link = nullptr;
    bool input = false, main = false;
    Readout data;
    void step() override {
        if (meter)
            if (auto* next = meter->updates.receive()) data = *next;
        if (!owner || owner->isBypassed() || (link && !link->load())) data = {};
        TransparentWidget::step();
    }
    void draw(const DrawArgs& args) override {
        auto vg=args.vg;
        float w=box.size.x;
        sc::ui::drawDisplayGlass(vg,0,0,w,25);
        if (!APP->window->uiFont) return;
        nvgFontFaceId(vg,APP->window->uiFont->handle);
        auto a=sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        auto pal=sc::surfacePalette(true);
        auto text=[&](float x,float y,const string& s,NVGcolor c,int size=8) {
            nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
            nvgFontSize(vg,size); nvgFillColor(vg,c);
            nvgText(vg,x,y,s.c_str(),nullptr);
        };
        auto bar=[&](float x,float y,float width,float height,bool on) {
            nvgBeginPath(vg); nvgRect(vg,x,y,width,height);
            nvgFillColor(vg,on?a:pal.divider); nvgFill(vg);
        };
        const int offset = main || input ? 0 : 4;
        auto port=dynamic_cast<app::PortWidget*>(APP->event->getHoveredWidget());
        if (owner && port && port->module==owner && port->type==(input?engine::Port::INPUT:engine::Port::OUTPUT)) {
            int id=port->portId;
            int poly=-1,cv=-1,trig=-1,sync=-1;
            if (main) {
                if (id<3) poly=0;
                else if (id==Score::CvOut) cv=0;
                else if (id<Score::PolyB) sync=id-Score::ClockOut;
                else if (id<Score::Cv2) poly=1+(id-Score::PolyB)/3;
                else if (id<Score::Trig1) cv=1+id-Score::Cv2;
                else if (id<Score::RunOut) trig=id-Score::Trig1;
                else sync=4+id-Score::RunOut;
            } else {
                int start=input?6:12;
                if(id<start) poly=id/3;
                else if(id<start+8) cv=id-start;
                else trig=id-start-8;
            }
            string value,route;
            int endpoint=-1;
            if (poly>=0) {
                endpoint=polyIndex(poly+offset);
                value=std::to_string(data.count[poly])+" voices";
                route="poly-in "+std::to_string(poly+2);
            } else if (cv>=0) {
                endpoint=cvIndex(cv+offset);
                value=rack::string::f("%.2f V",data.cv[cv]);
                route="cv-in "+std::to_string(cv+5);
            } else if (trig>=0) {
                endpoint=trigIndex(trig+offset);
                value=data.gate[trig]>0?"Active":"Idle";
                route="gate-in "+std::to_string(trig+1);
            } else if (sync>=0 && sync<8) {
                value=rack::string::f("%.2f V",data.sync[sync]);
                route="Transport";
            }
            auto host=data.host<0?nullptr:sc::findModule<Score>(data.host);
            if (!input && host && endpoint>=0) route=host->edit.ref(host->edit.graph.route(endpoint));
            if (input && host) {
                int op = poly>=0 ? PolyInput : cv>=0 ? Cv : GateInput;
                int address = poly>=0 ? poly+2 : cv>=0 ? cv+5 : trig+1;
                for (int i=0; i<slots; ++i) {
                    const auto& n=host->edit.graph.nodes[i];
                    if (n.op==op && n.arg==address && n.channel==1) {
                        route=host->edit.ids[i+1];
                        break;
                    }
                }
            }
            text(6,7,port->getPortInfo()->name.substr(0,18),a);
            text(w-44,7,value,pal.panelInk);
            text(6,18,host?route.substr(0,24):"No signal",pal.panelInk,9);
            return;
        }
        text(6,7,"POLY",pal.mutedInk,7);
        for (int i=0;i<(input?2:4);++i) {
            float x=input?33+48*i:31+i*(w-60)/3;
            text(x,7,string(1,char(input?'2'+i:'A'+offset+i)),a);
            for (int j=0;j<4;++j) bar(x+8+j*4,4,3,6,j<data.count[i]);
        }
        text(6,18,"CV",pal.mutedInk,7);
        text(w/2,18,input?"GATE":"TRIG",pal.mutedInk,7);
        int n=main?4:8;
        float gap=(w/2-29)/n;
        for(int i=0;i<n;++i) {
            float h=1+.7f*std::abs(data.cv[i]);
            bar(23+i*gap,22-h,gap-1.6f,h,h>1);
            bar(w/2+24+i*gap,16,4,4,data.gate[i]>0);
        }
    }
};
struct BankPanel : sc::ui::PanelBase {
    sc::ui::ThemeFramebuffer* chrome = nullptr;
    void begin(sc::ModuleBase* m,string slug,const char* name) {
        setModule(m);
        initPanel(pluginInstance,"res/"+slug+".svg","res/"+slug+"-dark.svg",m,name,13);
        chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
    }
    void linkLed(float x,const std::atomic<bool>* flag,bool left) {
        auto v = new DockLight;
        v->link=flag; v->left=left; v->box={{x-10,353},{20,12}};
        addChild(v);
    }
    void dock(BankMeter* meter,const std::atomic<bool>* flag,bool input,bool main=false) {
        auto v = new DockDisplay;
        v->box={{main?413.f:6.f,47},{main?180.f:box.size.x-12,25}};
        v->owner=module; v->meter=meter; v->main=main;
        v->input=input; v->link=flag;
        addChild(v);
        if (!main) linkLed(input?box.size.x-10:10,flag,!input);
    }
    void card(float x,float y,float w,float h,bool out=false) {
        using Card=sc::ui::SectionCard;
        chrome->addChild(new Card({x,y},{w,h},out?Card::Kind::Output:Card::Kind::Input));
    }
    void label(float x,float y,string value,bool out=false,float size=7.6f) {
        chrome->addChild(new sc::ui::Caption({x-35,y-5},{70,10},value,size,out));
    }
    void input(float x,float y,int id,string text) {
        if (!text.empty()) label(x,y-16,text,false,7);
        addInput(createInputCentered<sc::ui::InputPort>({x,y},module,id));
    }
    void outputBank(bool main) {
        float x=main?413:6, w=main?180:168;
        card(x,76,w,120,true); card(x,198,w,72,true); card(x,272,w,76,true);
        const char* header[]={"POLY","V/OCT","GATE","VEL","CV","TRIG","SYNC","FORM"};
        const int sync[]={Score::ClockOut,Score::RunOut,Score::ResetOut,Score::EopOut,
                          Score::EosOut,Score::EoaOut,Score::PhraseOut,Score::FormOut};
        const char* labels[]={"CLK","RUN","RST","EOP","EOS","EOA","PHRASE","FORM"};
        label(x+16,84,"POLY",true);
        for(int r=0;r<7;++r) {
            float y=104+38*r;
            label(x+16,y,main || r<3 ? header[r+1] : r<5?"CV":"TRIG",true);
            for(int j=0;j<4;++j) {
                float xx=x+42+j*(w-60)/3;
                int id;
                if(r<3) {
                    if(!r) label(xx,84,string(1,char((main?'A':'E')+j)),true,9);
                    id=main && j ? Score::PolyB+3*(j-1)+r : 3*j+r;
                } else if(main && r>=5) {
                    int k=4*(r-5)+j;
                    label(xx,y-16,labels[k],true,7);
                    id=sync[k];
                } else {
                    int k=main?j:4*((r-3)%2)+j;
                    label(xx,y-16,std::to_string((main?1:5)+k),true,8);
                    id=main?(r==3?(j?Score::Cv2+j-1:Score::CvOut):Score::Trig1+j)
                           :(r<5?ScoreOut::CvBase:ScoreOut::TrigBase)+k;
                }
                addOutput(createOutputCentered<sc::ui::OutputPort>({xx,y},module,id));
            }
        }
    }
};
struct InPanel : BankPanel {
    explicit InPanel(ScoreIn* m) {
        begin(m,"ScoreIn","score in");
        dock(m?&m->monitor:nullptr,m?&m->connected:nullptr,true);
        card(6,76,138,83);
        for(int i=0;i<3;++i) {
            label(43+39*i,84,std::array<const char*,3>{"V/OCT","GATE","VEL"}[i]);
            for(int j=0;j<2;++j) input(43+39*i,104+38*j,3*j+i,"");
        }
        label(19,104,"2"); label(19,142,"3");
        for(int j=0;j<2;++j) {
            float y=196+98*j;
            label(75,y-27,j?"GATE / TRIGGER":"CONTROL VOLTAGE");
            card(6,y-21,138,75);
            for(int k=0;k<8;++k)
                input(24+34*(k%4),y+38*(k/4),6+j*8+k,std::to_string(k+(j?1:5)));
        }
    }
};
struct OutPanel : BankPanel {
    explicit OutPanel(ScoreOut* m) {
        begin(m,"ScoreOut","score out");
        dock(m?&m->monitor:nullptr,m?&m->connected:nullptr,false);
        outputBank(false);
    }
};
