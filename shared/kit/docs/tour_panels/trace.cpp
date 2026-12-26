#define NOMINMAX
#include <app/ParamWidget.hpp>
#include <ui/MenuItem.hpp>
#include <functional>
#include <common.hpp>
#include <plugin/Plugin.hpp>
#include <engine/Cable.hpp>
#include <cassert>
#include <plugin/Model.hpp>
#include <app/RackWidget.hpp>
#include <app/ModuleWidget.hpp>
#include <ui/Menu.hpp>
#include <engine/Module.hpp>
#include <asset.hpp>
#include <system.hpp>
#include <random.hpp>
#include <audio.hpp>
#include <rtaudio.hpp>
#include <midi.hpp>
#include <rtmidi.hpp>
#include <midiloopback.hpp>
#include <keyboard.hpp>
#include <gamepad.hpp>
#include <plugin.hpp>
#include <library.hpp>
#include <network.hpp>
#include <settings.hpp>
#include <context.hpp>
#include <engine/Engine.hpp>
#include <history.hpp>
#include <app/Browser.hpp>
#include <app/Scene.hpp>
#include <patch.hpp>
#include <ui/common.hpp>
#include <window/Window.hpp>
#include <windows.h>
using namespace rack;

#include <widget/FramebufferWidget.hpp>
#include <app/Knob.hpp>
#include <app/Switch.hpp>
#include <app/SliderKnob.hpp>
#include <app/SvgPanel.hpp>
#include <app/PortWidget.hpp>
#include <GL/glew.h>
#include <nanovg_gl_utils.h>
#include <fstream>
#include <cxxabi.h>
using namespace rack;

// Preserve child order, hidden nodes and unbounded drawing layers.
static json_t* number(float n) {
    return std::isfinite(n) ? json_real(n) : json_null();
}

static json_t* hierarchy(widget::Widget* node, app::ModuleWidget* root, bool shown = true) {
    const char* raw = typeid(*node).name();
    int status;
    char* name = abi::__cxa_demangle(raw, nullptr, nullptr, &status);
    auto pos = node->getRelativeOffset({0,0}, root);
    auto size = node->box.size;
    auto* children = json_array();
    shown = shown && node->visible;
    auto* result = json_pack("{s:s,s:b,s:b,s:o,s:o,s:o,s:o,s:o}",
        "class", name ? name : raw, "visible", int(node->visible), "shown", int(shown),
        "left", number(pos.x), "top", number(pos.y),
        "width", number(size.x), "height", number(size.y), "children", children);
    std::free(name);
    json_object_set_new(result, "local", json_pack("[o,o]", number(node->box.pos.x),
        number(node->box.pos.y)));
    if (auto* p = dynamic_cast<app::ParamWidget*>(node))
        json_object_set_new(result, "paramId", json_integer(p->paramId));
    if (auto* p = dynamic_cast<app::PortWidget*>(node))
        json_object_set_new(result, p->type == engine::Port::INPUT ? "inputId" : "outputId",
            json_integer(p->portId));
    for (auto* child : node->children)
        json_array_append_new(children, hierarchy(child, root, shown));
    return result;
}

static json_t* layout(app::ModuleWidget* w) {
    auto* model = w->getModel();
    auto* m = w->getModule();
    auto* items = json_array();
    auto* root = json_pack("{s:s,s:s,s:s,s:f,s:f,s:o}",
        "plugin", model->plugin->slug.c_str(), "model", model->slug.c_str(),
        "version", model->plugin->version.c_str(), "width", w->box.size.x,
        "height", w->box.size.y, "components", items);
    auto add = [&](widget::Widget* child, const char* type, int id) {
        auto size = child->box.size;
        auto center = child->getRelativeOffset(size.mult(0.5f), w);
        auto* item = json_pack("{s:s,s:i,s:f,s:f,s:f,s:f,s:b}", "type", type, "id", id,
            "x", center.x, "y", center.y, "width", size.x, "height", size.y,
            "visible", int(child->visible));
        bool shown = true;
        for (auto* n = child; n && n != w; n = n->parent) shown &= n->visible;
        json_object_set_new(item, "visible", json_boolean(shown));
        const char* kind = dynamic_cast<app::SliderKnob*>(child) ? "slider" :
            dynamic_cast<app::Knob*>(child) ? "knob" :
            dynamic_cast<app::Switch*>(child) ? "switch" : "unknown";
        json_object_set_new(item, "kind", json_string(kind));
        json_array_append_new(items, item);
        return item;
    };
    for (auto* p : w->getParams()) {
        auto* item = add(p, "param", p->paramId);
        if (p->paramId < 0 || p->paramId >= m->getNumParams()) continue;
        if (auto* q = m->getParamQuantity(p->paramId)) {
            json_object_set_new(item, "name", json_string(q->getLabel().c_str()));
            json_object_set_new(item, "unit", json_string(q->getUnit().c_str()));
            json_object_set_new(item, "min", json_real(q->getMinValue()));
            json_object_set_new(item, "max", json_real(q->getMaxValue()));
            json_object_set_new(item, "default", json_real(q->getDefaultValue()));
        }
    }
    for (auto* p : w->getPorts()) {
        bool input = p->type == engine::Port::INPUT;
        int id = p->portId;
        auto* item = add(p, input ? "input" : "output", id);
        if (id < 0 || id >= (input ? m->getNumInputs() : m->getNumOutputs())) continue;
        auto* info = input ? m->getInputInfo(id) : m->getOutputInfo(id);
        if (info) json_object_set_new(item, "name", json_string(info->getName().c_str()));
    }
    json_object_set_new(root, "widgetTree", hierarchy(w,w));
    return root;
}

