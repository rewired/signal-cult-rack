// Build this translation unit instead of plugin.cpp for the isolated Rack test host.
#include "../src/plugin.cpp"
#include "test_routes.hpp"
#include <fstream>

namespace video {
namespace {
void requireTile(bool ok, const char* message) {
	if (!ok) throw std::runtime_error(message);
}

void capturePanel(MapPanel* panel, std::string name) {
	auto* vg = APP->window->fbVg;
	int w = int(panel->box.size.x) * 2;
	auto* fb = nvgluCreateFramebuffer(vg, w, 760, 0);
	requireTile(fb, "panel framebuffer");
	nvgluBindFramebuffer(fb);
	glViewport(0,0,w,760);
	glClearColor(0,0,0,0);
	glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	nvgBeginFrame(vg,w/2,380,2);
	panel->step();
	widget::Widget::DrawArgs args;
	args.vg = vg;
	args.clipBox = math::Rect(Vec(),panel->box.size);
	args.fb = fb;
	panel->draw(args);
	panel->drawLayer(args,1);
	nvgEndFrame(vg);
	nvgluBindFramebuffer(fb);
	std::vector<unsigned char> data(w*760*4);
	glReadPixels(0,0,w,760,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
	std::ofstream(asset::user(name+".rgba"),std::ios::binary).write((char*)data.data(),data.size());
	nvgluBindFramebuffer(nullptr);
	nvgluDeleteFramebuffer(fb);
}

struct TestSource : VideoNode {
	TestSource() : VideoNode(nullptr, 14, "Test") {}
	Frame renderNode(const RenderContext&, int) override { return {targets[0].texture,nullptr}; }
};

std::vector<float> readPixels(Frame f) {
	requireTile(f.texture.id && !f.error, f.error ? f.error : "missing texture");
	std::vector<float> data(f.texture.size.width * f.texture.size.height * 4);
	glBindTexture(GL_TEXTURE_2D, f.texture.id);
	glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_FLOAT,data.data());
	return data;
}

void testMaps(std::ostream& log) {
	ScopedGlState restore;
	auto makePanel = [](const char* slug) {
		auto* model = pluginInstance->getModel(slug);
		auto* module = model->createModule();
		APP->engine->addModule(module);
		return static_cast<VideoNode*>(model->createModuleWidget(module));
	};
	std::unique_ptr<VideoNode> tiles(makePanel("TileSampler")), quant(makePanel("VideoQuantizer")), noise(makePanel("Noise"));
	auto* t = static_cast<TileSampler*>(tiles->module);
	auto* q = static_cast<VideoQuantizer*>(quant->module);
	for (bool dark : {false,true}) {
		settings::preferDarkPanels = dark;
		std::string suffix = dark ? "-dark" : "-light";
		capturePanel(static_cast<MapPanel*>(tiles.get()), "TileSampler" + suffix);
		capturePanel(static_cast<MapPanel*>(quant.get()), "VideoQuantizer" + suffix);
	}
	log << "captured panels" << std::endl;
	VideoProgram shader;
	requireTile(shader.initialize(), "program init");
	RenderContext ctx(shader, 0.);
	TestRoutes links;
	ctx.offline = &links;
	ctx.format.master = 0;
	ctx.format.size = {256,64};
	TestSource src;
	requireTile(src.targets[0].resize({4,1}), "source");
	float ramp[] = {0,0,0,1, .3,.3,.3,1, .6,.6,.6,1, 1,1,1,1};
	glBindTexture(GL_TEXTURE_2D,src.targets[0].texture.id);
	glTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,1,GL_RGBA,GL_FLOAT,ramp);
	links.connect(quant->module, 0, &src, 0);
	for (int n : {2,3,4,6,8,64}) {
		q->params[0].setValue(n);
		ctx.time++;
		for (int out = 0; out < 3; ++out) {
			auto data = readPixels(quant->render(ctx,out));
			for (int i=0; i<4; ++i) {
				float k = std::min(int(ramp[i*4]*n),n-1);
				float expected = out==0 ? k/n : out==1 ? (k+1)/n : k/(n-1);
				requireTile(std::abs(data[4*i]-expected)<.001f, "quantizer range");
			}
		}
	}
	log << "quantizer ranges passed" << std::endl;
	float rgba[] = {.1,.4,.7,.9};
	glBindTexture(GL_TEXTURE_2D,src.targets[0].texture.id);
	glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_FLOAT,rgba);
	for (int channel=0; channel<6; ++channel) {
		q->params[q->CHANNEL].setValue(channel);
		ctx.time++;
		auto data = readPixels(quant->render(ctx,0));
		for (int i=0; i<3; ++i) {
			float v = channel==0 ? rgba[i] : channel==1 ? .35788f : rgba[channel-2];
			requireTile(std::abs(data[i]-std::floor(v*64)/64)<.001f, "channel selection");
		}
		requireTile(std::abs(data[3]-(channel==5 ? 1.f : .9f))<.001f,"alpha");
	}
	log << "channels and alpha passed" << std::endl;
	glBindTexture(GL_TEXTURE_2D,src.targets[0].texture.id);
	glTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,1,GL_RGBA,GL_FLOAT,ramp);
	q->params[q->CHANNEL].setValue(0);
	q->params[0].setValue(4);
	t->params[0].setValue(4);
	t->params[1].setValue(1);
	links.connect(tiles->module, t->ROTATE_MAP, quant.get(), 0);
	for (bool scale : {false,true}) {
		if (scale) links.connect(tiles->module, t->SCALE_MAP, quant.get(), 1);
		ctx.time++;
		auto data = readPixels(tiles->render(ctx,0));
		int previous = 0;
		for (int i=0; i<4; ++i) {
			float sx=0,sy=0;
			int count=0;
			for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
				if (data[(y*256+i*64+x)*4+3]<.5f) continue;
				sx+=x-31.5f; sy+=y-31.5f; count++;
			}
			log << i << " area " << count << " centroid " << sx/count << " " << sy/count << std::endl;
			requireTile(count>0 && (i%2 ? std::abs(sx) : std::abs(sy))<count*.6f, "off axis");
			requireTile((i%2 ? sy : sx)*(i<2 ? -1 : 1)>count, "wrong rotation");
			requireTile(!scale || count>previous, "scale");
			previous=count;
		}
	}
	links.connect(quant->module, 0, noise.get(), 0);
	ctx.format.size = {1280,720};
	t->params[0].setValue(16); t->params[1].setValue(9);
	ctx.time++;
	auto f = tiles->render(ctx,0);
	readPixels(f);
	std::vector<unsigned char> pixels(1280*720*4);
	glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
	std::ofstream(asset::user("noise.rgba"),std::ios::binary).write((char*)pixels.data(),pixels.size());
	log << "Noise to Quantizer to Tile Sampler passed" << std::endl;
#include "fields.inc"
#include "relief.inc"
#include "islands.inc"
}
}
}

extern "C" __declspec(dllexport) void testTiles() {
	std::ofstream log(asset::user("tiles.txt"));
	try {
		video::testMaps(log);
		log << "PASS" << std::endl;
	} catch (const std::exception& e) { log << "FAIL " << e.what() << std::endl; }
}
