// Build only via the build/vector-probe.dll target. Drive native panels in a private Rack profile.
#define SC_VECTOR_PROBE
#include "../src/plugin.cpp"
#include "test_routes.hpp"
#include <fstream>
#include <stdexcept>

namespace video {
namespace {
struct TestVoltage : engine::Module {
	TestVoltage() { config(0,0,1,0); }
	void process(const ProcessArgs&) override { outputs[0].setVoltage(2.5f); }
};
void requireVector(bool ok, const char* message) {
	if (!ok) throw std::runtime_error(message);
}

std::vector<unsigned char> pixelsOf(const Frame& frame) {
	requireVector(frame.texture.id, frame.error ? frame.error : "No texture");
	const Size dim = frame.texture.size;
	std::vector<unsigned char> pixels(dim.width*dim.height*4);
	glBindTexture(GL_TEXTURE_2D, frame.texture.id);
	glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
	return pixels;
}

#include "shader_rack.inc"
#include "ascend_rack.inc"

void captureVectorPanel(widget::Widget* panel, std::string name) {
	const bool monitor = dynamic_cast<MonitorPanel*>(panel) != nullptr;
	auto* vg = monitor ? APP->window->vg : APP->window->fbVg;
	const int w = int(panel->box.size.x)*2;
	auto* fb = nvgluCreateFramebuffer(vg,w,760,0);
	requireVector(fb,"Panel allocation");
	nvgluBindFramebuffer(fb);
	glViewport(0,0,w,760);
	glClearColor(0,0,0,0);
	glClear(GL_COLOR_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
	nvgBeginFrame(vg,w/2,380,2);
	widget::Widget::DrawArgs args{};
	args.vg = vg;
	args.clipBox = math::Rect({},panel->box.size);
	args.fb = monitor ? nullptr : fb;
	panel->draw(args);
	panel->drawLayer(args,1);
	nvgEndFrame(vg);
	nvgluBindFramebuffer(fb);
	std::vector<char> data(w*760*4);
	glReadPixels(0,0,w,760,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
	std::ofstream(asset::user(name+".rgba"),std::ios::binary).write(data.data(),data.size());
	nvgluBindFramebuffer(nullptr);
	nvgluDeleteFramebuffer(fb);
}

std::string svgMarkup(const std::string& body) {
	return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"+body+"</svg>";
}

void checkSvgPixels(VectorSvgPanel* source, VectorRenderPanel* render, RenderContext ctx, std::ostream& log) {
	auto* m = static_cast<VectorSvg*>(source->module);
	auto* raster = static_cast<VectorRender*>(render->module);
	const auto initial = m->getDoc();
	requireVector(initial.morphFrames.size() == 1, "Embedded SVG keyframes missing");
	requireVector(m->baseId(5)==10 && m->influenceId(5)==11 && m->cvId(5)==5, "SVG native control IDs");
	const auto sample = [](const std::vector<unsigned char>& pixels, Size dim, double x, double y, int channel) {
		return pixels[(size_t(dim.height*y)*dim.width+size_t(dim.width*x))*4+channel];
	};
	const auto draw = [&](int output) {
		ctx.time += 1.;
		return render->render(ctx, output);
	};
	m->params[m->baseId(5)].setValue(0.f);
	auto live = draw(0);
	auto pixels = pixelsOf(live);
	auto size = live.texture.size;
	requireVector(sample(pixels,size,.38,.5,0)>sample(pixels,size,.38,.5,2) &&
		sample(pixels,size,.62,.5,2)>sample(pixels,size,.62,.5,0), "Linear gradient pixels");
	const auto alphaLeft=sample(pixels,size,.38,.5,3), alphaRight=sample(pixels,size,.62,.5,3);
	requireVector(alphaLeft>alphaRight+20 && alphaRight>0 && alphaLeft<128, "Gradient stop and fill alpha");
	auto mask = pixelsOf(draw(1));
	requireVector(std::abs(int(sample(mask,size,.38,.5,0))-int(alphaLeft))<=1, "Gradient mask alpha");
	log << "SVG linear gradient, opacity and MASK pass" << std::endl;

	// Each live input value is reconstructed from the serialized patch, then
	// rendered by the normal detached replay evaluator in reverse outlet order.
	for (float morph : {0.f, .25f, .5f, 1.f, .25f}) {
		m->params[m->baseId(5)].setValue(morph);
		VectorSvg copy;
		VectorRender renderCopy;
		auto* saved = m->dataToJson();
		requireVector(!json_object_get(saved,"basePath") && !json_object_get(saved,"folderPath") && !json_object_get(saved,"targetPath"), "Nonportable path saved");
		copy.dataFromJson(saved);
		json_decref(saved);
		for (size_t i=0;i<m->params.size();++i) copy.params[i].setValue(m->params[i].getValue());
		for (size_t i=0;i<raster->params.size();++i) renderCopy.params[i].setValue(raster->params[i].getValue());
		copy.replayId=101; renderCopy.replayId=102;
		auto svgEval=performance::makeModuleEvaluator(&copy);
		auto renderEval=performance::makeModuleEvaluator(&renderCopy);
		requireVector(svgEval && renderEval,"SVG replay evaluators");
		ReplayRoutes routes;
		routes.nodes={{101,svgEval.get()},{102,renderEval.get()}};
		requireVector(routes.graph.connect({102,renderCopy.scenePort()},{101,0}),"SVG replay route");
		RenderContext offline(ctx.program,ctx.time);
		offline.format=ctx.format; offline.offline=&routes; offline.time=ctx.time;
		const std::vector<int> outputs = morph==.5f ? std::vector<int>{3,2,1,0} : std::vector<int>{2,1,0};
		for(int output : outputs) {
			const auto replay=pixelsOf(renderEval->render(offline,output));
			requireVector(replay==pixelsOf(draw(output)),"SVG live / detached replay pixels");
		}
		routes.graph.disconnect({102,renderCopy.scenePort()});
		offline.time+=1.;
		requireVector(!renderEval->render(offline,0).texture.id,"Disconnected SVG replay route");
	}
	log << "SVG all keyframes, reverse seek, save/reload and live/replay pixel equality" << std::endl;

	SvgDoc doc;
	doc.svg=svgMarkup("<defs><radialGradient id='g'><stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue'/></radialGradient></defs><circle cx='50' cy='50' r='40' fill='url(#g)'/>");
	m->setDoc(doc);
	pixels=pixelsOf(draw(0));
	requireVector(sample(pixels,size,.5,.5,0)>230 && sample(pixels,size,.68,.5,2)>sample(pixels,size,.68,.5,0),"Radial gradient pixels");
	doc.svg=svgMarkup("<defs><linearGradient id='g'><stop offset='0' stop-color='red'/><stop offset='.5' stop-color='red'/><stop offset='.5' stop-color='blue' stop-opacity='0'/><stop offset='1' stop-color='blue' stop-opacity='0'/></linearGradient></defs><rect x='10' y='10' width='80' height='80' fill='url(#g)'/>");
	m->setDoc(doc);
	const auto ids=pixelsOf(draw(2));
	requireVector(sample(ids,size,.38,.5,0)==255 && sample(ids,size,.62,.5,0)==0,"Transparent gradient ID pass");
	doc.keepColors=false; m->setDoc(doc);
	pixels=pixelsOf(draw(0));
	requireVector(sample(pixels,size,.38,.5,0)==255 && sample(pixels,size,.38,.5,1)==255 &&
		sample(pixels,size,.62,.5,3)==0,"White gradient transparency");
	doc.keepColors=true;
	doc.svg=svgMarkup("<defs><linearGradient id='g' gradientUnits='userSpaceOnUse' x1='10' y1='50' x2='90' y2='50'><stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue'/></linearGradient></defs><path d='M10 50L90 50' fill='none' stroke='url(#g)' stroke-width='8' stroke-opacity='.5'/>");
	m->setDoc(doc);
	pixels=pixelsOf(draw(0));
	requireVector(sample(pixels,size,.38,.5,0)>sample(pixels,size,.38,.5,2) &&
		sample(pixels,size,.62,.5,2)>sample(pixels,size,.62,.5,0) &&
		sample(pixels,size,.5,.7,3)==0 && std::abs(int(sample(pixels,size,.5,.5,3))-127)<=1,"Gradient stroke pixels and opacity");
	log << "SVG radial gradient, hard stops, gradient ID pass and Colors White" << std::endl;

	doc.keepColors=true;
	doc.svg=svgMarkup("<path d='M10 10L90 10L50 90' fill='red'/>");
	m->setDoc(doc);
	const auto open=pixelsOf(draw(0));
	requireVector(sample(open,size,.5,.5,0)>230 && sample(open,size,.5,.5,3)>230,"Open SVG fill disappeared");
	doc.morphFrames={{"bad",svgMarkup("<path d='M10 10L90 10L50 90' stroke='black' stroke-width='3e38'/>")}};
	m->setDoc(doc);
	requireVector(pixelsOf(draw(0))==open && !m->getError().empty(),"SVG invalid target static fallback");
	requireVector(pixelsOf(draw(0))==open,"SVG invalid target cached fallback");
	log << "SVG open fill and malformed target fallback" << std::endl;

	// A real property undo restores the file binding, not only the markup.
	const auto diskA=asset::user("source-a.svg"), diskB=asset::user("source-b.svg");
	std::ofstream(diskA)<<initial.svg;
	std::ofstream(diskB)<<doc.svg;
	requireVector(VectorSvgPanel::load(m,diskA,SvgFileLoader::source),"Load first SVG");
	const auto boundA=m->getDoc();
	requireVector(VectorSvgPanel::load(m,diskB,SvgFileLoader::source),"Load second SVG");
	APP->history->undo();
	requireVector(m->getDoc()==boundA,"SVG history lost file binding");
	VectorSvgPanel::reload(m);
	requireVector(m->getDoc()==boundA,"Reload after SVG undo");
	APP->history->redo();
	requireVector(m->getDoc().basePath==diskB,"SVG redo binding");
	m->setDoc(initial);
	m->params[m->baseId(5)].setValue(0.f);
	log << "SVG source load, undo, reload and redo" << std::endl;
}

void checkSvgPosition(VectorSvgPanel* panel, std::ostream& log) {
	auto* m = static_cast<VectorSvg*>(panel->module);
	auto check = [&](bool right) {
		panel->step();
		requireVector(m->cvRightBanks.load() == right, "SVG CV side");
		for (int i = 0; i < 6; ++i) {
			auto center = [](widget::Widget* w) { return w->box.getCenter().x; };
			requireVector(std::abs(center(panel->getInput(m->cvId(i))) - (right ? 109.f : 31.f)) < .01f,
				"SVG input position");
			for (int id : {m->baseId(i), m->influenceId(i)})
				requireVector(center(panel->getParam(id)) == (right ? 31.f : 109.f), "SVG knob position");
		}
	};
	check(false);
	m->selectCvSides(true);
	check(true);
	requireVector(panel->optimizedSides(APP->scene->rack, true), "Empty bank changed side");
	auto* data = m->toJson();
	VectorSvg copy;
	copy.model = m->model;
	copy.fromJson(data);
	requireVector(copy.cvRightBanks.load(), "SVG CV side reload");
	json_object_del(data, "cvRightBanks");
	copy.fromJson(data);
	json_decref(data);
	requireVector(!copy.cvRightBanks.load(), "SVG missing side default");
	APP->history->undo();
	check(false);
	APP->history->redo();
	check(true);
	m->selectCvSides(false);
	check(false);
	log << "SVG CV bank centers, empty bank, persistence, default, undo and redo" << std::endl;
}

void checkSvgKnobs(VectorSvgPanel* panel, bool connected) {
	auto* m=static_cast<VectorSvg*>(panel->module);
	settings::allowCursorLock=false;
	const int base=m->baseId(5), influence=m->influenceId(5);
	m->params[base].setValue(.2f); m->params[influence].setValue(0.f);
	auto drag=[&](int id) {
		auto* knob=dynamic_cast<app::Knob*>(panel->getParam(id));
		requireVector(knob && knob->isVisible(),"SVG MORPH knob missing");
		auto* quantity=m->getParamQuantity(id);
		const bool smooth=quantity->smoothEnabled;
		quantity->smoothEnabled=false;
		widget::Widget::DragStartEvent start{};start.button=GLFW_MOUSE_BUTTON_LEFT;knob->onDragStart(start);
		widget::Widget::DragMoveEvent move{};move.button=start.button;move.mouseDelta={0,-15};knob->onDragMove(move);
		widget::Widget::DragEndEvent stop{};stop.button=start.button;knob->onDragEnd(stop);
		quantity->smoothEnabled=smooth;
	};
	drag(base);
	const float saved=m->params[base].getValue();
	requireVector(saved>.2f && m->params[influence].getValue()==0.f,"Morph Base changed Influence");
	drag(influence);
	requireVector(m->params[base].getValue()==saved && m->params[influence].getValue()>0.f,"Morph Influence changed Base");
	const auto visual=m->visual(5);
	requireVector(visual.cvConnected==connected && (!connected || visual.liveNorm>visual.baseNorm),"Morph CV visual state");
	m->params[base].setValue(0.f); m->params[influence].setValue(1.f);
}
}

void MonitorPanel::checkVectors() {
	if (!module || module->id != 5 || !std::getenv("SC_VECTOR_PROBE")) return;
	static int frame = 0;
	++frame;
	if (frame == 8) APP->scene->rackScroll->setZoom(1.2f);
	if (frame >= 12 && frame <= 18) APP->scene->rackScroll->setGridOffset({-4.f,-.2f});
	if (frame < 20) return;
	static std::ofstream log(asset::user("vectors.txt"));
	static TestVoltage* voltage = nullptr;
	static engine::Cable* cv = nullptr;
	static engine::Cable* textCv = nullptr;
	try {
		ScopedGlState guard;
		auto* rack = APP->scene->rack;
		if (std::string(std::getenv("SC_VECTOR_PROBE")) == "particles") {
			using namespace particleRack;
			if (frame == 20) {
				APP->scene->rackScroll->setZoom(1.f);
				settings::preferDarkPanels = true;
			}
			if (frame == 28 || frame == 36) {
				const std::string suffix = settings::preferDarkPanels ? "-dark" : "-light";
				auto* scan = dynamic_cast<ScannerPanel*>(rack->getModule(1));
				auto* effect = dynamic_cast<GlitchPanel*>(rack->getModule(4));
				requireVector(scan && scan->reader.line.valid && effect, "Particle video input");
				for (int i = 1; i <= 4; ++i) {
					auto* panel = rack->getModule(i);
					requireVector(panel && panel->box.size.x == 270 && panel->box.size.y == 380, "Particle geometry");
					requireVector(panel->module->getNumParams() == 18, "Particle parameter count");
					captureVectorPanel(panel, panel->module->model->slug + suffix);
				}
				if (frame == 28) settings::preferDarkPanels = false;
				else {
					log << "PASS" << std::endl;
					APP->window->close();
				}
			}
			return;
		}
		auto* shape = dynamic_cast<VectorShapePanel*>(rack->getModule(1));
		auto* array = dynamic_cast<VectorArrayPanel*>(rack->getModule(2));
		auto* transform = dynamic_cast<VectorTransformPanel*>(rack->getModule(3));
		auto* render = dynamic_cast<VectorRenderPanel*>(rack->getModule(4));
		auto* text=dynamic_cast<VectorTextPanel*>(rack->getModule(6));
		if (std::string(std::getenv("SC_VECTOR_PROBE"))=="ascend") {
			auto* panel=dynamic_cast<AscendPanel*>(rack->getModule(1));
			requireVector(panel,"Ascend fixture");
			if(frame==20) {
				captureVectorPanel(panel,"ascend-dark");
				settings::preferDarkPanels=false;
				return;
			}
			if(frame<26) return;
			captureVectorPanel(panel,"ascend-light");
			RenderContext ctx(preview->program,APP->window->getFrameTime()+100);
			checkAscend(ctx,log);
			log << "PASS" << std::endl;
			APP->window->close();
			return;
		}
		if (std::string(std::getenv("SC_VECTOR_PROBE"))=="glsl") {
			checkShaderRite(rack, log);
			log << "PASS" << std::endl;
			APP->window->close();
			return;
		}
		if (std::string(std::getenv("SC_VECTOR_PROBE"))=="svg") {
			static bool darkCaptured=false;
			auto* svg=dynamic_cast<VectorSvgPanel*>(rack->getModule(1));
			requireVector(svg && render,"SVG fixture");
			auto* m=static_cast<VectorSvg*>(svg->module);
			if (frame==20) {
				RenderContext ctx(preview->program,APP->window->getFrameTime()+100);
				checkSvgPixels(svg,render,ctx,log);
				checkSvgPosition(svg,log);
				for(bool dark:{true,false}) {
					settings::preferDarkPanels=dark;
					for (bool right : {true, false}) {
						m->cvRightBanks = right;
						svg->step();
						checkSvgKnobs(svg,false);
					}
				}
				m->params[m->baseId(5)].setValue(0.f);
				m->params[m->influenceId(5)].setValue(1.f);
				voltage=new TestVoltage;
				APP->engine->addModule(voltage);
				cv=new engine::Cable;cv->outputModule=voltage;cv->outputId=0;cv->inputModule=m;cv->inputId=5;
				APP->engine->addCable(cv);
				settings::preferDarkPanels=true;
				return;
			}
			if (cv) {
				if (!m->connected[5].load() || std::abs(m->value(5)-.25f)>.001f) return;
				// ThemeFramebuffers and Rack's SVG panel update in step(). Let
				// each global theme settle for a frame before capturing it.
				for (bool right : {true, false}) {
					m->cvRightBanks = right;
					svg->step();
					checkSvgKnobs(svg,true);
				}
				svg->step();
				auto* artwork = svg->getFirstDescendantOfType<Preview>();
				requireVector(artwork, "SVG panel preview missing");
				artwork->render({2,2});
				artwork->setDirty(false);
				const auto pixels = pixelsOf(artwork->frame);
				bool colored = false;
				for (size_t i = 0; i + 3 < pixels.size() && !colored; i += 4)
					colored = pixels[i] > 32 || pixels[i + 1] > 32 || pixels[i + 2] > 32;
				requireVector(colored, "SVG panel preview is blank");
				captureVectorPanel(svg,darkCaptured?"svg-light":"svg-dark");
				if (!darkCaptured) {
					darkCaptured=true;
					settings::preferDarkPanels=false;
					return;
				}
				m->params[m->baseId(5)].setValue(.5f);
				m->params[m->influenceId(5)].setValue(-1.f);
				requireVector(std::abs(m->value(5)-.25f)<.001f,"Negative Morph Influence");
				APP->engine->removeCable(cv);delete cv;cv=nullptr;
				APP->engine->removeModule(voltage);delete voltage;voltage=nullptr;
				return;
			}
			if (m->connected[5].load()) return;
			requireVector(std::abs(m->value(5)-.5f)<.001f,"Disconnected Morph CV");
			log << "SVG panel preview, Morph CV, signed Influence and independent knob drags in Dark and Light" << std::endl;
			log << "PASS" << std::endl;
			APP->window->close();
			return;
		}
		if (std::string(std::getenv("SC_VECTOR_PROBE"))=="text") {
			requireVector(text && transform && render,"Text fixture");
			RenderContext ctx(preview->program, APP->window->getFrameTime()+100+frame);
			auto scene=transform->render(ctx,0).scene;
			requireVector(scene && scene->size()==2,"Loaded Word grouping");
			auto pixels=pixelsOf(preview->readSource(ctx));
			size_t lit=0;
			for (size_t i=3;i<pixels.size();i+=4) lit+=pixels[i]>127;
			requireVector(lit>10000 && lit<200000,"Text monitor pixels");
			preview->render({2,2});
			preview->setDirty(false);
			int width=0,height=0;
			glfwGetFramebufferSize(APP->window->win,&width,&height);
			glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
			glReadBuffer(GL_FRONT);
			std::vector<char> screen(size_t(width)*height*4);
			glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,screen.data());
			std::ofstream(asset::user("text-rack.rgba"),std::ios::binary).write(screen.data(),screen.size());
			glReadBuffer(GL_BACK);
			auto* fb=preview->getFramebuffer();
			requireVector(fb,"Missing Text framebuffer");
			nvgluBindFramebuffer(fb);
			const auto size=preview->getFramebufferSize();
			std::vector<unsigned char> display(size_t(size.x*size.y*4));
			glReadPixels(0,0,int(size.x),int(size.y),GL_RGBA,GL_UNSIGNED_BYTE,display.data());
			nvgluBindFramebuffer(nullptr);
			size_t white=0;
			for (size_t i=0;i<display.size();i+=4) white+=display[i]>127;
			requireVector(white>1000 && white<display.size()/8,"Empty Text monitor framebuffer");
			log<<"Rack "<<width<<"x"<<height<<" Monitor "<<size.x<<"x"<<size.y<<std::endl;
			std::ofstream(asset::user("text-display.rgba"),std::ios::binary)
				.write((const char*)display.data(),display.size());
			log<<"Reloaded Text -> Vector Transform -> Vector Render -> Monitor, "<<lit<<" pixels"<<std::endl;
			log<<"PASS"<<std::endl;
			APP->window->close();
			return;
		}
		requireVector(text && shape && array && transform && render,"Module lookup");
		auto* m = static_cast<VectorTransform*>(transform->module);
		auto* toggle = transform->getFirstDescendantOfType<sc::ui::AttributeSwitch>();
		requireVector(toggle,"Missing ATTR switch");
		RenderContext ctx(preview->program, APP->window->getFrameTime()+100+frame);
		auto* writer=static_cast<VectorText*>(text->module);
		auto testTextKnobs=[&](bool connected) {
			settings::allowCursorLock=false;
			auto drag=[&](int id) {
				auto* knob=dynamic_cast<app::Knob*>(text->getParam(id));
				requireVector(knob && knob->isVisible(),"Missing Text knob");
				auto* q=writer->getParamQuantity(id);
				bool smooth=q->smoothEnabled;
				q->smoothEnabled=false;
				widget::Widget::DragStartEvent start{};
				start.button=GLFW_MOUSE_BUTTON_LEFT;
				knob->onDragStart(start);
				widget::Widget::DragMoveEvent move{};
				move.button=start.button;
				move.mouseDelta={0,-15};
				knob->onDragMove(move);
				widget::Widget::DragEndEvent stop{};
				stop.button=start.button;
				knob->onDragEnd(stop);
				q->smoothEnabled=smooth;
			};
			drag(0);
			const float size=writer->params[0].getValue();
			requireVector(size>18 && writer->params[8].getValue()==0,"Base drag changed influence");
			drag(8);
			requireVector(writer->params[0].getValue()==size && writer->params[8].getValue()>0,"Influence drag changed base");
			auto state=writer->visual(0);
			requireVector(state.cvConnected==connected && (!connected || state.liveNorm>state.baseNorm),"Text CV state");
			writer->params[0].setValue(18);
			writer->params[8].setValue(0);
		};
		if (frame==26 || frame==34) {
			testTextKnobs(false);
			textCv=new engine::Cable;
			textCv->outputModule=voltage;
			textCv->outputId=0;
			textCv->inputModule=writer;
			textCv->inputId=0;
			APP->engine->addCable(textCv);
		}
		if (frame == 20) {
			auto* generator = static_cast<VectorShape*>(shape->module);
			auto* raster = static_cast<VectorRender*>(render->module);
			const bool old = std::string(std::getenv("SC_VECTOR_PROBE")) == "2.1.3";
			requireVector(generator->layout213 == old && raster->layout213 == old, "Vector layout detection");
			requireVector(render->box.size.x == (old ? 180.f : 240.f), "Vector Render width");
			requireVector(raster->scenePort() == (old ? 4 : 5) && raster->cvId(4) == (old ? 5 : 4), "VEC and DIST CV ports");
			requireVector(generator->value(3) == 5 && raster->value(4) == 64, "New control defaults");
			if (old) {
				requireVector(generator->params[generator->influenceId(1)].getValue() == .44f, "Radius Influence");
				requireVector(raster->params[raster->influenceId(3)].getValue() == -.75f, "Alpha Influence");
				for (auto* original : {shape->module, render->module}) {
					std::unique_ptr<engine::Module> copy(original->model->createModule());
					auto* saved = original->toJson();
					copy->fromJson(saved);
					json_decref(saved);
					for (size_t i = 0; i < original->params.size(); ++i) {
						const auto* before = original->paramQuantities[i];
						const auto* after = copy->paramQuantities[i];
						// Panel uppercases labels, but the reloaded copy has no widget.
						if (copy->params[i].getValue() != original->params[i].getValue()
								|| string::uppercase(after->name) != string::uppercase(before->name)
								|| after->paramId != int(i)) {
							log << original->model->slug << " param " << i << " " << before->name << "="
								<< original->params[i].getValue() << " became " << after->name << "="
								<< copy->params[i].getValue() << std::endl;
							throw std::runtime_error("Vector reload");
						}
					}
					if (auto* source = dynamic_cast<VectorShape*>(copy.get())) {
						source->params[3].setValue(1.f);
						source->volts[0].store(5.f, std::memory_order_relaxed);
						requireVector(source->value(0) == 1.f, "2.1.3 Shape CV at 5 V");
						source->volts[0].store(10.f, std::memory_order_relaxed);
						requireVector(source->value(0) == 2.f, "2.1.3 Shape CV at 10 V");
					}
				}
			}
			auto live = preview->readSource(ctx);
			const auto data = pixelsOf(live);
			const Size dim = live.texture.size;
			log << "Monitor " << dim.width << "x" << dim.height << std::endl;
			requireVector(dim == Size{1280,720},"Canvas");
			auto at = [&](int x, int y){return data[(y*1280+x)*4+3];};
			int runs = 0;
			for (int y=0;y<8;++y) {
				const int row = 45+90*y;
				for (int x=1;x<1280;++x)
					runs += at(x,row)>127 && at(x-1,row)<=127;
				for (int x=0;x<8;++x)
					requireVector(at(325+90*x,row)>250 && at(280+90*x,row)==0,"Expected grid");
			}
			log << "Grid runs " << runs << std::endl;
			requireVector(runs==64,"Expected 64 circles");
			ctx.time++;
			requireVector(live.version && preview->readSource(ctx).version==live.version,"Static frame cache");
			std::ofstream(asset::user("grid.rgba"),std::ios::binary).write((const char*)data.data(),data.size());
			const auto mask = pixelsOf(render->render(ctx,1));
			for (size_t i=0;i<mask.size();i+=4)
				requireVector(mask[i]==data[i+3] && mask[i+3]==255,"Coverage mismatch");
			TestRoutes links;
			links.connect(array->module, VectorArray::vecIn, shape, 0);
			links.connect(transform->module, VectorTransform::vecIn, array, 0);
			links.connect(render->module, raster->scenePort(), transform, 0);
			links.connect(module, 0, render, 0);
			// Verify ID (output 2) and DIST (output 3) passes on the 8x8 circle grid
			// Bottom-left OpenGL origin: top-left circle is row 0 (y=675, x=325), bottom-right is row 63 (y=45, x=955).
			const auto idPixels = pixelsOf(render->render(ctx, 2));
			requireVector(idPixels[((45+90*7)*1280+325)*4] > 0 && idPixels[(45*1280+280)*4] == 0, "ID pass object vs background");
			requireVector(idPixels[(45*1280+325+90*7)*4] > idPixels[((45+90*7)*1280+325)*4], "ID pass monotonic");
			const auto distPixels = pixelsOf(render->render(ctx, 3));
			requireVector(distPixels[(45*1280+325)*4] < 120 && distPixels[(45*1280+280)*4] > 135, "DIST pass inside vs outside");
			ctx.offline = &links;
			shape->renderer.cache = {};
			ctx.time++;
			const auto replay = preview->readSource(ctx);
			requireVector(replay.version!=live.version && pixelsOf(replay)==data,"Offline mismatch");
			links.connect(transform->module, 6, text, 0);
			auto original=writer->doc;
			auto edit=original;
			edit.text="Undo this";
			writer->edit(edit);
			APP->history->undo();
			requireVector(writer->doc==original,"Undo text");
			APP->history->redo();
			requireVector(writer->doc==edit,"Redo text");
			writer->set(original);
			auto doc=original;
			doc.text="O";
			writer->set(doc);
			ctx.time++;
			auto letter=pixelsOf(preview->readSource(ctx));
			auto coverage=pixelsOf(render->render(ctx,1));
			size_t strokes=0;
			for (int x=1;x<1280;++x) {
				size_t k=(360*1280+x)*4;
				strokes+=letter[k+3]>127 && letter[k-1]<=127;
				requireVector(letter[k+3]==coverage[k],"Glyph mask");
			}
			requireVector(strokes==2 && !letter[(360*1280+640)*4+3],"O counter");
			doc.text="SIGNAL CULT";
			writer->set(doc);
			ctx.time++;
			auto title=pixelsOf(preview->readSource(ctx));
			std::ofstream(asset::user("title.rgba"),std::ios::binary).write((const char*)title.data(),title.size());
			doc.text="ABA CD\nEF";
			for (int group=0;group<4;++group) {
				doc.group=group;
				writer->set(doc);
				ctx.time++;
				auto out=transform->render(ctx,0);
				const size_t counts[]={7,3,2,1};
				requireVector(out.scene && out.scene->size()==counts[group] && m->textSources,"Text grouping");
				requireVector(out.scene->topology().library.size()==6,"Outline reuse");
				for(auto attr:typography::attributes) requireVector(out.scene->find(attr.key),"Text column");
			}
			doc.group=1;
			m->mappings[2]={"text.word"};
			m->params[14].setValue(.2f);
			writer->set(doc);
			ctx.time++;
			auto mapped=transform->render(ctx,0).scene;
			requireVector(mapped && std::abs(mapped->world().back().b)>.1,"Word transform");
			m->mappings[2]={};
			m->params[14].setValue(0);
			auto& catalog=*text->renderer.catalog;
			catalog.poll(true);
			log<<"Fonts "<<catalog.faces.size()<<std::endl;
			requireVector(catalog.faces.size()>2 && !catalog.faces[1].axes.empty(),"Font catalog");
			doc.font=catalog.faces[1].id;
			doc.name=catalog.faces[1].name;
			writer->set(doc);
			auto saved=writer->dataToJson();
			requireVector(!json_object_get(saved,"path"),"Leaked font path");
			writer->set(original);
			writer->dataFromJson(saved);
			json_decref(saved);
			requireVector(writer->doc==doc,"Text restore");
			ctx.time++;
			auto normal=pixelsOf(preview->readSource(ctx));
			writer->params[5].setValue(100);
			ctx.time++;
			requireVector(normal!=pixelsOf(preview->readSource(ctx)),"Variable weight");
			writer->params[5].setValue(50);
			doc.font="missing";
			writer->set(doc);
			ctx.time++;
			requireVector(text->render(ctx,0).scene && writer->doc.font=="missing","Fallback identity");
			writer->set(original);
			log<<"Text holes, mask, grouping, mapping, restore, variation and fallback OK"<<std::endl;
			links.connect(transform->module, 6, array, 0);
			links.disconnect(array->module, 6);
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"Unplugged input retained scene");
			links.connect(array->module, 6, shape, 0);
			ctx.time++;
			requireVector(pixelsOf(preview->readSource(ctx))==data,"Reconnect mismatch");
			links.connect(module, 0, shape, 0);
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"VEC reached Monitor");
			links.connect(module, 0, render, 0);
			links.connect(array->module, 6, transform, 0);
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"Loop accepted");
			links.connect(array->module, 6, shape, 0);
			ctx.time++;
			ctx.format.master=99;
			ctx.format.size={640,480};
			requireVector(preview->readSource(ctx).texture.size==Size{640,480},"Master sizing");
			auto* a = static_cast<VectorArray*>(array->module);
			for (int mode : {1,2}) {
				a->params[0].setValue(mode);
				ctx.time++;
				auto scene = array->render(ctx,0).scene;
				requireVector(scene && scene->size()==8,"Line or radial count");
				requireVector((std::abs(scene->world()[0].y)>.6)==(mode==2),"Layout positions");
			}
			a->params[0].setValue(0);
			shape->module->params[0].setValue(1);
			ctx.time++;
			auto rectangles = pixelsOf(preview->readSource(ctx));
			requireVector(rectangles.size()==640*480*4,"Rectangle render");
			shape->module->params[0].setValue(2);
			m->mappings[2]={"index"};
			m->params[14].setValue(.75f);
			m->mappings[3]={"random"};
			m->params[15].setValue(.45f);
			m->params[6].setValue(.1f);
			voltage = new TestVoltage;
			APP->engine->addModule(voltage);
			cv = new engine::Cable;
			cv->inputModule=m;
			cv->outputModule=voltage;
			cv->inputId=VectorTransform::resetIn;
			cv->outputId=0;
			APP->engine->addCable(cv);
			toggle->layer->editing=true;
			log << "Mask, offline, type, cycle, master, layouts OK" << std::endl;
			return;
		}
		static FontBrowser* browser=nullptr;
		if (frame == 21) {
			browser=new FontBrowser(static_cast<VectorText*>(text->module));
			APP->scene->addChild(browser);
			browser->field->setText("Oxanium");
			browser->step();
			requireVector(browser->total>=2 && !browser->samples[0]->points.empty(),"Font search or preview");
			auto savedText=writer->doc.text;
			browser->demo->setText("Hamburg 123");
			browser->step();
			requireVector(writer->doc.text==savedText && browser->field->text=="Oxanium","Preview edited patch or search");
			for (int i=0;i<2;++i)
				requireVector(browser->samples[i]->key==browser->rows[i].id+" Hamburg 123","Stale demo text");
			for (auto size : {Vec(808,582),Vec(1460,720),Vec(2123,1469),Vec(2560,1440)}) {
				browser->fit(size);
				auto rect=browser->viewport->box;
				requireVector(rect.pos.x>0 && rect.pos.y>0 && rect.size.x>740 &&
					rect.size.x<size.x && rect.size.y<size.y && (size.x<2000 || rect.size.x>1900),"Font browser sizing");
			}
			browser->fit(browser->box.size);
			browser->field->setText("");
			browser->step();
			browser->bar->jump(std::min(258,browser->bar->limit()));
			browser->step();
			browser->moveRows(-1);
			browser->step();
			for (int k=0;k<browser->capacity && k<browser->total;++k) {
				auto* sample=browser->samples[k];
				requireVector(sample->isVisible() && sample->title==browser->rows[k].name,"Missing font after reverse scroll");
			}
			browser->hearts[0]->open();
			requireVector(browser->hearts[0]->favorite(),"Favorite not saved");
		}
		if (frame == 23) {
			int width=0,height=0;
			glfwGetFramebufferSize(APP->window->win,&width,&height);
			glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
			glReadBuffer(GL_FRONT);
			std::vector<char> screen(size_t(width)*height*4);
			glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,screen.data());
			std::ofstream(asset::user("font-browser.rgba"),std::ios::binary).write(screen.data(),screen.size());
			glReadBuffer(GL_BACK);
			log<<"Font browser "<<browser->viewport->box.size.x<<" x "<<browser->viewport->box.size.y<<std::endl;
			browser->requestDelete();
			browser=nullptr;
			log<<"History and browser previews OK"<<std::endl;
		}
		static TextEditor* editor=nullptr;
		if (frame==24) {
			editor=new TextEditor(writer);
			APP->scene->addChild(editor);
			std::string body;
			for (int i=1;i<=80;++i) body+=string::f("Line %02d    Signal Cult    Hamburg 123\n",i);
			editor->field->setText(body);
			editor->field->cursor=editor->field->selection=int(body.size());
			editor->step();
		}
		if (frame==25) {
			requireVector(editor->bar->limit()>0 && editor->bar->first==editor->bar->limit(),"Editor cursor scroll");
			editor->bar->jump(20);
		}
		if (frame==27) {
			requireVector(editor->bar->first==20,"Editor scroll position");
			int w=0,h=0;
			glfwGetFramebufferSize(APP->window->win,&w,&h);
			glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
			glReadBuffer(GL_FRONT);
			std::vector<char> image(size_t(w)*h*4);
			glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,image.data());
			std::ofstream(asset::user("text-editor.rgba"),std::ios::binary).write(image.data(),image.size());
			glReadBuffer(GL_BACK);
			editor->requestDelete();
			log<<"Scrolling and editor cursor OK"<<std::endl;
		}
		if (frame == 24) {
			requireVector(transform->render(ctx,0).version==array->render(ctx,0).version,"Reset pass-through");
			APP->engine->removeCable(cv);
			cv->inputId=0;
			APP->engine->addCable(cv);
			return;
		}
		if (frame == 27 || frame == 35) {
			testTextKnobs(true);
			APP->engine->removeCable(textCv);
			delete textCv;
			textCv=nullptr;
		}
		if (frame == 28 || frame == 36) {
			const std::string theme = settings::preferDarkPanels ? "dark" : "light";
			int width=0, height=0;
			glfwGetFramebufferSize(APP->window->win,&width,&height);
			glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
			glReadBuffer(GL_FRONT);
			std::vector<char> screen(size_t(width)*height*4);
			glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,screen.data());
			std::ofstream(asset::user("rack-"+theme+".rgba"),std::ios::binary).write(screen.data(),screen.size());
			log << "Rack " << width << "x" << height << std::endl;
			glReadBuffer(GL_BACK);
			requireVector(m->inputs[0].isConnected() && std::abs(m->offset(0)-.025f)<.001f,"CV input");
			auto data = pixelsOf(preview->readSource(ctx));
			auto scene = transform->render(ctx,0).scene;
			requireVector(scene && scene->size()==64,"Missing transform");
			auto matrices = scene->world();
			requireVector(std::abs(matrices.front().x+.775)<.001,"Shift X CV");
			requireVector(matrices.front().b<0 && matrices.back().b>0,"Rotation mapping");
			captureVectorPanel(shape,"shape-"+theme);
			captureVectorPanel(array,"array-"+theme);
			captureVectorPanel(transform,"transform-"+theme);
			captureVectorPanel(render,"render-"+theme);
			preview->render({2,2});
			preview->setDirty(false);
			requireVector(preview->frame.texture.id, "Monitor drawFramebuffer did not display video");
			auto* previewBuffer = preview->getFramebuffer();
			requireVector(previewBuffer, "Missing Monitor framebuffer");
			nvgluBindFramebuffer(previewBuffer);
			const auto size = preview->getFramebufferSize();
			std::vector<unsigned char> display(size_t(size.x*size.y*4));
			glReadPixels(0,0,int(size.x),int(size.y),GL_RGBA,GL_UNSIGNED_BYTE,display.data());
			log << "Framebuffer " << size.x << "x" << size.y << std::endl;
			std::ofstream(asset::user("display-"+theme+".rgba"),std::ios::binary)
				.write((const char*)display.data(),display.size());
			nvgluBindFramebuffer(nullptr);
			size_t lit = 0;
			for (size_t i=0; i<display.size(); i+=4) lit += display[i]>127;
			log << "Monitor lit pixels " << lit << std::endl;
			requireVector(lit>1000 && lit<display.size()/8, "Monitor preview is blank");
			captureVectorPanel(text,"text-"+theme);
			log<<theme<<" Text CV and center / ring drags OK"<<std::endl;
			captureVectorPanel(this,"monitor-"+theme);
			std::ofstream(asset::user(theme+".rgba"),std::ios::binary).write((const char*)data.data(),data.size());
			log << theme << " CV and attribute transforms OK" << std::endl;
			if (frame==28) {
				settings::preferDarkPanels = !settings::preferDarkPanels;
				toggle->layer->editing = false;
				return;
			}
			log << "PASS" << std::endl;
		} else return;
	} catch (const std::exception& e) {
		log << "FAIL " << e.what() << std::endl;
	}
	if (textCv) {
		APP->engine->removeCable(textCv);
		delete textCv;
		textCv=nullptr;
	}
	if (cv) {
		APP->engine->removeCable(cv);
		delete cv;
		APP->engine->removeModule(voltage);
		delete voltage;
		cv = nullptr;
	}
	APP->window->close();
}
} // namespace video