// Invoke native drawing in Rack coordinates. No pixels are read back.
using Capture = void (*)(NVGcontext*,const char*);
Capture capture;
static void panel(app::ModuleWidget* w, std::string file) {
    auto* vg = APP->window->vg;
    int scale = 1;
    int width = lround(w->box.size.x * scale), height = lround(w->box.size.y * scale);
    auto* fb = nvgluCreateFramebuffer(vg,width,height,0);
    if (!fb) throw std::runtime_error("Cannot allocate framebuffer for " + file);
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT,viewport);
    {
        nvgluBindFramebuffer(fb);
        glViewport(0,0,width,height);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
        nvgBeginFrame(vg,w->box.size.x,w->box.size.y,scale);
        capture(vg,(file+".draw").c_str());
        widget::Widget::DrawArgs args{vg,{{0,0},w->box.size},fb};
        for(auto c:w->children)
            if(auto cached=dynamic_cast<widget::FramebufferWidget*>(c)) cached->dirty=true;
        w->draw(args);
        w->drawLayer(args,1);
        capture(nullptr,nullptr);
        nvgEndFrame(vg);
    }
    nvgluBindFramebuffer(nullptr);
    nvgluDeleteFramebuffer(fb);
    glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
}


void frame() {
 MSG msg;
 while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
 APP->window->step();
}
int main(int argc,char** argv){
 if(argc<4)return 1;
 settings::devMode=true;asset::systemDir=argv[1];asset::userDir=argv[2];
 system::init();system::resetFpuFlags();asset::init();logger::init();random::init();string::init();
 settings::init();settings::load();settings::showTipsOnLaunch=false;network::init();audio::init();rtaudioInit();midi::init();rtmidiInit();
 keyboard::init();gamepad::init();midiloopback::init();plugin::init();app::browserInit();library::init();ui::init();window::init();
 auto ctx=new Context;contextSet(ctx);
 ctx->midiLoopbackContext=new midiloopback::Context;
 ctx->engine=new engine::Engine;ctx->event=new widget::EventState;ctx->history=new history::State;
 ctx->scene=new app::Scene;ctx->event->rootWidget=ctx->scene;ctx->patch=new patch::Manager;
 try {ctx->window=new window::Window;} catch(const std::exception& e){fprintf(stderr,"Window init failed: %s\n",e.what());return 2;}ctx->window->setSize({1250,800});ctx->patch->launch(argv[3]);

 auto engine=ctx->engine; auto scene=ctx->scene;
 auto tick=[&](){engine->stepBlock(512);frame();};
 engine->setSampleRate(48000); tick();

 auto dll=LoadLibraryA((std::string(argv[2])+"/plugins/SignalCult/plugin.dll").c_str());
 if (!dll || !(capture=(Capture)GetProcAddress(dll,"scVector"))) return 18;
 for(auto w:scene->rack->getModules())w->hide();
 for(auto w:scene->rack->getModules()){
  auto key=w->getModel()->slug;
  fprintf(stderr,"DRAW %s\n",key.c_str());fflush(stderr);
  w->show();scene->rackScroll->zoomToBound(w->box);
  for(int page=0;page<(key=="Drift"?6:1);++page){
    if(key=="Drift"){
       auto m=w->module;
       m->params[307].setValue(page);
       if(page==5){
          int degrees[]={1,6,4,5};
          for(int k=0;k<4;k++){m->params[310+k].setValue(k<2?1:2);m->params[318+k].setValue(2);m->params[326+k].setValue(degrees[k]);}
          m->params[334].setValue(1);m->params[342].setValue(2);
       }
       if(page==3){
          auto click=[&](float x,float y){ widget::Widget::ButtonEvent e{};widget::EventContext c;
            e.context=&c;e.button=0;e.action=1;e.pos={430+(x-207)*397/237,75+(y-47)*276/304};w->onButton(e);};
          tick();
          for(int k=3;k>=0;k--){m->params[5].setValue(120-4*k);engine->stepBlock(64);click(266,269);click(266+116*(k%2),119+38*(k/2));engine->stepBlock(64);}
          click(382,119);
       }
    }
    for(bool dark:{false,true}){
      settings::preferDarkPanels=dark;tick();
      std::string file="draw/"+key+(key=="Drift"?std::to_string(page):"")+(dark?"-dark":"-light");
      panel(w,file);
      if(dark){auto root=layout(w);json_dump_file(root,(file+".json").c_str(),JSON_INDENT(2));json_decref(root);}
    }
  }
  w->hide();
 }
 // Handles depend on Rack's font loading order, including fallback fonts.
 std::ofstream fonts("draw/fonts.tsv");
 auto writeFont = [&](const char* name, std::shared_ptr<window::Font> font) {
    if (!font || font->handle < 0) throw std::runtime_error(name);
    fonts << font->handle << "\t" << name << "\n";
 };
 writeFont("DejaVuSans", APP->window->uiFont);
 for (const char* name : {"Nunito-Bold", "ShareTechMono-Regular", "DSEG7ClassicMini-Regular"})
    writeFont(name, APP->window->loadFont(asset::system(std::string("res/fonts/")+name+".ttf")));
 auto plugin = scene->rack->getModules().front()->getModel()->plugin;
 writeFont("Oxanium-SemiBold", APP->window->loadFont(asset::plugin(plugin, "res/brand/Oxanium-SemiBold.ttf")));
 fonts.close();
 fprintf(stderr,"DONE\n");
 delete ctx;contextSet(nullptr);window::destroy();ui::destroy();library::destroy();midi::destroy();audio::destroy();plugin::destroy();network::destroy();settings::destroy();logger::destroy();
}
