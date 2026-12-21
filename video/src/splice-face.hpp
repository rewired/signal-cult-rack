#pragma once
namespace video {
struct SpliceFace : widget::TransparentWidget {
    PanelMark mark;
    std::function<std::string()> send,receive;
    SpliceFace(){box.size=Vec(210,380);mark.load("signal-cult");}
    static void tape(NVGcontext* v,float x,float y,float a,float w,float h,bool paper){
        nvgSave(v);nvgTranslate(v,x,y);nvgRotate(v,a);
        unsigned seed=paper?573:991;
        auto jitter=[&](){seed=seed*1664525u+1013904223u;return (seed>>16)/65536.f;};
        float l=-w*.5f,t=-h*.5f;
        nvgBeginPath(v);
        for(int i=0;i<22;i++){
            float xx=l+3*jitter(), yy=t+h*i/21;
            if(!i)nvgMoveTo(v,xx,yy);else nvgLineTo(v,xx,yy);
        }
        for(int i=21;i>=0;i--)nvgLineTo(v,-l-3*jitter(),t+h*i/21);
        nvgClosePath(v);
        nvgFillPaint(v,nvgLinearGradient(v,0,t,2,-t,paper?rgb(0xf8e8ad):rgb(0xb7b9b7),paper?rgb(0xdac486):rgb(0x606465)));
        nvgFill(v);
        nvgStrokeWidth(v,.65f);nvgStrokeColor(v,nvgRGBA(25,21,17,180));nvgStroke(v);
        for(int i=0;i<28;i++){
            float yy=t+1+jitter()*(h-2);
            nvgBeginPath(v);nvgMoveTo(v,l+3,yy);nvgLineTo(v,-l-3,yy+jitter()-.5f);
            nvgStrokeWidth(v,.45f);nvgStrokeColor(v,i%2?nvgRGBA(255,255,255,49):nvgRGBA(10,12,8,28));nvgStroke(v);
        }
        if(!paper){
            for(float q=l+4;q<-l-5;q+=2.2f){
                nvgBeginPath(v);nvgMoveTo(v,q,t+1);nvgLineTo(v,q+.8f,-t-1);
                nvgStrokeWidth(v,.55f);nvgStrokeColor(v,nvgRGBA(29,31,34,65));nvgStroke(v);
            }
            nvgBeginPath(v);nvgMoveTo(v,l+4,t+1);nvgLineTo(v,-l-4,t+1);
            nvgStrokeColor(v,nvgRGBA(255,255,255,180));nvgStroke(v);
        }else{
            // Six individually drawn felt-tip letters, each with its own baseline.
            nvgStrokeColor(v,rgb(0x201c1a));nvgStrokeWidth(v,3.1f);nvgLineCap(v,NVG_ROUND);nvgLineJoin(v,NVG_ROUND);
            auto ink=[&](std::initializer_list<Vec> pts){
                nvgBeginPath(v);bool start=true;
                for(auto p:pts){if(start)nvgMoveTo(v,p.x,p.y);else nvgLineTo(v,p.x,p.y);start=false;}nvgStroke(v);
            };
            ink({{-53,10},{-50,-10},{-42,-11},{-39,-8},{-41,-4},{-49,0},{-41,0},{-38,4},{-42,9},{-53,10}});
            ink({{-33,10},{-30,-10},{-21,-11},{-18,-7},{-21,-2},{-30,0},{-18,10}});
            ink({{-11,-9},{-4,-10}});ink({{-7,-9},{-10,9}});ink({{-14,10},{-5,9}});
            ink({{1,9},{4,-11},{11,-9},{15,-3},{14,4},{9,8},{1,9}});
            ink({{34,-8},{29,-11},{23,-8},{20,1},{21,8},{26,10},{33,6},{34,0},{28,1}});
            ink({{54,-10},{42,-9},{39,10},{51,9}});ink({{41,0},{49,-1}});
            nvgStrokeColor(v,rgb(0xb0232a));nvgStrokeWidth(v,1.7f);
            ink({{-51,15},{-11,13},{51,14}});
        }
        nvgRestore(v);
    }
    void draw(const DrawArgs& args) override {
        auto* v=args.vg;nvgSave(v);
        auto block=[&](float x,float y,float w,float h,NVGcolor c,float r=0){
            nvgBeginPath(v);nvgRoundedRect(v,x,y,w,h,r);nvgFillColor(v,c);nvgFill(v);
        };
        auto mono=[&](float x,float y,const std::string& s,float sz,NVGcolor c){
            drawText(v,Vec(x,y),s,sz,NVG_ALIGN_CENTER,c,"ShareTechMono-Regular.ttf");
        };
        auto green=rgb(0x7ce38b),gold=rgb(0xffc83d);
        block(105,0,105,380,rgb(0x1b1c22));
        block(105,0,105,3.5f,green);
        block(103,0,3,380,rgb(0x09090b));block(106,0,.8f,380,rgb(0x555761));
        mark.draw(v,Vec(16,21),30,true);
        const auto font=APP->window->loadFont(asset::plugin(pluginInstance,"res/brand/Oxanium-SemiBold.ttf"));
        if(font){
            nvgFontFaceId(v,font->handle);nvgTextAlign(v,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);nvgFontSize(v,12);
            nvgFillColor(v,panelInk());nvgText(v,50,21,"bridge",nullptr);
        }
        nvgTextLetterSpacing(v,1.1f);mono(157,22,"THEIA",14,green);nvgTextLetterSpacing(v,0);
        block(114,40,87,1,rgb(0x3a3d4a));
        block(12,82,80,54,themed(0xc8c8c8,0x303031),4);
        block(12,244,80,54,themed(0x303031,0xe7e6e2),4);
        drawText(v,Vec(52,72),"VIDEO IN",10,NVG_ALIGN_CENTER,panelInk(),"Nunito-Bold.ttf");
        drawText(v,Vec(52,309),"VIDEO OUT",10,NVG_ALIGN_CENTER,panelInk(),"Nunito-Bold.ttf");
        for(int row=0;row<2;row++){
            float y=row?249:111;
            auto col=row?gold:green;
            mono(157,y-21,row?"< OUTPUT":"SOURCE >",12,col);
            block(115,y-9,84,20,rgb(0x0b0d10),2);
            auto state=row?receive():send();
            mono(157,y+1,state,state.size()>11?9:11,(state=="LIVE"||state=="LINKED")?col:rgb(0xaaadba));
            y=row?271:109;
            float dir=row?-1.f:1.f,tip=row?73.f:98.f;
            nvgBeginPath(v);nvgMoveTo(v,tip-dir*20,y);nvgLineTo(v,tip,y);
            nvgMoveTo(v,tip-dir*5,y-4);nvgLineTo(v,tip,y);nvgLineTo(v,tip-dir*5,y+4);
            nvgStrokeWidth(v,2);nvgStrokeColor(v,row?rgb(0xbd7d00):themed(0x237239,0x7ce38b));nvgStroke(v);
        }
        tape(v,105,53,.13f,72,17,false);
        tape(v,104,184,.16f,112,25,false);
        tape(v,105,182,-.105f,148,42,true);
        tape(v,104,335,-.15f,79,20,false);
        drawText(v,Vec(53,368),"SIGNAL CULT VIDEO",7,NVG_ALIGN_CENTER,panelInk(),"Nunito-Bold.ttf");
        mono(157,368,"THEIA",9,rgb(0x8a8c99));
        nvgRestore(v);
    }
};
}
