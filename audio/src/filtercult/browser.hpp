#pragma once

std::string cutoffText(float hz,bool notes){
    if(!std::isfinite(hz)||hz<=0.f)hz=18.f;
    if(!notes)return hz>=1000?string::f("%.2f kHz",hz/1000):string::f("%.1f Hz",hz);
    static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    double pitch=69+12*std::log2(hz/440.);
    int midi=std::lround(pitch), cents=std::lround(100*(pitch-midi));
    int note=((midi%12)+12)%12;
    int oct=int(std::floor(midi/12.0))-1;
    return string::f("%s%d  %+d ct",names[note],oct,cents);
}

struct UnitsButton:widget::OpaqueWidget {
    FilterRite* m=nullptr;
    bool hover=false;
    UnitsButton(){box.size={110,22};}
    void onEnter(const EnterEvent&) override {hover=true;}
    void onLeave(const LeaveEvent&) override {hover=false;}
    void onButton(const ButtonEvent& e) override {
        if(m&&e.button==GLFW_MOUSE_BUTTON_LEFT&&e.action==GLFW_PRESS){
            m->notes=!m->notes.load();
            e.consume(this);
        }else OpaqueWidget::onButton(e);
    }
    void drawLayer(const DrawArgs& args,int layer) override {
        if(layer==1&&hover)line(args.vg,15,21,105,21,accent(m,true),.8);
    }
};



// Grouping is independent of the stored TYPE indices and CV order.
struct Family {const char* title; std::vector<int> modes;};
const Family families[]={
    {"Classic",{kClassicLow12,kClassicLow24,kClassicHigh12,kClassicBand12,kClassicDiode}},
    {"Modern lowpass",{kModernLow6,kModernLow12,kModernLow24,kModernLow36,kModernLow48}},
    {"Modern highpass",{
        kModernHigh6,kModernHigh12,kModernHigh24,kModernHigh36,kModernHigh48}},
    {"Modern bandpass",{kModernBand12,kModernBand24,kModernBand36,kModernBand48}},
    {"Modern notch",{
        kModernNotch12,kModernNotch24,kModernNotch36,kModernNotch48}},
    {"Banks & dual cut",{kPeakBank,kBandBank,kNotchBank,kDualCut,TwinResonance,ResonantCluster}},
    {"Phase & diffusion",{kPhaseNotches,kPhaseDiffuse,kDiffusionResonator,StereoOrbit}},
    {"Vowels",{kVowel,kVowelXY,MovingFormants}},
    {"Precision",{kPrecisionLow,kPrecisionHigh,kPrecisionBand,kPrecisionNotch,TiltEQ,DynamicTilt}},
    {"Feedback drive",{kFeedbackAsymmetric,kFeedbackHard,kFeedbackSoft,kFeedbackTape,kFeedbackBright,FeedbackMatrix}},
    {"Comb & sampling",{kCombLow,kCombHigh,kCombBand,kCombFeedForward,kSampleHold,HarmonicComb}},
    {"Analog",{kTransistorLadder,kAnalogCascade12,kAnalogCascade24,kJh2040,kAcidDiode,kNjm2069Low24}},
    {"Driven & variable",{kDrivenLow,kDrivenHigh,kVariableMorph,kVariableBand,VectorFilter}},
    {"Gates",{kGateLow,kGateAmp,kGateCombined,SpectralGate}},
    {"Circuit styles",{K35,Wasp,Steiner}},
    {"Resonators",{Dispersive,Modal,Pluck}},
    {"Experimental",{ShiftFeedback,Freeze,DynamicNotch,Chaos,Fractal,Sideband}}
};

void selectFilter(FilterRite* m,int mode){
    if(!m)return;
    auto q=m->getParamQuantity(TYPE);
    if(q->getValue()==mode)return;
    auto change=new history::ParamChange;
    change->name="select filter";
    change->moduleId=m->id;change->paramId=TYPE;
    change->oldValue=q->getValue();change->newValue=mode;
    q->setValue(mode);
    APP->history->push(change);
}
#include "display.hpp"

