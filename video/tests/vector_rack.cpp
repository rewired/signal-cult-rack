// Build only via the build/vector-probe.dll target. Drive native panels in a private Rack profile.
#define SC_VECTOR_PROBE
#include "../src/plugin.cpp"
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

void captureVectorPanel(ModuleWidget* panel, std::string name) {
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
	try {
		ScopedGlState guard;
		auto* rack = APP->scene->rack;
		auto* shape = dynamic_cast<VectorShapePanel*>(rack->getModule(1));
		auto* array = dynamic_cast<VectorArrayPanel*>(rack->getModule(2));
		auto* transform = dynamic_cast<VectorTransformPanel*>(rack->getModule(3));
		auto* render = dynamic_cast<VectorRenderPanel*>(rack->getModule(4));
		requireVector(shape && array && transform && render,"Module lookup");
		auto* m = static_cast<VectorTransform*>(transform->module);
		auto* toggle = transform->getFirstDescendantOfType<sc::ui::AttributeSwitch>();
		requireVector(toggle,"Missing ATTR switch");
		RenderContext ctx(preview->program, APP->window->getFrameTime()+100+frame);
		if (frame == 20) {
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
			OfflineLinks links{{array->getInput(6),{shape,0}}, {transform->getInput(6),{array,0}},
				{render->getInput(4),{transform,0}}, {getInput(0),{render,0}}};
			ctx.offline = &links;
			shape->cache = {};
			ctx.time++;
			const auto replay = preview->readSource(ctx);
			requireVector(replay.version!=live.version && pixelsOf(replay)==data,"Offline mismatch");
			links.erase(array->getInput(6));
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"Unplugged input retained scene");
			links[array->getInput(6)]={shape,0};
			ctx.time++;
			requireVector(pixelsOf(preview->readSource(ctx))==data,"Reconnect mismatch");
			links[getInput(0)]={shape,0};
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"VEC reached Monitor");
			links[getInput(0)]={render,0};
			links[array->getInput(6)]={transform,0};
			ctx.time++;
			requireVector(preview->readSource(ctx).error,"Loop accepted");
			links[array->getInput(6)]={shape,0};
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
		if (frame == 24) {
			requireVector(transform->render(ctx,0).version==array->render(ctx,0).version,"Reset pass-through");
			APP->engine->removeCable(cv);
			cv->inputId=0;
			APP->engine->addCable(cv);
			return;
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