struct BrowserState {
    Playlist list;
    StepData single;
    std::array<float,8> main{};
    int index=0,rule=Smooth;
    bool enabled=false;
    bool operator==(const BrowserState&)const=default;
    void apply(FilterRite* m)const{
        m->installing.store(true,std::memory_order_release);
        m->writeStep(-1,single);
        m->install(list,index);m->fallback=rule;m->running=enabled;
        for(int i=0;i<8;i++)m->params[browserParam(i)].setValue(main[i]);
        m->installing.store(false,std::memory_order_release);
    }
    static BrowserState from(FilterRite* m){
        BrowserState s{m->snapshot(),m->readStep(-1)};
        s.index=m->cursor;s.enabled=m->running;s.rule=m->fallback;
        for(int i=0;i<8;i++)s.main[i]=m->params[browserParam(i)].getValue();
        return s;
    }
};
struct FilterBrowser:widget::OpaqueWidget {
    static constexpr float width=1100,height=720;
    int64_t id;
    Vec origin;
    float scale=1;
    Display reference;
    BrowserState state;
    std::vector<Playlist> library=factoryLists();
    const int factoryCount=int(library.size());
    // Draft rows belong to this dialog only. Save copy promotes one explicitly.
    std::vector<bool> draft;
    int confirmDelete=-1;
    std::vector<std::string> personal=std::vector<std::string>(ModeCount);
    std::vector<int> matches;
    std::vector<std::string> tags;
    std::string query,tag,message;
    int page=0,model=0,chosen=0,offset=0,tagOffset=0,pick=0,action=0,field=0,drag=-1,dragStep=-1;
    bool ring=false,reverse=false;
    std::array<StepData,ModeCount> presets;
    std::string file=asset::user("SignalCult-FilterRite-lists.json");
    FilterRite* target(){return sc::findModule<FilterRite>(id);}
    explicit FilterBrowser(FilterRite* m,bool editor):id(m->id),state(BrowserState::from(m)){
        page=editor?2:0;pick=state.index;
        model=m->modelAt(m->selectedStep());
        for(int i=0;i<ModeCount;i++)presets[i].mode=i;
        presets[model]=m->readStep(m->selectedStep());
        auto root=json_load_file(file.c_str(),0,nullptr);
        if(root){
            auto a=json_object_get(root,"lists");
            for(size_t n=0;n<json_array_size(a);n++){
                auto l=Playlist::decode(json_array_get(a,n));
                if(!l.steps.empty())library.push_back(l);
            }
            auto favorites=json_object_get(root,"factoryFavorites");
            for(int i=0;i<factoryCount;i++)
                if(json_is_true(json_array_get(favorites,i)))library[i].tags="Favorite "+library[i].tags;
            auto tagsJson=json_object_get(root,"tags");
            for(int i=0;i<ModeCount;i++)if(auto s=json_string_value(json_array_get(tagsJson,i)))personal[i]=s;
            json_decref(root);
        }
        draft.resize(library.size());
        for(int i=0;i<int(library.size());i++)if(library[i].name==state.list.name){
            chosen=i;
            if(library[i].tags=="Favorite "+state.list.tags)state.list.tags=library[i].tags;
        }
        rebuild();
    }
    void save(){
        auto a=json_array(),b=json_array();
        auto favorites=json_array();
        for(int i=0;i<factoryCount;i++)json_array_append_new(favorites,json_boolean(library[i].tags.find("Favorite ")==0));
        for(size_t i=factoryCount;i<library.size();i++)if(!draft[i])json_array_append_new(a,library[i].encode());
        for(auto& t:personal)json_array_append_new(b,json_string(t.c_str()));
        auto j=json_pack("{s:o,s:o}","lists",a,"tags",b);
        json_object_set_new(j,"factoryFavorites",favorites);
        auto tmp=file+".tmp";
        message=!json_dump_file(j,tmp.c_str(),JSON_INDENT(2))&&system::rename(tmp,file)?"Saved locally":"Could not save library";
        json_decref(j);
    }
    void step()override{
        auto m=target();
        if(!m){requestDelete();return;}
        if(auto s=item();s&&(page==2||!matches.empty()))
            m->preview.publish({*s,state.main,true});
        else m->preview.publish({});
        box.size=parent->box.size;
        scale=std::clamp(std::min(box.size.x/width,box.size.y/height),.1f,1.f);
        origin=box.size.minus(Vec(width,height).mult(scale)).mult(.5f);
        OpaqueWidget::step();
    }
    void onRemove(const RemoveEvent& e)override{
        if(auto m=target())m->preview.publish({});
        OpaqueWidget::onRemove(e);
    }
    StepData* item(){
        if(!page)return &presets[model];
        return state.list.steps.empty()?nullptr:&state.list.steps.at(pick);
    }
    std::string keywords(int i){
        auto& m=modelTags[i];
        return std::string(m.function)+" "+m.tone+" "+m.family+" "+personal[i];
    }
    int size()const{return int(state.list.steps.size());}
    void reveal(int i){offset=std::max(0,i-5);}
    void keepDraft(){
        if(!size()||state.list==library[chosen])return;
        if(!draft[chosen]){
            chosen=int(library.size());
            library.push_back(state.list);draft.push_back(true);
        }else library[chosen]=state.list;
    }
    void load(int i){
        if(page==1&&i!=chosen)keepDraft();
        chosen=i;state.list=library[i];pick=0;confirmDelete=-1;
    }
    void newList(){
        keepDraft();
        state.list={"Untitled","",{}};
        chosen=0;pick=offset=action=0;tab(2);field=1;
    }
    void rebuild(){
        matches.clear();tags.clear();
        if(page==2){reveal(pick);return;}
        int total=page?int(library.size()):ModeCount;
        int selected=page?chosen:model;
        for(int i=0;i<total;i++){
            std::string text=page?library[i].tags:keywords(i);
            std::vector<std::string> terms;
            if(!page)terms={modelTags[i].function,modelTags[i].family};
            std::istringstream words(page?text:std::string(modelTags[i].tone)+" "+personal[i]);
            for(std::string t;words>>t;)terms.push_back(t);
            for(auto& t:terms)if(!t.empty()&&std::find(tags.begin(),tags.end(),t)==tags.end())tags.push_back(t);
            std::string search=text+" "+(page?library[i].name:modeName(i));
            if(page)for(auto& s:library[i].steps)search+=" "+modeName(s.mode)+" "+exitNames[s.kind];
            if(!tag.empty()&&std::find(terms.begin(),terms.end(),tag)==terms.end())continue;
            if(string::lowercase(search).find(string::lowercase(query))!=std::string::npos)matches.push_back(i);
        }
        std::sort(tags.begin(),tags.end());
        std::sort(matches.begin(),matches.end(),[&](int a,int b){
            auto name=[&](int n){return page?library[n].name:modeName(n);};
            return reverse?name(b)<name(a):name(a)<name(b);
        });
        auto it=std::find(matches.begin(),matches.end(),selected);
        if(it==matches.end()&&!matches.empty()){
            if(page)load(matches.front());else model=matches.front();
            offset=0;
        }else reveal(int(it-matches.begin()));
        clampScroll();
    }
    void clampScroll(){
        offset=std::clamp(offset,0,std::max(0,(page==2?size():int(matches.size()))-11));
        tagOffset=std::clamp(tagOffset,0,std::max(0,int(tags.size())-12));
    }
    void tab(int next){
        if(next==1){
            if(size())keepDraft();else load(0);
        }
        if(next!=0)action=0;
        confirmDelete=-1;page=next;field=0;query.clear();tag.clear();tagOffset=0;rebuild();}
    void commit(){
        auto m=target();if(!m||!item())return;
        auto before=BrowserState::from(m);
        state.enabled=page!=0;
        if(!page){state.single=presets[model];state.list=before.list;state.index=before.index;}
        else state.index=pick;
        state.apply(m);
        sc::pushPropertyAction<FilterRite,BrowserState>(m,"apply Filter Rite selection",before,state,
            [](FilterRite* m,const BrowserState& s){s.apply(m);});
        requestDelete();
    }
    void add(){
        if(action==2&&size()){
            auto& s=state.list.steps[pick];int kind=s.kind,ms=s.ms;
            s=presets[model];s.kind=kind;s.ms=ms;
        }else if(size()<MaxSteps){state.list.steps.push_back(presets[model]);pick=size()-1;}
        else {message="64 steps maximum";return;}
        action=0;tab(2);
    }
    void moveStep(int to){
        if(to<0||to>=size())return;
        auto s=*item();auto& v=state.list.steps;
        v.erase(v.begin()+pick);v.insert(v.begin()+to,s);pick=to;reveal(pick);clampScroll();
    }
    void saveCopy(){
        if(!size()||state.list.name.empty()){message="Name the list and add a step";return;}
        if(draft[chosen]){
            library.erase(library.begin()+chosen);draft.erase(draft.begin()+chosen);
        }
        std::string base=state.list.name;int n=2;
        while(std::any_of(library.begin(),library.end(),[&](auto& l){return l.name==state.list.name;}))state.list.name=base+" "+std::to_string(n++);
        library.push_back(state.list);draft.push_back(false);chosen=int(library.size())-1;save();
    }
    std::string& entry(){return field==1?state.list.name:field==2?state.list.tags:field==3?personal[model]:query;}
    void onHoverText(const HoverTextEvent& e)override{
        e.consume(this);
        if((!field&&page==2)||e.codepoint<32||e.codepoint>126)return;
        if(entry().size()<32)entry()+=char(e.codepoint);
        if(!field)rebuild();
    }
    void onHoverKey(const HoverKeyEvent& e)override{
        e.consume(this);if(e.action==GLFW_RELEASE)return;
        if(e.key==GLFW_KEY_ESCAPE){requestDelete();return;}
        if(e.key==GLFW_KEY_BACKSPACE){if(!entry().empty())entry().pop_back();if(!field)rebuild();return;}
        if(e.key==GLFW_KEY_ENTER){if(field){if(field==3)save();field=0;rebuild();}else if(page==2||!matches.empty())commit();return;}
        int dir=e.key==GLFW_KEY_UP?-1:e.key==GLFW_KEY_DOWN?1:0;
        if(!dir)return;
        if(page==2&&size()){
            int n=std::clamp(pick+dir,0,size()-1);if(e.mods&GLFW_MOD_ALT)moveStep(n);else pick=n;reveal(pick);
        }else if(!matches.empty()){
            int i=int(std::find(matches.begin(),matches.end(),page?chosen:model)-matches.begin());
            int n=std::clamp(i+dir,0,int(matches.size())-1);
            if(page){load(matches[n]);rebuild();}else model=matches[n];reveal(n);
        }
        clampScroll();
    }
    void onHoverScroll(const HoverScrollEvent& e)override{
        e.consume(this);
        int d=e.scrollDelta.y>0?-2:2;
        if(page!=2&&e.pos.x<origin.x+215*scale)tagOffset+=d;else offset+=d;
        clampScroll();
    }
    Vec center(int i)const{
        if(page==2)return {690.f+263*(i%2),300.f+182*((i-4)/2)};
        return {671.f+112*(i%4),390.f+163*(i/4)};
    }
    sc::ui::CvKnobGeometry geom(int i){return sc::ui::encoderGeometry(i==0?78:i==2||i==3?42:54);}
    bool available(int i){return i<4||!auxName(item()->mode,i-4).empty();}
    float& value(int i,bool depth){
        return i<4?state.main[i+4*depth]:depth?item()->amount[i-4]:item()->base[i-4];
    }
    void onDragStart(const DragStartEvent& e)override{
        if(drag>=0||dragStep>=0)e.consume(this);
    }
    void onDragMove(const DragMoveEvent& e)override{
        if(drag<0||!item())return;
        auto& v=value(drag,ring);
        float fine=APP->window&&(APP->window->getMods()&GLFW_MOD_SHIFT)?.1f:1.f;
        v=std::clamp(v-e.mouseDelta.y*fine/(ring?75.f:150.f),ring?-1.f:0.f,1.f);
    }
    void onDoubleClick(const DoubleClickEvent&)override{
        if(drag>=0&&item())value(drag,ring)=ring?(drag==0?1.f:0.f):drag<4?defaults[browserParam(drag)]:.5f;
    }
    void onDragEnd(const DragEndEvent&)override{drag=-1;dragStep=-1;}
    void onDragHover(const DragHoverEvent& e)override{
        auto p=e.pos.minus(origin).div(scale);
        if(dragStep>=0&&page==2&&p.x<510&&p.y>=116&&p.y<622){
            int n=offset+int((p.y-116)/46);
            if(n!=pick&&n<size()){int old=offset;moveStep(n);offset=old;}
        }
        e.consume(this);
    }
    void onButton(const ButtonEvent& e)override{
        e.consume(this);
        if(e.action!=GLFW_PRESS)return;
        auto p=e.pos.minus(origin).div(scale);
        float x=p.x,y=p.y;
        drag=dragStep=-1;
        if(field==3)save();
        field=0;message.clear();
        if(x<0||x>=width||y<0||y>=height||(x>1040&&y<66)){requestDelete();return;}
        if(y<66){
            if(x>=200&&x<340)tab(0);
            else if(x>=340&&x<495)tab(1);
            else if(x>=495&&x<655)tab(2);
            else if(x>=655){if(page==2)field=1;else{query.clear();rebuild();}}
            return;
        }
        if(y>=646){
            if(x>934){if(page==2||!matches.empty())commit();return;}
            if(page==2){
                if(x<125)newList();
                else if(x<250&&size()>0){action=2;model=item()->mode;tab(0);}
                else if(x<365&&size()<64&&size()){auto s=*item();state.list.steps.insert(state.list.steps.begin()+pick+1,s);++pick;rebuild();}
                else if(x<475&&size()){state.list.steps.erase(state.list.steps.begin()+pick);pick=std::max(0,std::min(pick,size()-1));rebuild();}
                else if(x<620){action=1;tab(0);}
                else if(x>770)saveCopy();
            }else if(!page&&x>730){if(!matches.empty())add();}
            else if(page&&x>730)tab(2);
            else if(x<175)newList();
            else if(x<345)tab(2);
            else if(!page&&x<605)field=3;
            else if(page==1&&x<590&&chosen>=factoryCount&&!matches.empty()){
                if(confirmDelete!=chosen){confirmDelete=chosen;return;}
                library.erase(library.begin()+chosen);draft.erase(draft.begin()+chosen);
                chosen=0;state.list=library[0];pick=0;confirmDelete=-1;
                save();rebuild();
            }
            return;
        }
        if(page==2){
            if(x<512){
                if(y<114){
                    if(x>400)moveStep(pick+1);else if(x>318)moveStep(pick-1);
                }else if(y>=116){
                    int n=offset+int((y-116)/46);
                    if(n<size()&&n<offset+11)dragStep=pick=n;
                }
                return;
            }
            if(y>582){if(x<825)field=2;else state.rule=state.rule%4+1;return;}
            if(!size())return;
            if(y>=133&&y<200){
                auto& s=*item();
                if(x<850)s.kind=(s.kind+1)%5;
                else{
                    auto it=std::upper_bound(std::begin(durations),std::end(durations),s.ms);
                    s.ms=it==std::end(durations)?durations[0]:*it;
                }
                return;
            }
        }else{
            if(x<213){
                if(y<116){query.clear();tag.clear();tagOffset=0;}
                else{
                    int n=tagOffset+int((y-116)/42);
                    if(n<int(tags.size()))tag=tags[n]==tag?"":tags[n];
                }
                rebuild();return;
            }
            if(x<585){
                if(y<116){reverse=!reverse;rebuild();return;}
                int n=offset+int((y-116)/46);
                if(n<int(matches.size())&&n<offset+11){
                    if(page){if(chosen!=matches[n])load(matches[n]);rebuild();}else model=matches[n];
                    if(x<260||e.button==GLFW_MOUSE_BUTTON_RIGHT){
                        auto& text=page?library[chosen].tags:personal[model];
                        auto pos=text.find("Favorite ");
                        if(pos==std::string::npos)text="Favorite "+text;else text.erase(pos,9);
                        if(page)state.list.tags=text;
                        save();rebuild();
                    }
                }
                return;
            }
            if(matches.empty())return;
            if(page&&y>=116&&y<=164&&size()){
                pick=(pick+(x<850?size()-1:1))%size();return;
            }
        }
        if(!item())return;
        for(int i=page==2?4:0;i<8;i++){
            int size=geom(i).size;
            float radius=p.minus(center(i)).norm();
            if(radius<=size*.5f&&available(i)){drag=i;ring=radius>geom(i).knobRadius;break;}
        }
    }
    void draw(const DrawArgs& args)override{
        auto m=target();if(!m)return;
        auto g=args.vg;
        auto hot=rgb(0x20e6c1),fg=rgb(0xeeeeec),dim=rgb(0xa6b2b4),edge=rgb(0x30393b),sel=rgb(0x193b36);
        auto rect=[&](float x,float y,float w,float h,NVGcolor c,float r=5.f){
            nvgBeginPath(g);nvgRoundedRect(g,x,y,w,h,r);nvgFillColor(g,c);nvgFill(g);
        };
        auto text=[&](float x,float y,std::string s,NVGcolor color,float sz=16.f){label(g,x,y,s,color,sz,NVG_ALIGN_LEFT);};
        auto button=[&](float x,float y,float w,std::string s,bool on=false){
            rect(x,y-18,w,36,on?sel:edge);label(g,x+w/2,y,s,on?hot:fg,15);
        };
        nvgSave(g);nvgTranslate(g,origin.x,origin.y);nvgScale(g,scale,scale);
        rect(0,0,width,height,rgb(0x15191b),12);
        text(24,34,"FILTER RITE",fg,21);
        button(202,34,132,"Models",page==0);button(343,34,144,"Model lists",page==1);button(498,34,148,"Step editor",page==2);
        button(664,34,365,page==2?state.list.name+(field==1?"|":""):query.empty()?"Type to search":query+"|",field==1);
        button(1044,34,40,"X");
        line(g,0,66,width,66,edge);line(g,0,646,width,646,edge);
        if(page==2){
            text(22,92,string::f("Step order    %d / 64",size()),fg,19);
            button(321,92,72,"Up");button(404,92,81,"Down");
            for(int j=0;j<11&&j+offset<size();j++){
                int n=j+offset;auto& s=state.list.steps[n];float y=139+j*46;
                if(n==pick)rect(10,y-21,482,42,sel);
                text(22,y,string::f("%02d",n+1),dim);text(63,y,modeName(s.mode),n==pick?hot:fg);
                text(321,y,std::string(exitNames[s.kind])+(s.kind>=Crossfade?string::f(" %d ms",s.ms):""),dim,14);
            }
            line(g,510,66,510,646,edge);
            if(size()){
                auto& s=*item();
                text(548,102,string::f("%02d   ",pick+1)+modeName(s.mode),hot,22);
                text(548,164,"On exit",dim);button(645,164,188,exitNames[s.kind],true);
                if(s.kind>=Crossfade)button(855,164,188,string::f("%d ms",s.ms));
            }else text(548,106,"Add a model to begin",dim,20);
            button(535,609,274,"Tags   "+state.list.tags.substr(0,25)+(field==2?"|":""),field==2);
            button(832,609,215,"Default   "+std::string(exitNames[state.rule]));
            button(20,682,94,"New");button(127,682,116,"Replace");button(255,682,101,"Duplicate");
            button(370,682,98,"Remove");button(484,682,128,"+ Add model");button(780,682,142,"Save copy");
        }else{
            button(16,92,176,"Clear filters");
            for(int j=0;j<12&&j+tagOffset<int(tags.size());j++){
                auto t=tags[j+tagOffset];float y=137+j*42;
                if(t==tag)rect(14,y-19,180,38,sel);
                text(24,y,t,t==tag?hot:dim);
            }
            line(g,210,66,210,646,edge);line(g,583,66,583,646,edge);
            text(235,92,std::to_string(matches.size())+(page?" lists":" models"),dim);
            text(507,92,reverse?"Z-A":"A-Z",hot);
            for(int j=0;j<11&&j+offset<int(matches.size());j++){
                int n=matches[j+offset];float y=139+j*46;
                bool selected=n==(page?chosen:model);
                if(selected)rect(221,y-21,351,42,sel);
                bool fav=(page?library[n].tags:personal[n]).find("Favorite ")!=std::string::npos;
                text(232,y,fav?"*":"+",fav?hot:dim,20);
                text(261,y,page?(draft[n]?"* "+library[n].name.substr(0,23):library[n].name.substr(0,25)):modeName(n),selected?hot:fg);
                if(page)text(506,y,string::f("%d",int(library[n].steps.size())),dim);
            }
            if(!matches.empty()&&item()){
                auto& s=*item();
                text(615,95,modeName(s.mode),fg,24);
                if(page){button(612,140,214,"< "+state.list.name.substr(0,20));button(862,140,198,string::f("Step %02d / %02d  >",pick+1,size()));}
                else text(615,140,keywords(model).substr(0,51),dim,15);
                float v[COUNT]={float(s.mode),state.main[0],state.main[1],state.main[2],s.base[0],s.base[1],state.main[3]};
                reference.update(v);
                rect(615,178,448,135,rgb(0x0b0f11));
                for(int k=1;k<4;k++)line(g,615,178+33*k,1063,178+33*k,edge);
                nvgBeginPath(g);
                for(int j=0;j<=Display::W;j++){
                    float y=308-reference.traces[2+reference.front][j]*125/104;
                    if(j)nvgLineTo(g,615+448.f*j/Display::W,y);else nvgMoveTo(g,615,y);
                }
                nvgStrokeWidth(g,1.8);nvgStrokeColor(g,hot);nvgStroke(g);
            }else text(620,130,"No matching selection",dim);
            button(20,682,143,"+ New list");button(183,682,149,"Step editor");
            if(page&&chosen>=factoryCount&&!matches.empty())
                button(358,682,220,confirmDelete==chosen?"Confirm removal":draft[chosen]?"Discard draft":"Delete list",confirmDelete==chosen);
            if(!page)button(358,682,238,field==3?personal[model]+"|":"My tags   "+personal[model].substr(0,16),field==3);
            button(740,682,177,page?"Edit steps":action==2?"Replace step":"Add to list");
        }
        if(item()&&(page==2||!matches.empty())){
            for(int i=page==2?4:0;i<8;i++){
                auto c=center(i);auto shape=geom(i);
                bool enabled=available(i);
                std::string name=i<4?titles[browserParam(i)]:std::string(1,char('A'+i-4))+"  "+auxName(item()->mode,i-4);
                label(g,c.x,c.y-52,name,enabled?fg:dim,name.size()>14&&page!=2?11:15);
                sc::ui::CvKnobVisualState s;s.baseNorm=value(i,false);s.active=enabled;
                float d=value(i,true);
                s.cvConnected=enabled&&(i<4?m->inputs[browserParam(i)].isConnected():m->plugged[i-4].load());
                s.spanLow=std::max(0.f,s.baseNorm-std::abs(d));s.spanHigh=std::min(1.f,s.baseNorm+std::abs(d));
                s.liveNorm=std::clamp(s.baseNorm+d*.1f*(i<4?m->inputs[browserParam(i)].getVoltage():m->auxCv[i-4].load()),0.f,1.f);
                nvgSave(g);nvgTranslate(g,c.x-shape.size/2,c.y-shape.size/2);
                sc::ui::drawCvKnob(g,shape,s,true,sc::kAccentColors[4]);nvgRestore(g);
                label(g,c.x,c.y+48,!enabled?"-":i==0?string::f("%.0f Hz",18*std::exp2(10*s.baseNorm)):string::f("%.0f%%",s.baseNorm*100),hot,16);
                if(enabled)label(g,c.x,c.y+69,string::f("CV %+.0f%%",100*d),dim,14);
            }
            button(942,682,140,page?"Use list":"Use model",true);
        }
        if(!message.empty())text(619,682,message,hot,13);
        nvgRestore(g);
    }
};
void openBrowser(FilterRite* m,bool editor=false){
    if(!m)return;
    for(auto* child:APP->scene->children)if(auto existing=dynamic_cast<FilterBrowser*>(child);existing&&existing->id==m->id)return;
    APP->scene->addChild(new FilterBrowser(m,editor));
}
