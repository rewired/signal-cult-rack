// Isolated Rack host only. Compile this TU in place of plugin.cpp.
#define SC_PERF_TEST
#include "../src/media_ffmpeg.hpp"
#include "../src/plugin.cpp"
#include "test_routes.hpp"

namespace video {
using performance::check;

#include "legacy_video.inc"

static void checkPasses(std::ostream& log){
	VideoProgram shader,second;
	check(shader.initialize() && second.initialize() && shader.id==second.id,"program sharing");
	second.release();
	{
		VideoProgram transient;
		check(transient.initialize(fragmentSource, int(Pass::Key)), "temporary shader");
		glUseProgram(transient.id);
		transient.release();
		{
			ScopedGlState nested;
			glUseProgram(shader.id);
		}
		check(glGetError() == GL_NO_ERROR, "restored a deleted program");
	}
	check(glIsProgram(shader.id),"premature shader deletion");
	Size size{257,13};
	RenderTarget input,out;
	check(input.resize(size,GL_RGBA16) && out.resize(size,GL_RGBA16),"pass target");
	glViewport(0,0,size.width,size.height);
	glBindFramebuffer(GL_FRAMEBUFFER,input.fbo);
	shader.draw(Pass::Pattern,size,{},{},0,7,.21f,.31f);
	glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);
	for(auto pass:{Pass::Preview,Pass::Blend,Pass::Grade}){
		auto draw=[&](bool enabled){
			specialize=enabled;
			shader.draw(pass,size,input.texture,input.texture,0,.4f,.3f,.6f,.2f);
			std::vector<uint16_t> result(size.width*size.height*4);
			glReadPixels(0,0,size.width,size.height,GL_RGBA,GL_UNSIGNED_SHORT,result.data());
			return result;
		};
		auto reference=draw(false);
		check(reference==draw(true),"specialized shader mismatch");
	}
	for (auto pass : {Pass::Pattern, Pass::Preview, Pass::Blend, Pass::Grade}) {
		const auto& variant = shader.variants.at(pass);
		check(variant && variant->id, "variant fallback");
	}
	specialize=false;
	LiveRead live;
	std::array<float,257> row{},expected{};
	glReadPixels(0,0,257,1,GL_RED,GL_FLOAT,expected.data());
	{
		GLuint foreign = 0;
		glGenBuffers(1, &foreign);
		glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, foreign);
		glPixelStorei(GL_PACK_SKIP_ROWS, 1);
		glPixelStorei(GL_PACK_SKIP_PIXELS, 2);
		glPixelStorei(GL_PACK_ROW_LENGTH, 300);
		glPixelStorei(GL_PACK_SWAP_BYTES, GL_TRUE);
		for (bool async : {false, true}) {
			row.fill(0);
			if (async) {
				check(!live.read({257,1},GL_RED,GL_FLOAT,row.data(),sizeof(row),true),"PBO first read");
				glFinish();
			}
			check(live.read({257,1},GL_RED,GL_FLOAT,row.data(),sizeof(row),async) && row==expected,
				"foreign pack state corrupted pixels");
			GLint buffer=0, skip=0;
			glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&buffer);
			glGetIntegerv(GL_PACK_SKIP_ROWS,&skip);
			check(GLuint(buffer)==foreign && skip==1,"client state leaked");
			live.release();
		}
		glPopClientAttrib();
		glDeleteBuffers(1,&foreign);
	}
	check(!live.read({257,1},GL_RED,GL_FLOAT,row.data(),sizeof(row),true),"PBO fallback");
	glFinish();
	check(live.read({257,1},GL_RED,GL_FLOAT,row.data(),sizeof(row),true) && row==expected,"PBO pixels");
	for(bool sum:{false,true}){
		auto scan=[&](bool pair){
			RenderTarget a,b;
			check(a.resize(size,GL_RG32F)&&b.resize(size,GL_RG32F),"scan target");
			glBindFramebuffer(GL_FRAMEBUFFER,a.fbo);
			shader.draw(Pass::Pattern,size,{},{},1,5,.3f,.2f);
			pairedScan=pair;
			auto texture=runScanPrefix(shader,&a,&b,sum);
			glBindTexture(GL_TEXTURE_2D,texture.id);
			std::vector<float> result(size.width*size.height*2);
			glGetTexImage(GL_TEXTURE_2D,0,GL_RG,GL_FLOAT,result.data());
			return result;
		};
		auto reference=scan(false);
		check(reference==scan(true),"paired scan mismatch");
	}
	pairedScan=false;
	GpuMeter parent,child;
	for(int i=0;i<2;i++){
		{GpuMeter::Scope outer(&parent);GpuMeter::Scope inner(&child);}
		glFinish();
	}
	check(parent.self>=0 && parent.self<=parent.ms && child.self>=0,"GPU timing");
	check(glGetError()==GL_NO_ERROR,"GL state");
	log<<"PASS cache, variants, scan, PBO, GPU timing"<<std::endl;
}

static void checkGraph(std::ostream& log){
	VideoProgram shader;
	check(shader.initialize(),"graph shader");
	auto make=[](const char* slug){
		auto* model=pluginInstance->getModel(slug);
		return std::unique_ptr<VideoNode,performance::Export::Detached>(
			dynamic_cast<VideoNode*>(model->createModuleWidget(model->createModule())));
	};
	auto source=make("Pattern"), grade=make("Grade"), grid=make("GridRot");
	TestRoutes links;
	links.connect(grade->module, 0, source.get(), 0);
	RenderContext ctx{shader,1.};
	ctx.offline=&links;
	ctx.format.master=0;
	ctx.format.size={64,32};
	auto a=grade->render(ctx,0);
	check(a.texture.id && a.version && grade->targetBytes==64*32*8,"target accounting");
	ctx.time+=1.;
	auto b=grade->render(ctx,0);
	check(b.version==a.version,"static grade cache");
	static_cast<Pattern*>(source->module)->framePhase.store(.25f,std::memory_order_relaxed);
	ctx.time+=1.;
	auto c=grade->render(ctx,0);
	check(c.version && c.version!=b.version,"stale grade cache");
	// The output is reallocated but the history tile stays 64 x 32.
	{
		auto time = make("TimeField"), fresh = make("TimeField");
		for (auto* node : {time.get(), fresh.get()}) {
			links.connect(node->module, 0, source.get(), 0);
			node->module->params[0].setValue(1);
			node->module->params[6].setValue(.95f);
		}
		ctx.format.size = {128,64};
		ctx.time += 1./24.;
		time->module->params[TimeField::SCALE].setValue(1);
		check(time->render(ctx,0).texture.id, "Time Field history setup");
		ctx.format.size = {64,32};
		ctx.time += 1./24.;
		time->module->params[TimeField::SCALE].setValue(0);
		auto pixels = [&](VideoNode* node) {
			auto frame = node->render(ctx,0);
			check(frame.texture.id && frame.texture.size == ctx.format.size, "Time Field dimensions");
			std::vector<float> data(64*32*4);
			glBindTexture(GL_TEXTURE_2D, frame.texture.id);
			glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_FLOAT,data.data());
			return data;
		};
		check(pixels(time.get()) == pixels(fresh.get()), "Time Field read uninitialized output");
		log << "PASS Time Field resize with unchanged tile dimensions" << std::endl;
	}
	// Both branches use the same program, but different scratch dimensions.
	auto other=make("Pattern"), quarter=make("FastBlur"), half=make("FastBlur");
	auto filterA=make("Filter"), filterB=make("Filter");
	quarter->module->params[FastBlur::QUALITY].setValue(0);
	half->module->params[FastBlur::QUALITY].setValue(1);
	for(auto* node:{quarter.get(),half.get(),filterA.get()})
		links.connect(node->module, 0, source.get(), 0);
	links.connect(filterB->module, 0, other.get(), 0);
	auto renderBranches=[&]{
		ctx.time+=1.;
		ctx.format.size={64,32};
		for(auto* node:{quarter.get(),half.get(),filterA.get()})
			check(node->render(ctx,0).texture.size==ctx.format.size,"branch A output");
		ctx.format.size={96,48};
		check(filterB->render(ctx,0).texture.size==ctx.format.size,"branch B output");
	};
	renderBranches();
	auto before=stats.allocations;
	for(int i=0;i<30;i++)renderBranches();
	log<<"Mixed blur/filter allocations over 30 frames: "<<stats.allocations-before<<std::endl;
	check(stats.allocations==before,"scratch allocation churn");
	// Two equal-size nodes should hold one allocation until the last release.
	{
		auto initial=stats.bytes;
		ScratchTarget one,two,otherSide;
		auto* t=one.get({37,23},0);
		check(t && two.get({37,23},0)==t && otherSide.get({37,23},1)!=t,"scratch sharing");
		one.release();
		check(glIsTexture(t->texture.id),"premature scratch deletion");
		two.release();
		otherSide.release();
		check(stats.bytes==initial,"scratch retained after final release");
	}
	for(auto slug:{"Scatter","VectorScope"}){
		auto first=make(slug),second=make(slug);
		auto init=[](VideoNode* node){
			if(auto* scatter=dynamic_cast<ScatterPanel*>(node))return scatter->renderer.initialize();
			return static_cast<VectorScopePanel*>(node)->renderer.initialize();
		};
		auto linksBefore=stats.links;
		check(init(first.get()) && init(second.get()) && stats.links<=linksBefore+1,"duplicate shader link");
	}
	auto* g=&static_cast<GridRotPanel*>(grid.get())->renderer;
	check(g->initShader(),"Grid Rot initialization");
	for(int depth:{2,32,1,32,2,1,2}){
		check(g->remember(c.texture,depth,true),"history allocation");
		check(g->layers==depth && g->count==(depth==1?0:1),"stale history");
	}
	for(int j=0;j<31;j++)check(g->remember(c.texture,1,true),"history release");
	check(g->capacity==1 && glGetError()==GL_NO_ERROR,"idle history");
	log<<"PASS target accounting, static invalidation, Grid Rot storage"<<std::endl;
}

// Live modules are deleted before opening the take. Keep only IDs and pixels.
struct ChainFixture {
	std::vector<ModuleWidget*> panels;
	ModuleWidget* add(const char* slug,const char* external=nullptr){
		auto* model=external ? plugin::getModel(external,slug) : pluginInstance->getModel(slug);
		check(model,"Missing test module");
		auto* module=model->createModule();
		APP->engine->addModule(module);
		auto* panel=model->createModuleWidget(module);
		APP->scene->rack->addModule(panel);
		panels.push_back(panel);
		return panel;
	}
	void connect(ModuleWidget* src,PortWidget* dest,int output=0){
		auto* cable=new CableWidget;
		cable->inputPort=dest;
		cable->outputPort=src->getOutput(output);
		cable->updateCable();
		APP->scene->rack->addCable(cable);
	}
	void clear(){
		while(!panels.empty()){
			auto* panel=panels.back();
			panels.pop_back();
			panel->disconnect();
			APP->scene->rack->removeModule(panel);
			delete panel;
		}
	}
	~ChainFixture(){clear();}
};

template<typename Configure>
static std::vector<std::vector<float>> compareChain(ChainFixture& chain,PortWidget* input,
	RenderContext& ctx,size_t wires,Configure configure,std::vector<GraphOutput> probes={},bool extraOutputs=false,
	int frameCount=8,std::vector<std::vector<float>>* stages=nullptr){
	const auto nodeCount=chain.panels.size();
	const auto base=asset::user("chain-"+std::to_string(rack::random::u64()));
	const performance::fs::path file=base+".sctake", movie=base+".mkv";
	RecordingFormat fmt;
	fmt.size={64,32};
	fmt.bits=10;
	fmt.codec=RecordingCodec::Ffv1;
	ctx.format.master=0;
	ctx.format.size=fmt.size;
	auto pixels=[&](Frame image){
		check(!image.error && image.texture.id && image.texture.size==fmt.size,"chain frame");
		std::vector<float> data(size_t(fmt.size.width)*fmt.size.height*4);
		glBindTexture(GL_TEXTURE_2D,image.texture.id);
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_FLOAT,data.data());
		// glGetTexImage ignores texture swizzles. Compare the logical RGBA
		// samples of cached compact intermediates without issuing another draw.
		if(image.compactGray){
			GLint channels[4]={};
			glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_RGBA,channels);
			check(image.opaqueGray && channels[0]==GL_RED && channels[1]==GL_RED
				&& channels[2]==GL_RED && channels[3]==GL_ONE,"compact probe swizzle");
			for(size_t i=0;i<data.size();i+=4){
				data[i+1]=data[i+2]=data[i];
				data[i+3]=1.f;
			}
		}
		check(glGetError()==GL_NO_ERROR,"chain readback");
		return data;
	};
	std::vector<std::vector<float>> live;
	std::vector<std::vector<float>> intermediate;
	{
		performance::Capture take;
		take.start(static_cast<Monitor*>(input->module),input,file,{24},file.parent_path());
		check(take.rate==48000 && json_array_size(take.graph->wires)==wires,"chain capture graph");
		for(int frame=0;frame<frameCount;++frame){
			configure(frame);
			for(int sample=0;sample<2000;++sample){
				Module::ProcessArgs args{48000.f,1.f/48000,frame*2000+sample};
				for(auto* panel:chain.panels)panel->module->process(args);
				take.push(args,0,0);
				if(sample)continue;
				ctx.time=frame/24.;
				auto image=readVideo(input,ctx);
				live.push_back(pixels(image));
				const auto before=stats.passes;
				for(auto probe:probes)
					intermediate.push_back(pixels(liveNode(probe.module)->render(ctx,probe.port)));
				if(!extraOutputs)check(stats.passes==before,"live outputs were recomputed");
				const auto warmed=stats.passes;
				for(auto it=probes.rbegin();it!=probes.rend();++it)
					liveNode(it->module)->render(ctx,it->port);
				check(stats.passes==warmed,"live repeated output redrawn");
				check(readVideo(input,ctx).texture.id==image.texture.id,"chain repeated request");
			}
		}
		take.stop();
		take.join();
		if (const auto* reason = take.error.load()) throw std::runtime_error(reason);
		check(take.state==performance::Capture::State::Saved,"chain capture");
	}
	chain.clear();
	{
		performance::Export replay(file,movie,fmt);
		check(replay.nodes.size()==nodeCount,"chain node count");
		for(auto& node:replay.nodes)check(!node.panel,"chain replay created a panel");
		while(true){
			auto index=replay.frame;
			if(replay.next())break;
			if(index==replay.frame){std::this_thread::yield();continue;}
			check(pixels(replay.preview)==live.at(index),"chain live/replay mismatch");
			// Match Export::next exactly. A constant divisor can be rounded
			// differently from the take rate under fast-math.
			const double now=double(index)/replay.format.rate.fps();
			RenderContext offline{replay.shader,now};
			offline.time=now;
			offline.format=replay.project;
			offline.offline=&replay.links;
			const auto passes=stats.passes;
			for(size_t i=0;i<probes.size();++i){
				// Request in reverse order to expose accidental scratch aliasing.
				const auto slot=probes.size()-1-i;
				auto probe=probes[slot];
				auto image=replay.links.nodes.at(probe.module)->render(offline,probe.port);
				check(pixels(image)==intermediate.at(index*probes.size()+slot),"intermediate live/replay mismatch");
			}
			if(!extraOutputs)check(stats.passes==passes,"repeated channel read rendered another pass");
			const auto warmed=stats.passes;
			for(auto probe:probes)replay.links.nodes.at(probe.module)->render(offline,probe.port);
			check(stats.passes==warmed,"repeated replay output redrawn");
		}
		check(replay.frame==live.size(),"chain frame count");
	}
	performance::fs::remove(file);
	performance::fs::remove(movie);
	if(stages)*stages=std::move(intermediate);
	return live;
}

#include "pointwise.inc"
#include "mesh.inc"

static void checkToneChain(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	ChainFixture chain;
	auto* source=chain.add("ColorSource");
	auto* curvePanel=chain.add("Curves");
	auto* rampPanel=chain.add("ColorRamp");
	chain.connect(source,curvePanel->getInput(Curves::VIDEO));
	chain.connect(curvePanel,rampPanel->getInput(ColorRamp::VIDEO));
	chain.connect(source,rampPanel->getInput(ColorRamp::FIRST_STOP_COLOR));
	chain.connect(rampPanel,input);
	auto& color=*static_cast<ColorSource*>(source->module);
	auto& curves=*static_cast<Curves*>(curvePanel->module);
	auto& ramp=*static_cast<ColorRamp*>(rampPanel->module);
	curves.curves[0]={{0.f,{1.f}},{1.f,{0.f}}};
	++curves.revision;
	ramp.stops[1].value={.1f,.8f,.3f,1.f};
	++ramp.revision;
	color.params[ColorSource::RED].setValue(.2f);
	color.params[ColorSource::GREEN].setValue(.4f);
	color.params[ColorSource::BLUE].setValue(.7f);
	color.params[ColorSource::ALPHA].setValue(.75f);
	auto live=compareChain(chain,input,ctx,3,[&](int frame){
		curves.params[Curves::MIX].setValue(frame==0 || frame==2 ? 0.f : 1.f);
		ramp.params[ColorRamp::MIX].setValue(frame<2 ? 0.f : 1.f);
		ramp.params[ColorRamp::INTERPOLATION].setValue(frame==4 ? 1.f : frame==5 ? 2.f : 0.f);
		ramp.params[ColorRamp::TRANSFER].setValue(frame==6 ? 1.f : 0.f);
		if(frame==7)color.params[ColorSource::RED].setValue(.9f);
	});
	check(live[0][0]<.21f && live[1][0]>.79f,"Curves inversion missing");
	check(live[2]!=live[0] && live[3]!=live[1] && live[3]!=live[2],"chain stage skipped");
	log<<"PASS Color Source -> Curves -> Color Ramp, eight live/replay frames"<<std::endl;
}

static void checkChannelPrecision(RenderContext& ctx,std::ostream& log){
	// A normalized 16-bit intermediate must clamp 1.25 to 1 before HSV Join.
	struct FloatSource final : VideoEvaluator {
		RenderTarget target;
		Frame render(const RenderContext&,int) override { return {target.texture}; }
	} source;
	check(source.target.resize({1,1},GL_RGBA16F),"float channel fixture");
	const float rgba[]={1.25f,1.f,1.f,1.f};
	glBindTexture(GL_TEXTURE_2D,source.target.texture.id);
	glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RGBA,GL_FLOAT,rgba);
	ChannelSplit split;
	ChannelJoin join;
	split.replayId=1;
	join.replayId=2;
	join.params[ChannelModule::SPACE].setValue(2.f);
	ChannelSplitEvaluator splitter(split);
	ChannelJoinEvaluator joiner(join);
	ReplayRoutes routes;
	routes.nodes={{0,&source},{1,&splitter},{2,&joiner}};
	check(routes.graph.connect({1,0},{0,0}),"float source route");
	for(int i=0;i<4;++i)check(routes.graph.connect({2,i},{1,i}),"channel route");
	RenderContext offline{ctx.program,0.};
	offline.offline=&routes;
	offline.time=0.;
	auto image=joiner.render(offline,0);
	check(image.texture.id && image.texture.size==Size{1,1},"HSV Join frame");
	glBindTexture(GL_TEXTURE_2D,image.texture.id);
	std::array<GLushort,4> pixel{};
	glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_SHORT,pixel.data());
	check(glGetError()==GL_NO_ERROR && pixel==std::array<GLushort,4>{65535,0,0,65535},"RGBA Split to HSV Join precision");
	routes.graph.disconnect({1,0});
	offline.time+=1.;
	check(!joiner.render(offline,0).texture.id,"disconnected channel retained");
	check(routes.graph.connect({1,0},{2,0}),"channel loop fixture");
	offline.time+=1.;
	check(joiner.render(offline,0).error,"channel loop accepted");
	log<<"PASS normalized 16-bit Split to HSV Join, disconnect and cycle"<<std::endl;
}

static void checkChannelChain(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	ChainFixture chain;
	auto* source=chain.add("ColorSource");
	auto* split=chain.add("ChannelSplit");
	auto* join=chain.add("ChannelJoin");
	auto* curvePanel=chain.add("Curves");
	chain.connect(source,split->getInput(0));
	std::vector<GraphOutput> probes;
	for(int channel=0;channel<4;++channel){
		chain.connect(split,join->getInput(channel),channel);
		probes.push_back({split->module->id,channel});
	}
	probes.push_back({join->module->id,0});
	chain.connect(join,curvePanel->getInput(Curves::VIDEO));
	chain.connect(curvePanel,input);
	auto& color=*static_cast<ColorSource*>(source->module);
	auto& curves=*static_cast<Curves*>(curvePanel->module);
	curves.curves[0]={{0.f,{1.f}},{1.f,{0.f}}};
	++curves.revision;
	// Exact 16-bit fractions with four distinct components, including alpha.
	color.params[ColorSource::RED].setValue(.2f);
	color.params[ColorSource::GREEN].setValue(.4f);
	color.params[ColorSource::BLUE].setValue(.8f);
	color.params[ColorSource::ALPHA].setValue(.6f);
	auto live=compareChain(chain,input,ctx,6,[&](int frame){
		int space=frame>=4 && frame<=6 ? frame-3 : 0;
		split->module->params[ChannelModule::SPACE].setValue(space);
		join->module->params[ChannelModule::SPACE].setValue(space);
		curves.params[Curves::MIX].setValue(frame==0 ? 0.f : frame==2 ? .5f : 1.f);
		if(frame==3)color.params[ColorSource::ALPHA].setValue(0.f);
		if(frame==4)color.params[ColorSource::ALPHA].setValue(1.f);
		if(frame==7)color.params[ColorSource::RED].setValue(.9f);
	},probes);
	const float expected[]={.2f,.4f,.8f,.6f};
	for(int c=0;c<4;++c)
		check(std::abs(live[0][c]-expected[c])<.5f/65535,"RGBA round trip");
	check(live[1][0]>.79f && live[1][2]<.21f && live[1][3]==live[0][3],"channel inversion");
	check(std::abs(live[2][0]-.5f)<.001f && live[3][3]==0.f && live[7][0]<.11f,"channel automation");
	log<<"PASS Color Source -> Split -> Join -> Curves, eight frames and 40 intermediate images"<<std::endl;
}

static void checkSceneMix(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	// Only the picture chain belongs in the take. Scenes drives the real mixer parameters.
	ChainFixture controls, chain;
	auto* panel = static_cast<ScenesPanel*>(controls.add("Scenes"));
	auto& scenes = *panel->scenes();
	auto* mixer = chain.add("BlendPlus");
	using B = BlendPlus;
	auto& params = mixer->module->params;
	for (int layer = 0; layer < 2; ++layer) {
		auto* source = chain.add("ColorSource");
		source->module->params[ColorSource::RED].setValue(layer == 0);
		source->module->params[ColorSource::GREEN].setValue(0.f);
		source->module->params[ColorSource::BLUE].setValue(layer == 1);
		chain.connect(source, mixer->getInput(2 * layer));
	}
	chain.connect(mixer, input);
	int64_t sample = 0;
	auto tick = [&] {
		for (int i = 0; i < 128; ++i)
			scenes.process({48000.f, 1.f / 48000, sample++});
	};
	auto press = [&](int id) {
		scenes.params[id].setValue(1.f);
		tick();
		scenes.params[id].setValue(0.f);
		tick();
	};
	tick();
	scenes.params[Scenes::LEARN].setValue(1.f);
	panel->learnMoved();
	const int ids[] = {B::MUTE + 1, B::SOLO, B::MODE + 1, B::ROUTE + 1, 1};
	const float first[] = {1.f, 1.f, 1.f, B::GROUP_A, .25f};
	const float second[] = {0.f, 0.f, 0.f, B::MAIN, 1.f};
	for (int i = 0; i < 5; ++i) {
		params[ids[i]].setValue(first[i]);
		panel->learnMoved();
		check(panel->learnedCount() == i + 1, "Scenes did not learn Blend+ control");
		for (auto value : {first[i], second[i]}) {
			auto* control = ScenePreview::findControl(mixer, ids[i], value);
			check(control && control->box.size.x > 0 && control->box.size.y > 0, "missing Blend+ preview target");
		}
	}
	scenes.params[Scenes::LEARN].setValue(0.f);
	for (int pad = 0; pad < 2; ++pad) {
		if (pad)
			for (int i = 0; i < 5; ++i)
				params[ids[i]].setValue(second[i]);
		press(Scenes::STORE);
		press(Scenes::PAD + pad);
		scenes.serviceStore();
		tick();
	}
	auto frames = compareChain(chain, input, ctx, 2, [&](int frame) {
		int pad = (frame / 2) % 2;
		if (frame % 2 == 0)
			press(Scenes::PAD + pad);
		for (int i = 0; i < 5; ++i)
			check(params[ids[i]].getValue() == (pad ? second[i] : first[i]), "wrong Blend+ recall");
	});
	check(frames[0] != frames[2] && frames[0] == frames[4] && frames[2] == frames[6], "Scenes picture sequence");
	log << "PASS Scenes Blend+ learn, preview targets, recall and eight live/replay frames" << std::endl;
}

static void checkBlendGraph(PortWidget* input,RenderContext& ctx,std::ostream& log,bool groups){
	ChainFixture chain;
	auto solid=[&](float red,float green,float blue){
		auto* panel=chain.add("ColorSource");
		auto& params=panel->module->params;
		params[ColorSource::RED].setValue(red);
		params[ColorSource::GREEN].setValue(green);
		params[ColorSource::BLUE].setValue(blue);
		return panel;
	};
	auto* background=solid(1,0,0);
	auto* foreground=solid(0,0,1);
	auto* masks=solid(0,0,0);
	auto* split=chain.add("ChannelSplit");
	auto* shared=chain.add("Curves");
	auto* mixer=chain.add("BlendPlus");
	using B=BlendPlus;
	auto& params=mixer->module->params;
	chain.connect(background,mixer->getInput(B::CHAIN));
	chain.connect(foreground,shared->getInput(Curves::VIDEO));
	chain.connect(masks,split->getInput(0));
	for(int i=0;i<2;++i){
		chain.connect(shared,mixer->getInput(2*i));
		chain.connect(split,mixer->getInput(2*i+1),i);
	}
	chain.connect(mixer,input,B::MAIN_OUT);
	const auto id=mixer->module->id;
	std::vector<GraphOutput> probes{{shared->module->id,0},{split->module->id,0},{split->module->id,1},
		{id,B::LAYER_SEND},{id,B::LAYER_SEND+1},{id,B::DIRECT_OUT},{id,B::DIRECT_OUT+1}};
	if(groups){
		params[B::ROUTE].setValue(B::GROUP_A);
		params[B::ROUTE+1].setValue(B::GROUP_B);
		// A send may lead back into the same mixer through another outlet.
		auto insert=[&](int send,int receive){
			auto* effect=chain.add("Curves");
			auto& curves=*static_cast<Curves*>(effect->module);
			curves.curves[0]={{0.f,{1.f}},{1.f,{0.f}}};
			++curves.revision;
			chain.connect(mixer,effect->getInput(Curves::VIDEO),send);
			chain.connect(effect,mixer->getInput(receive));
			probes.push_back({effect->module->id,0});
		};
		insert(B::LAYER_SEND,B::LAYER_RETURN);
		insert(B::BUS_SEND+1,B::BUS_RETURN+1);
		for(int bus=0;bus<2;++bus){
			probes.push_back({id,B::BUS_SEND+bus});
			probes.push_back({id,B::BUS_OUT+bus});
		}
	}
	auto live=compareChain(chain,input,ctx,groups ? 11 : 7,[&](int frame){
		masks->module->params[ColorSource::RED].setValue(frame==0 ? 0.f : frame==1 ? 1.f : .5f);
		masks->module->params[ColorSource::GREEN].setValue(frame<3 ? 0.f : .75f);
		params[1].setValue(frame==4 ? .25f : 1.f);
		params[B::MODE+1].setValue(frame==4 ? 3.f : 0.f);
		params[B::MUTE+1].setValue(frame==5);
		params[B::SOLO].setValue(frame==6);
		params[B::BUS_SOLO+1].setValue(frame==7);
		params[B::BUS_OPACITY].setValue(frame==4 ? .4f : 1.f);
		if(frame==7)foreground->module->params[ColorSource::GREEN].setValue(1.f);
	},probes,true);
	if(!groups){
		check(live[0][0]==1.f && live[0][2]==0.f,"black masks did not reveal background");
		check(live[1][0]==0.f && live[1][2]==1.f,"white mask did not reveal foreground");
		check(std::abs(live[2][2]-.5f)<.001f && live[3][2]>live[2][2],"independent luminance masks");
		check(live[5]==live[2],"mute changed remaining layer");
	}else{
		check(live[1][0]==1.f && live[1][1]==1.f && live[1][2]==0.f,"layer insert missing");
		check(live[6]!=live[7],"group solo outputs identical");
	}
	log<<"PASS Blend+ "<<(groups?"groups and inserts":"shared layers and masks")<<", eight frames, "
		<<8*probes.size()<<" intermediate images"<<std::endl;
}

#include "feedback.inc"

static void checkBlendKey(PortWidget* input,RenderContext& ctx,std::ostream& log){
	ChainFixture chain;
	auto* a=chain.add("ColorSource");
	auto* b=chain.add("ColorSource");
	auto* matte=chain.add("Pattern");
	auto* key=chain.add("Key");
	auto* blend=chain.add("Blend");
	auto* secondKey=chain.add("Key");
	auto* result=chain.add("Blend");
	using B=ImageEffect<Pass::Blend>;
	chain.connect(matte,key->getInput(0));
	chain.connect(a,blend->getInput(B::image));
	chain.connect(b,blend->getInput(B::secondary));
	chain.connect(key,blend->getInput(B::mask));
	chain.connect(blend,secondKey->getInput(0));
	chain.connect(blend,result->getInput(B::image));
	chain.connect(matte,result->getInput(B::secondary));
	chain.connect(secondKey,result->getInput(B::mask));
	chain.connect(result,input);
	a->module->params[ColorSource::BLUE].setValue(0.f);
	b->module->params[ColorSource::RED].setValue(0.f);
	b->module->params[ColorSource::GREEN].setValue(.1f);
	matte->module->params[Pattern::SPEED].setValue(0.f);
	const auto before=performance::Export::panelCreations;
	auto live=compareChain(chain,input,ctx,8,[&](int i){
		key->module->params[0].setValue(.45f);
		key->module->params[1].setValue(i==2 ? .6f : .03f);
		key->module->params[2].setValue(i==1);
		blend->module->params[0].setValue(1.f);
		blend->module->params[B::swapParam].setValue(i==3);
		secondKey->module->params[0].setValue(.35f);
		secondKey->module->params[2].setValue(i==5);
		result->module->params[0].setValue(i<4 ? 0.f : .8f);
		result->module->params[B::blendModeParam].setValue(i==6 ? 2.f : i==7 ? 3.f : 0.f);
		if(i==6)matte->module->params[Pattern::SPEED].setValue(.5f);
	},{{matte->module->id,0},{key->module->id,0},{blend->module->id,0},{secondKey->module->id,0}});
	check(live[0]!=live[1] && live[0]!=live[2] && live[0]!=live[3] && live[4]!=live[5],"Blend/Key controls ineffective");
	check(performance::Export::panelCreations==before,"Blend/Key created a panel");
	log<<"PASS two Blend and Key stages, three sources, eight frames, 32 intermediate images"<<std::endl;
}

static void checkImageChain(PortWidget* input,RenderContext& ctx,std::ostream& log,bool modulated){
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* grade=chain.add("Grade");
	auto* transform=chain.add("Transform");
	auto* blur=chain.add("FastBlur");
	chain.connect(source,grade->getInput(0));
	chain.connect(grade,transform->getInput(0));
	chain.connect(transform,blur->getInput(0));
	chain.connect(blur,input);
	source->module->params[Pattern::SPEED].setValue(0.f);
	auto& g=grade->module->params;
	auto& t=transform->module->params;
	auto& b=*static_cast<FastBlur*>(blur->module);
	ModuleWidget *mask=nullptr,*field=nullptr;
	if(modulated){
		mask=chain.add("ColorSource");
		field=chain.add("ColorSource");
		chain.connect(mask,blur->getInput(1));
		chain.connect(field,blur->getInput(b.fieldPort(3)));
		auto& route=b.cv[0].field;
		route.source=3;
		route.bipolar=false;
		route.depth=.1f;
	}
	const auto panels=performance::Export::panelCreations;
	auto live=compareChain(chain,input,ctx,modulated?5:3,[&](int frame){
		// Hold the pattern still to isolate each operation, then animate all stages.
		g[4].setValue(modulated || frame>=1);
		t[0].setValue(modulated || frame>=2 ? 31.f : 0.f);
		b.params[0].setValue(3.f);
		b.params[4].setValue(modulated || frame>=3 ? 1.f : 0.f);
		if(modulated){
			b.cv[0].field.depth = frame >= 5 ? .35f : .1f;
			b.cv[0].field.invert = frame == 6;
			for(int c=0;c<3;++c){
				mask->module->params[c].setValue(frame==0 ? 0.f : frame==3 ? .5f : 1.f);
				field->module->params[c].setValue(frame>=2 ? 1.f : 0.f);
			}
		}
		if(frame>=4){
			source->module->params[Pattern::SPEED].setValue(.5f);
			g[0].setValue(.3f);
			g[1].setValue(-50.f);
			g[2].setValue(1.3f);
			g[3].setValue(1.1f);
			t[1].setValue(1.25f);
			t[2].setValue(.12f);
			t[3].setValue(-.08f);
			t[mirrorXControl].setValue(frame&1);
			t[mirrorYControl].setValue((frame>>1)&1);
			b.params[1].setValue(-.4f);
			b.params[2].setValue(45.f);
			b.params[3].setValue(frame==7 ? 8.f : 1.f);
			b.params[4].setValue(.65f);
			b.params[FastBlur::QUALITY].setValue((frame-4)%3);
		}
	},{{source->module->id,0},{grade->module->id,0},{transform->module->id,0}});
	check(performance::Export::panelCreations==panels,"image chain replay created panels");
	check(live[0]!=live[1] && live[1]!=live[2] && live[2]!=live[3],
		modulated?"blur mask or field had no effect":"grade, transform or blur had no effect");
	log<<"PASS Pattern -> Grade -> Transform -> Fast Blur"<<(modulated?" with mask and field D":"")
		<<", eight frames, 24 intermediate images"<<std::endl;
}

static void checkPattern(PortWidget* input,RenderContext& ctx,std::ostream& log){
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	chain.connect(source,input);
	auto& params=source->module->params;
	auto live=compareChain(chain,input,ctx,0,[&](int frame){
		params[Pattern::SHAPE].setValue(frame<2 ? 0.f : frame<4 ? 1.f : 2.f);
		params[Pattern::SPEED].setValue(frame<4 ? 0.f : frame<6 ? .75f : -.5f);
		if(frame==3)params[Pattern::FREQUENCY].setValue(5.f);
		if(frame==7)params[Pattern::HUE].setValue(.65f);
	});
	check(live[0]==live[1] && live[1]!=live[2] && live[2]!=live[3],"static pattern controls");
	check(live[4]!=live[5] && live[6]!=live[7],"pattern motion");
	log<<"PASS Pattern rings, stripes, grid, frequency, hue and signed speed"<<std::endl;
}

static void checkFieldOscillator(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	using O = FieldOscillator;
	struct Restore {
		bool prior = pointwise::useReference;
		~Restore() { pointwise::useReference = prior; }
	} restore;
	auto run = [&](bool reference, std::vector<std::vector<float>>& stages) {
		pointwise::useReference = reference;
		ChainFixture chain;
		auto* source = chain.add("Pattern");
		auto* osc = chain.add("FieldOscillator");
		for (int port : {O::FM, O::SYNC, O::PM, O::TABLE})
			chain.connect(source, osc->getInput(port));
		chain.connect(osc, input);
		auto& p = osc->module->params;
		return compareChain(chain, input, ctx, 4, [&](int i) {
			p[O::MODE].setValue(i / 4);
			p[O::ANGLE].setValue(-37.f);
			p[O::RATE].setValue(-.75f);
			p[O::WAVE].setValue(i % 8);
			p[O::FREQUENCY].setValue(3.125f + i);
		}, {{osc->module->id, O::SINE}, {osc->module->id, O::SQUARE},
			{osc->module->id, O::SAW}}, true, 16, &stages);
	};
	std::vector<std::vector<float>> prior, current;
	auto baseline = run(true, prior);
	auto optimized = run(false, current);
	check(baseline == optimized && prior == current, "Field Oscillator reference mismatch");
	log << "PASS Field Oscillator spatial and temporal modulation, all outputs live/replay" << std::endl;
}

static void checkBrokenFm(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	using F = BrokenFm;
	ChainFixture chain;
	auto* source = chain.add("Pattern");
	auto* modulation = chain.add("Pattern");
	auto* fm = chain.add("BrokenFM");
	auto& p = fm->module->params;
	chain.connect(source, fm->getInput(F::VIDEO));
	chain.connect(modulation, fm->getInput(F::MODULATION));
	chain.connect(fm, input);
	modulation->module->params[Pattern::SHAPE].setValue(2.f);
	std::vector<std::vector<float>> stages;
	auto live = compareChain(chain, input, ctx, 2, [&](int i) {
		p[F::MODE].setValue(i != 10);
		p[F::SOURCE].setValue(i % 5);
		p[F::RENDER].setValue(i % 2);
		p[F::ANGLE].setValue(i < 4 ? 0.f : i < 8 ? 90.f : -37.f);
		p[F::FM_DEVIATION].setValue(i == 11 ? 0.f : i % 2 ? -7.f : 4.f);
		p[F::FIRST_ADVANCED + FEEDBACK_AMOUNT].setValue(i < 2 ? 0.f : .51f);
		p[F::FEEDBACK_MODEL].setValue(i < 7 ? 1.f : 2.f);
		p[F::INJECTION].setValue(i < 3 ? 1.f : 2.f);
		p[F::FIRST_ADVANCED + PERSISTENCE].setValue(i < 4 ? 0.f : 85.f);
		p[F::MIX].setValue(i == 15 ? 0.f : i % 2 ? .65f : 1.f);
	}, {{source->module->id, 0}}, true, 16, &stages);
	check(live.front() != live[1] && live.back() == stages.back(), "Broken FM wet/dry");
	log << "PASS Broken FM live and replay, rotated scans, feedback, persistence and dry mix" << std::endl;
}

static std::vector<std::vector<float>> ruptureHistoryFrames(PortWidget* input, RenderContext& ctx, bool vary) {
	using R = RasterRupture;
	ChainFixture chain;
	auto* source = chain.add("Pattern");
	auto* mask = chain.add("Pattern");
	auto* ink = chain.add("ColorSource");
	auto* effect = chain.add("RasterRupture");
	auto& p = effect->module->params;
	chain.connect(source, effect->getInput(R::VIDEO));
	chain.connect(mask, effect->getInput(R::MASK));
	chain.connect(ink, effect->getInput(R::INK_COLOR));
	chain.connect(effect, input);
	mask->module->params[Pattern::SHAPE].setValue(2.f);
	ink->module->params[ColorSource::ALPHA].setValue(.6f);
	// Change views for a single frame, then return to the effect. History
	// must advance in the mask and source views as well.
	std::vector<std::vector<float>> stages;
	auto live = compareChain(chain, input, ctx, 3, [&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f + .2f * i);
		p[R::STYLE].setValue(i / 3 % 5);
		p[R::MASK_SOURCE].setValue(i / 5 % 3);
		p[R::MASK_CHANNEL].setValue(i % 5);
		p[R::INVERT].setValue(i % 2);
		p[R::VIEW].setValue(i % 8 == 3 ? 2 : i % 8 == 6 ? 1 : 0);
		p[R::DIRECTION].setValue(-47.f + i * 3.f);
		p[R::COPIES].setValue(1 + i % 6);
		p[R::AMOUNT].setValue(i % 4 ? .8f : 1.f);
		if (vary) {
			p[7].setValue(i % 4 ? .91f : 0.f);  // Feedback
			p[11].setValue(i % 5 ? .72f : 0.f); // Fiber
			p[16].setValue(i % 2 ? .76f : 0.f); // Dirt
		}
		p[4].setValue(i % 3 ? 0.f : .75f);  // Cross
		p[10].setValue(i % 4 ? .64f : 0.f); // Damage
		p[14].setValue(i % 5 ? .72f : 0.f); // Echo
		p[21].setValue(i % 6 ? .46f : 0.f); // Strips
	}, {{source->module->id, 0}}, true, 32, &stages);
	check(live.front() != live.back(), "static Raster Rupture output");
	// Source view writes a normalized 16-bit copy of a half-float input.
	for (size_t j = 0; j < live[3].size(); ++j)
		check(std::abs(live[3][j] - stages[3][j]) <= 1.f / 65535, "Raster Rupture source view");
	return live;
}

static void checkRuptureHistory(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	struct Restore {
		bool prior = pointwise::useReference;
		~Restore() { pointwise::useReference = prior; }
	} restore;
	for (bool vary : {false, true}) {
		pointwise::useReference = true;
		auto separate = ruptureHistoryFrames(input, ctx, vary);
		pointwise::useReference = false;
		check(separate == ruptureHistoryFrames(input, ctx, vary), "Raster Rupture combined history mismatch");
	}
	log << "PASS Raster Rupture live and replay, separate and combined history, five styles and views" << std::endl;
}

static void checkRupturePaper(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	using R = RasterRupture;
	constexpr uint64_t plane = 64 * 32 * sizeof(float);
	const auto initial = CacheReservation::allocated();
	const auto available = CacheReservation::limit - initial;
	check(available >= 4 * plane, "cache test needs space for paper and fibers");
	auto run = [&](bool reference, uint64_t expected) {
		const auto before = CacheReservation::allocated();
		pointwise::useReference = reference;
		ChainFixture chain;
		auto* source = chain.add("Pattern");
		auto* effect = chain.add("RasterRupture");
		auto& p = effect->module->params;
		chain.connect(source, effect->getInput(R::VIDEO));
		chain.connect(effect, input);
		return compareChain(chain, input, ctx, 1, [&](int i) {
			// Inspect the previous frame before changing controls.
			if (i == 3 || i == 12 || i == 15)
				check(CacheReservation::allocated() == before + expected, "wrong fiber cache charge");
			if (i == 5 || i == 9 || i == 13)
				check(CacheReservation::allocated() == before, "stale fiber cache after invalidation");
			source->module->params[Pattern::FREQUENCY].setValue(4.f + .2f * i);
			p[R::DIRECTION].setValue(i < 4 ? -15.f : 45.f);
			p[R::SEED].setValue(i < 8 ? 71.f : 203.f);
			p[ruptureEffectCount + 2 * 6 + 1].setValue(i < 12 ? 0.f : 23.f);
			p[R::DAMAGE].setValue(i == 6 ? 0.f : .8f);
			p[11].setValue(i % 2 ? .72f : 0.f); // Fiber amount is applied after sampling.
			p[ruptureEffectCount + 2 * 5 + 1].setValue(float(i)); // Independent feedback angle.
		}, {}, false, 16);
	};
	struct Restore {
		bool prior = pointwise::useReference;
		~Restore() { pointwise::useReference = prior; }
	} restore;
	auto baseline = run(true, 0);
	for (uint64_t planes : {4, 3, 2, 0, 4}) {
		CacheReservation pressure;
		const auto bytes = planes * plane;
		if (available > bytes)
			check(pressure.acquire(available - bytes), "reserve fiber cache headroom");
		check(baseline == run(false, bytes), "Raster Rupture fiber cache mismatch");
		check(CacheReservation::allocated() == CacheReservation::limit - bytes, "fiber cache leaked");
	}
	check(CacheReservation::allocated() == initial, "fiber test leaked cache budget");
	log << "PASS Raster Rupture paper and fibers, full, compact, fallback and recovery live/replay" << std::endl;
}

static void checkCacheBudget(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	const auto initial = CacheReservation::allocated();
	const auto available = CacheReservation::limit - initial;
	constexpr uint64_t gridBytes = 192 * 64 * 16;
	check(available >= gridBytes, "cache test needs space for one seed grid");
	{
		CacheReservation pressure;
		if (available > gridBytes)
			check(pressure.acquire(available - gridBytes), "reserve cache headroom");
		OptionalCacheTarget grid, paper;
		check(grid.resize({192,64}, GL_RGBA32F), "exact cache fit");
		auto id = grid.texture.id;
		check(grid.resize({192,64}, GL_RGBA32F) && grid.texture.id == id, "reuse under pressure");
		check(CacheReservation::allocated() == CacheReservation::limit, "grid charge");
		check(!paper.resize({64,32}, GL_RG32F) && !paper.texture.id, "full cache admitted paper");
		grid.release();
		check(paper.resize({64,32}, GL_RG32F), "cache did not recover");
		check(CacheReservation::allocated() == initial + available - gridBytes + 64 * 32 * 8, "paper charge");
		check(!paper.resize({3840,2160}, GL_RG32F) && !paper.texture.id, "stale cache after resize");
		check(grid.resize({192,64}, GL_RGBA32F), "resize leaked reservation");
	}
	check(CacheReservation::allocated() == initial, "cache destruction leaked reservation");

	struct Restore {
		bool prior = pointwise::useReference;
		~Restore() { pointwise::useReference = prior; }
	} restore;
	auto run = [&](bool reference) {
		pointwise::useReference = reference;
		ChainFixture chain;
		auto* noise = chain.add("Noise");
		auto* effect = chain.add("RasterRupture");
		chain.connect(noise, effect->getInput(RasterRupture::VIDEO));
		chain.connect(effect, input);
		return compareChain(chain, input, ctx, 1, [&](int i) {
			noise->module->params[Noise::TYPE].setValue(i < 8 ? 3 : 8);
			noise->module->params[7].setValue(i < 5 ? 13.f : 57.f);
			auto& p = effect->module->params;
			p[RasterRupture::DIRECTION].setValue(i < 9 ? -15.f : 45.f);
			p[RasterRupture::DAMAGE].setValue(i == 12 ? 0.f : .8f);
		}, {{noise->module->id, 0}}, true, 16);
	};
	auto baseline = run(true);
	check(baseline == run(false), "shared caches changed pixels");
	{
		CacheReservation pressure;
		check(pressure.acquire(available), "fill cache budget");
		check(baseline == run(false), "full cache fallback changed pixels");
	}
	check(baseline == run(false), "cache recovery changed pixels");
	check(CacheReservation::allocated() == initial, "graph leaked cache bytes");
	log << "PASS Noise / Raster Rupture direct, cached, full and recovered live/replay" << std::endl;
}

static std::vector<std::vector<float>> crtFrames(PortWidget* input, RenderContext& ctx, int frames) {
	using P = CrtParam;
	ChainFixture chain;
	auto* source = chain.add("Pattern");
	auto* display = chain.add("CrtSim");
	chain.connect(source, display->getInput(CrtSim::videoInput));
	chain.connect(display, input);
	auto set = [&](P param, float value) {
		display->module->params[crtIndex(param)].setValue(value);
	};
	return compareChain(chain, input, ctx, 1, [&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(3.2f + i * .12f);
		set(P::maskType, i % 12);
		set(P::noiseType, i % 10);
		set(P::noise, i % 4 ? .35f : 0.f);
		set(P::pixelEnabled, i % 3 != 0);
		set(P::pixelMix, i % 4 < 2 ? 0.f : .75f);
		set(P::pixelPattern, (i / 2) % 8);
		set(P::pixelPalette, i % 7);
		set(P::convergence, i % 3 ? .8f : 0.f);
		set(P::chromaBleed, i % 2 ? .18f : 0.f);
		set(P::chromaDelay, i % 5 ? 0.f : 1.f);
		set(P::bloom, i % 4 ? .38f : 0.f);
		set(P::bloomSpread, i % 2 ? .55f : 0.f);
		set(P::tubeGlow, i % 3 ? 0.f : .12f);
		set(P::monochrome, i % 3 ? 0.f : .6f);
		set(P::split, i % 5 ? 0.f : .33f);
		set(P::tubeEnabled, i % 7 != 2);
		set(P::outputMix, i == 11 ? 0.f : .92f);
	}, {}, false, frames);
}

static std::vector<std::vector<float>> blurTargetFrames(PortWidget* input, RenderContext& ctx, int outlet) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* sim=chain.add("ReactionDiffusion");
	auto* islands=chain.add("Islands");
	auto* blur=chain.add("FastBlur");
	chain.connect(source,sim->getInput(ReactionDiffusion::INITIAL));
	chain.connect(sim,islands->getInput(Islands::MASK));
	chain.connect(islands,blur->getInput(0),outlet);
	chain.connect(blur,input);
	sim->module->params[ReactionDiffusion::SPEED].setValue(48.f);
	islands->module->params[Islands::MIN_AREA].setValue(1.f);
	return compareChain(chain,input,ctx,3,[&](int i) {
		sim->module->params[ReactionDiffusion::CELLS].setValue(i<12 ? 48.f : 64.f);
		blur->module->params[FastBlur::QUALITY].setValue(2-i/8);
		blur->module->params[3].setValue(1+i%8);
		blur->module->params[4].setValue(i%2 ? 1.f : .65f);
	}, {},false,24);
}

static void checkBlurStorage(RenderContext ctx, int outlet) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* blur=chain.add("FastBlur");
	chain.connect(source,islands->getInput(Islands::MASK));
	chain.connect(islands,blur->getInput(0),outlet);
	blur->module->params[FastBlur::QUALITY].setValue(2);
	ctx.format.master=0;
	ctx.format.size={96,48};
	ctx.time=1.;
	auto* maps=liveNode(islands->module->id);
	auto* filter=liveNode(blur->module->id);
	auto map=maps->render(ctx,outlet);
	const bool gray=outlet!=Islands::COLOR_MAP && outlet!=Islands::UV_MAP && outlet!=Islands::CENTER_MAP;
	check(map.texture.id && map.opaqueGray==gray,"Islands channel contract");
	auto checkStorage=[&](GLint expected) {
		auto frame=maps->render(ctx,outlet);
		check(frame.texture.id && !frame.error,"missing Islands map");
		glBindTexture(GL_TEXTURE_2D,frame.texture.id);
		GLint format=0;
		glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
		check(format==expected,"unexpected Islands map storage");
		if(RenderTarget::supportsGraySampling()){
			GLint channels[4]={};
			const GLenum components[]={GL_TEXTURE_SWIZZLE_R,GL_TEXTURE_SWIZZLE_G,GL_TEXTURE_SWIZZLE_B,GL_TEXTURE_SWIZZLE_A};
			for (int i=0;i<4;++i)
				glGetTexParameteriv(GL_TEXTURE_2D,components[i],&channels[i]);
			const bool compact=format==GL_R16;
			check(channels[0]==GL_RED && channels[1]==(compact?GL_RED:GL_GREEN)
				&& channels[2]==(compact?GL_RED:GL_BLUE) && channels[3]==(compact?GL_ONE:GL_ALPHA),
				"Islands texture swizzle");
		}
	};
	checkStorage(GL_RGBA16);
	const auto before=stats.bytes;
	auto result=filter->render(ctx,0);
	check(result.texture.id && result.texture.size==ctx.format.size,"full blur target");
	// Shared scratch may already be resident. Allow one working target,
	// plus the RGBA16F output. GL 3.3 guarantees the compact formats.
	const uint64_t stride=map.opaqueGray && GLEW_VERSION_3_3 ? 2 : 8;
	check(stats.bytes-before<=96*48*(8+stride),"excess full-resolution blur targets");
	auto render=[&](GLint expected) {
		ctx.time+=1.;
		check(filter->render(ctx,0).texture.id,"missing blur result");
		checkStorage(expected);
	};
	const GLint sampled=gray && RenderTarget::supportsGraySampling() ? GL_R16 : GL_RGBA16;
	render(sampled);
	APP->engine->bypassModule(blur->module,true);
	render(GL_RGBA16);
	APP->engine->bypassModule(blur->module,false);
	auto* other=chain.add("FastBlur");
	chain.connect(islands,other->getInput(0),outlet);
	render(sampled);
	APP->engine->bypassModule(other->module,true);
	render(GL_RGBA16);
	APP->engine->bypassModule(other->module,false);
	render(sampled);
	auto* blend=chain.add("Blend");
	chain.connect(islands,blend->getInput(ImageEffect<Pass::Blend>::mask),outlet);
	render(sampled);
	auto* grade=chain.add("Grade");
	chain.connect(islands,grade->getInput(0),outlet);
	render(sampled);
	APP->engine->bypassModule(grade->module,true);
	render(GL_RGBA16);
	APP->engine->bypassModule(grade->module,false);
	for(const char* slug : {"Curves","ColorRamp"}) {
		auto* tone=chain.add(slug);
		chain.connect(islands,tone->getInput(0),outlet);
		const auto active=GLEW_VERSION_3_0 ? sampled : GL_RGBA16;
		render(active);
		// The first reader already cached this map. A later zero mix must
		// still expose full RGBA to a reader that ignores swizzles.
		tone->module->params[0].setValue(0.f);
		auto forwarded=liveNode(tone->module->id)->render(ctx,0);
		check(forwarded.texture.id && !forwarded.compactGray,"compact passthrough");
		if(active==GL_R16) {
			std::vector<uint16_t> red(96*48),rgba(4*red.size());
			glBindTexture(GL_TEXTURE_2D,maps->render(ctx,outlet).texture.id);
			glGetTexImage(GL_TEXTURE_2D,0,GL_RED,GL_UNSIGNED_SHORT,red.data());
			glBindTexture(GL_TEXTURE_2D,forwarded.texture.id);
			glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_SHORT,rgba.data());
			for(size_t i=0;i<red.size();++i)
				check(rgba[4*i]==red[i] && rgba[4*i+1]==red[i] && rgba[4*i+2]==red[i]
					&& rgba[4*i+3]==65535,"tone passthrough changed samples");
		}
		render(GL_RGBA16);
		tone->module->params[0].setValue(1.f);
		render(active);
		APP->engine->bypassModule(tone->module,true);
		render(GL_RGBA16);
		APP->engine->bypassModule(tone->module,false);
		render(active);
	}
	for(const char* slug : {"Transform","ChannelSplit","ChannelJoin"}) {
		auto* reader=chain.add(slug);
		chain.connect(islands,reader->getInput(0),outlet);
		render(GLEW_VERSION_3_0 ? sampled : GL_RGBA16);
		APP->engine->bypassModule(reader->module,true);
		render(GL_RGBA16);
		APP->engine->bypassModule(reader->module,false);
	}
	auto* mixer=chain.add("BlendPlus");
	chain.connect(islands,mixer->getInput(BlendPlus::CHAIN),outlet);
	render(GL_RGBA16);
}

// Both branches must share the same Islands outlet regardless of traversal order.
// A third, non-opted-in consumer must force RGBA even when it renders last.
static std::vector<std::vector<float>> islandFanoutFrames(PortWidget* input,RenderContext& ctx,
		int outlet,bool reverse,bool mixed) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* blur=chain.add("FastBlur");
	auto* relief=chain.add("Relief");
	auto* blend=chain.add("Blend");
	using B=ImageEffect<Pass::Blend>;
	chain.connect(source,islands->getInput(Islands::MASK));
	chain.connect(islands,blur->getInput(0),outlet);
	chain.connect(islands,blur->getInput(1),outlet);
	chain.connect(islands,relief->getInput(Relief::HEIGHT_MAP),outlet);
	chain.connect(blur,blend->getInput(reverse ? B::secondary : B::image));
	chain.connect(relief,blend->getInput(reverse ? B::image : B::secondary));
	if(mixed){
		auto* mixer=chain.add("BlendPlus");
		chain.connect(islands,mixer->getInput(BlendPlus::CHAIN),outlet);
		chain.connect(mixer,blend->getInput(B::mask));
	}
	chain.connect(blend,input);
	blur->module->params[FastBlur::QUALITY].setValue(2);
	blend->module->params[0].setValue(.5f);
	return compareChain(chain,input,ctx,mixed ? 8 : 6,[&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		islands->module->params[Islands::THRESHOLD].setValue(.35f+.1f*i);
	}, {},false,2);
}

static std::vector<std::vector<float>> islandMixerFrames(PortWidget* input,RenderContext& ctx,
		int outlet,bool reverse,bool mixed,bool emptyPeer=false) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* key=chain.add("Key");
	auto* blend=chain.add("Blend");
	using B=ImageEffect<Pass::Blend>;
	using M=BlendPlus;
	chain.connect(source,islands->getInput(Islands::MASK));
	chain.connect(islands,blend->getInput(reverse ? B::secondary : B::image),outlet);
	chain.connect(emptyPeer ? key : source,blend->getInput(reverse ? B::image : B::secondary));
	if(emptyPeer)chain.connect(blend,input);
	else {
		auto* mixer=chain.add("BlendPlus");
		chain.connect(islands,key->getInput(0),outlet);
		chain.connect(islands,blend->getInput(B::mask),outlet);
		chain.connect(islands,mixer->getInput(0),outlet);
		chain.connect(islands,mixer->getInput(1),outlet);
		chain.connect(key,mixer->getInput(2));
		chain.connect(blend,mixer->getInput(4));
		chain.connect(islands,mixer->getInput(M::LAYER_RETURN+3),outlet);
		if(mixed)chain.connect(islands,mixer->getInput(M::CHAIN),outlet);
		chain.connect(mixer,input);
		mixer->module->params[M::ROUTE].setValue(M::GROUP_A);
		mixer->module->params[M::ROUTE+1].setValue(M::GROUP_B);
		for(int i=1;i<=3;++i)mixer->module->params[i].setValue(.35f);
	}
	return compareChain(chain,input,ctx,emptyPeer ? 3 : mixed ? 11 : 10,[&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		islands->module->params[Islands::THRESHOLD].setValue(.35f+.1f*i);
		key->module->params[0].setValue(.25f+i*.25f);
		blend->module->params[0].setValue(.7f);
		blend->module->params[B::swapParam].setValue(i);
	}, {},false,2);
}

// Request Key first so that the later raw send or direct reader must
// already have influenced the storage decision for the shared outlet.
static std::vector<std::vector<float>> islandTapFrames(PortWidget* input,RenderContext& ctx,int tap,bool insert) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* key=chain.add("Key");
	auto* mixer=chain.add("BlendPlus");
	auto* blend=chain.add("Blend");
	using B=ImageEffect<Pass::Blend>;
	chain.connect(source,islands->getInput(Islands::MASK));
	chain.connect(islands,key->getInput(0),Islands::GRADIENT);
	chain.connect(islands,mixer->getInput(insert ? BlendPlus::LAYER_RETURN : 0),Islands::GRADIENT);
	chain.connect(key,blend->getInput(B::image));
	chain.connect(mixer,blend->getInput(B::secondary),tap);
	chain.connect(blend,input);
	mixer->module->params[0].setValue(1.f);
	return compareChain(chain,input,ctx,5,[&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		islands->module->params[Islands::THRESHOLD].setValue(.35f+.1f*i);
	},{{mixer->module->id,tap}},false,2);
}

enum class ToneRoute { Chain, Shared, DryCurves, DryRamp, ModStop, FixedStop };

static std::vector<std::vector<float>> islandToneFrames(PortWidget* input,RenderContext& ctx,
		int outlet,ToneRoute route) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* grade=chain.add("Grade");
	auto* curves=chain.add("Curves");
	auto* ramp=chain.add("ColorRamp");
	using R=ColorRamp;
	using B=ImageEffect<Pass::Blend>;
	chain.connect(source,islands->getInput(Islands::MASK));
	const bool stop=route==ToneRoute::ModStop || route==ToneRoute::FixedStop;
	const bool shared=!stop && route!=ToneRoute::Chain;
	if(stop)chain.connect(source,grade->getInput(0));
	else chain.connect(islands,grade->getInput(0),outlet);
	if(shared) {
		auto* blend=chain.add("Blend");
		chain.connect(islands,curves->getInput(Curves::VIDEO),outlet);
		chain.connect(islands,ramp->getInput(R::VIDEO),outlet);
		chain.connect(grade,blend->getInput(B::image));
		chain.connect(curves,blend->getInput(B::secondary));
		chain.connect(ramp,blend->getInput(B::mask));
		blend->module->params[0].setValue(.65f);
		chain.connect(blend,input);
	}
	else {
		chain.connect(grade,curves->getInput(Curves::VIDEO));
		chain.connect(curves,ramp->getInput(R::VIDEO));
		if(stop)chain.connect(islands,ramp->getInput(route==ToneRoute::ModStop ? R::STOP_COLOR : R::FIRST_STOP_COLOR+1),outlet);
		chain.connect(ramp,input);
	}
	auto& c=*static_cast<Curves*>(curves->module);
	c.curves[0]={{0.f,{1.f}},{1.f,{0.f}}};
	++c.revision;
	auto& r=*static_cast<R*>(ramp->module);
	r.stops[1].value={.9f,.2f,.4f,1.f};
	++r.revision;
	return compareChain(chain,input,ctx,shared ? 7 : stop ? 5 : 4,[&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		islands->module->params[Islands::THRESHOLD].setValue(.35f+.1f*i);
		grade->module->params[0].setValue(.1f+i*.15f);
		c.params[Curves::MIX].setValue(route==ToneRoute::DryCurves ? 0.f : .75f);
		r.params[R::MIX].setValue(route==ToneRoute::DryRamp ? 0.f : .8f);
		r.params[R::SOURCE].setValue(i ? 3.f : 0.f);
		r.params[R::TRANSFER].setValue(!stop && i);
		r.params[R::REVERSE].setValue(i);
	}, {},false,2);
}

enum class ChannelRoute { Serial, Shared, Direct, Mixed };

static std::vector<std::vector<float>> islandChannelFrames(PortWidget* input,RenderContext& ctx,
		int outlet,ChannelRoute route,int firstSpace) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* islands=chain.add("Islands");
	auto* join=chain.add("ChannelJoin");
	auto* transform=route==ChannelRoute::Direct ? nullptr : chain.add("Transform");
	auto* split=transform ? chain.add("ChannelSplit") : nullptr;
	chain.connect(source,islands->getInput(Islands::MASK));
	if(transform){
		chain.connect(islands,transform->getInput(0),outlet);
		if(route==ChannelRoute::Shared)chain.connect(islands,split->getInput(0),outlet);
		else chain.connect(transform,split->getInput(0));
	}
	for(int c=0;c<4;++c){
		auto* dest=join->getInput(c);
		if(!split || (route==ChannelRoute::Shared && c==3))chain.connect(islands,dest,outlet);
		else if(route==ChannelRoute::Shared && c==0)chain.connect(transform,dest);
		else if(route==ChannelRoute::Mixed && c==1){
			auto* mixer=chain.add("BlendPlus");
			chain.connect(split,mixer->getInput(BlendPlus::CHAIN),c);
			chain.connect(mixer,dest);
		}
		else chain.connect(split,dest,c);
	}
	chain.connect(join,input);
	return compareChain(chain,input,ctx,!split ? 5 : route==ChannelRoute::Mixed ? 8 : 7,[&](int i) {
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		islands->module->params[Islands::THRESHOLD].setValue(.35f+.1f*i);
		join->module->params[ChannelModule::SPACE].setValue(firstSpace+i);
		if(!split)return;
		split->module->params[ChannelModule::SPACE].setValue(firstSpace+i);
		auto& t=transform->module->params;
		t[0].setValue(i ? -23.f : 17.f);
		t[1].setValue(i ? 1.15f : .8f);
		t[2].setValue(.07f);
		t[3].setValue(-.12f);
		t[mirrorXControl].setValue(i);
		t[mirrorYControl].setValue(!i);
	}, {},false,2);
}

static void checkSplitStorage(RenderContext ctx) {
	ChainFixture chain;
	auto* source=chain.add("ColorSource");
	auto* split=chain.add("ChannelSplit");
	auto* join=chain.add("ChannelJoin");
	chain.connect(source,split->getInput(0));
	for(int c=0;c<4;++c)chain.connect(split,join->getInput(c),c);
	ctx.format.master=0;
	ctx.format.size={96,48};
	ctx.time=1.;
	auto* splitter=liveNode(split->module->id);
	auto* joiner=liveNode(join->module->id);
	auto verify=[&](bool mixed) {
		ctx.time+=1.;
		check(joiner->render(ctx,0).texture.id,"missing joined image");
		const auto passes=stats.passes;
		for(int c=0;c<4;++c){
			const auto frame=splitter->render(ctx,c);
			const bool compact=RenderTarget::supportsGraySampling() && !(mixed && c==1);
			glBindTexture(GL_TEXTURE_2D,frame.texture.id);
			GLint format=0;
			glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
			check(frame.opaqueGray && frame.compactGray==compact && format==(compact ? GL_R16 : GL_RGBA16),
				"Split outlet storage");
		}
		check(stats.passes==passes,"Split recomputed a shared outlet");
	};
	verify(false);
	auto* mixer=chain.add("BlendPlus");
	chain.connect(split,mixer->getInput(BlendPlus::CHAIN),1);
	verify(true);
	mixer->disconnect();
	verify(false);
}

static void checkBlurTargets(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	struct Restore {
		bool prior=pointwise::useReference;
		~Restore() { pointwise::useReference=prior; }
	} restore;
	for (int outlet=0;outlet<Islands::OUTPUTS;++outlet) {
		pointwise::useReference=true;
		auto reference=blurTargetFrames(input,ctx,outlet);
		pointwise::useReference=false;
		check(reference==blurTargetFrames(input,ctx,outlet),"Fast Blur target reuse changed pixels");
		checkBlurStorage(ctx,outlet);
	}
	for(bool mixed : {false,true})for(bool reverse : {false,true}) {
		pointwise::useReference=true;
		auto reference=islandFanoutFrames(input,ctx,Islands::GRADIENT,reverse,mixed);
		pointwise::useReference=false;
		check(reference==islandFanoutFrames(input,ctx,Islands::GRADIENT,reverse,mixed),
			"Islands fan-out changed pixels");
	}
	for(bool reverse : {false,true})for(int mode=0;mode<3;++mode) {
		pointwise::useReference=true;
		auto reference=islandMixerFrames(input,ctx,Islands::GRADIENT,reverse,mode==1,mode==2);
		pointwise::useReference=false;
		check(reference==islandMixerFrames(input,ctx,Islands::GRADIENT,reverse,mode==1,mode==2),
			"Islands mixer changed pixels");
	}
	for(int route=0;route<3;++route) {
		const int tap=route==0 ? BlendPlus::LAYER_SEND : BlendPlus::DIRECT_OUT;
		pointwise::useReference=true;
		auto reference=islandTapFrames(input,ctx,tap,route==2);
		pointwise::useReference=false;
		check(reference==islandTapFrames(input,ctx,tap,route==2),"Islands tap changed pixels");
	}
	for(auto route : {ToneRoute::Chain,ToneRoute::Shared,ToneRoute::DryCurves,
			ToneRoute::DryRamp,ToneRoute::ModStop,ToneRoute::FixedStop}) {
		pointwise::useReference=true;
		auto reference=islandToneFrames(input,ctx,Islands::GRADIENT,route);
		pointwise::useReference=false;
		check(reference==islandToneFrames(input,ctx,Islands::GRADIENT,route),"Islands tone pixels changed");
	}
	for(auto route : {ChannelRoute::Serial,ChannelRoute::Shared,ChannelRoute::Direct,ChannelRoute::Mixed}) {
		for(int space : {0,2}){
			pointwise::useReference=true;
			auto reference=islandChannelFrames(input,ctx,Islands::GRADIENT,route,space);
			pointwise::useReference=false;
			check(reference==islandChannelFrames(input,ctx,Islands::GRADIENT,route,space),
				"Transform and channel storage changed pixels");
		}
	}
	checkSplitStorage(ctx);
	log<<"PASS Islands, Transform, Split and Join in four color spaces live/replay"<<std::endl;
	log<<"PASS Islands through Grade, Curves, Color Ramp and stop inputs live/replay"<<std::endl;
	log<<"PASS Islands through Blend, Key and Blend+ with groups and empty peers"<<std::endl;
	log<<"PASS Islands shared and mixed consumers in both orders live/replay"<<std::endl;
	log<<"PASS Reaction Diffusion / Islands / Fast Blur, three scales and 1-8 passes live/replay"<<std::endl;
}

// Feed the same changing component to every image, mask and field port.
// A single non-sampling reader must keep the entire shared outlet in RGBA.
static constexpr const char* grayReaders[]={
	"Feedback","FastBlur","Warp","DistanceTransform","FlowField","Scatter","TileSampler",
	"VideoQuantizer","ReactionDiffusion","Islands","TimeField","Filter","Composite",
	"Pixelate","TransferFunction","FieldOscillator","Coordinates","DistanceField",
	"SdfBoolean","Noise","InterferenceField","ColorSynth","VectorScope","BrokenFM",
	"RasterRupture","BucketRot","CrtSim","GridRot"
};

static std::vector<std::vector<float>> grayReaderFrames(PortWidget* input,RenderContext& ctx,
		const std::string& slug,bool fallback=false) {
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* split=chain.add("ChannelSplit");
	auto* effect=chain.add(slug.c_str());
	chain.connect(source,split->getInput(0));
	size_t wires=1;
	for(auto* port:effect->getInputs()){
		if(!dynamic_cast<VideoPort*>(port))continue;
		if(fallback && slug=="Warp" && port->portId!=0)continue;
		chain.connect(split,port,0);
		++wires;
	}
	check(wires>1,"missing video inputs");
	chain.connect(effect,input);
	auto& params=effect->module->params;
	if(slug=="FlowField")params[FlowField::MODE].setValue(5.f);
	if(slug=="Warp")params[Warp::MODE].setValue(fallback ? 0.f : 1.f);
	if(slug=="ReactionDiffusion"){
		params[ReactionDiffusion::SPEED].setValue(48.f);
		params[ReactionDiffusion::DRIFT].setValue(.2f);
	}
	if(slug=="BrokenFM")params[BrokenFm::MIX].setValue(fallback ? 0.f : .75f);
	if(slug=="CrtSim"){
		params[crtIndex(CrtParam::tubeEnabled)].setValue(1.f);
		params[crtIndex(CrtParam::outputMix)].setValue(fallback ? 0.f : .75f);
	}
	if(slug=="GridRot"){
		params[17].setValue(fallback);
		params[39].setValue(0.f);
		params[40].setValue(0.f);
	}
	return compareChain(chain,input,ctx,wires,[&](int i) {
		if(i==1){
			auto previous=liveNode(split->module->id)->render(ctx,0);
			check(previous.texture.id && previous.compactGray==(!fallback && RenderTarget::supportsGraySampling()
				&& !pointwise::useReference),"shared split storage");
		}
		source->module->params[Pattern::FREQUENCY].setValue(4.f+i);
		source->module->params[Pattern::HUE].setValue(.1f+i*.2f);
	}, {},false,2);
}

// Exercise live-only readers without opening an external sharing session.
static std::vector<uint16_t> grayTerminalPixels(RenderContext ctx,Size size,bool compact) {
	ScopedGlState restore;
	ChainFixture chain;
	auto* source=chain.add("Pattern");
	auto* split=chain.add("ChannelSplit");
	auto* monitor=static_cast<MonitorPanel*>(chain.add("Monitor"));
	auto* recorder=chain.add("Recorder");
	auto* scan=static_cast<LumaProbePanel*>(chain.add("LumaProbe"));
	auto* bridge=static_cast<SplicePanel*>(chain.add("Splice"));
	chain.connect(source,split->getInput(0));
	chain.connect(split,monitor->getInput(0));
	chain.connect(split,recorder->getInput(Recorder::IMAGE));
	chain.connect(split,scan->getInput(LumaProbe::IMAGE));
	chain.connect(split,bridge->getInput(0));
	ctx.format.master=0;
	ctx.format.size=size;
	ctx.time=0.;
#ifdef SC_CHAIN_PROFILE
	chainProfileFormat=ctx.format;
#endif
	source->module->process({48000.f,1.f/48000,0});
	if(!compact)liveNode(split->module->id)->render(ctx,0);
	auto image=monitor->preview->readSource(ctx);
	check(image.texture.id && image.texture.size==size &&
		image.compactGray==(compact && RenderTarget::supportsGraySampling()),"terminal storage");
	std::vector<uint16_t> pixels;
	auto append=[&](Texture t){
		auto begin=pixels.size();
		pixels.resize(begin+size_t(t.size.width)*t.size.height*4);
		glBindTexture(GL_TEXTURE_2D,t.id);
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_SHORT,pixels.data()+begin);
		check(glGetError()==GL_NO_ERROR,"terminal readback");
	};
	RenderTarget dst;
	check(dst.resize(size,GL_RGBA16),"preview target");
	glBindFramebuffer(GL_FRAMEBUFFER,dst.fbo);
	glViewport(0,0,size.width,size.height);
	ctx.program.draw(Pass::Preview,size,image.texture);
	append(dst.texture);
	check(bridge->renderer.program.initialize() && dst.resize({1280,720},GL_RGBA16),"bridge target");
	bridge->renderer.send(dst.texture.id,readSampledVideo(bridge->renderer.getInput(0),ctx));
	check(std::string(bridge->renderer.status)=="LIVE","bridge draw");
	append(dst.texture);
	scan->sink.async=false;
	for(bool raster:{false,true}){
		scan->sink.readSignal(0.,raster);
		check(scan->sink.hadSignal,"scan frame");
		append(scan->sink.scanTarget.texture);
	}
	return pixels;
}

static void checkGrayReaders(PortWidget* input,RenderContext& ctx,std::ostream& log) {
	check(grayTerminalPixels(ctx,{96,48},false)==grayTerminalPixels(ctx,{96,48},true),"terminal pixels");
	for(auto slug:grayReaders){
		grayReaderFrames(input,ctx,slug);
		log<<"PASS shared grayscale input "<<slug<<" live/replay"<<std::endl;
	}
	for(auto slug:{"Warp","CrtSim","BrokenFM","GridRot"})
		grayReaderFrames(input,ctx,slug,true);
}

static void checkCrtSim(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	auto live = crtFrames(input, ctx, 24);
	check(live.front() != live.back(), "static CRT SIM output");
	log << "PASS CRT SIM pixel grid switches, bloom, masks and noise live/replay" << std::endl;
}

static void checkIslandMaps(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	ChainFixture chain;
	auto* source = chain.add("Pattern");
	auto* maps = chain.add("Islands");
	auto& p = maps->module->params;
	chain.connect(source, maps->getInput(Islands::MASK));
	chain.connect(maps, input, Islands::ID_MAP);
	std::vector<GraphOutput> probes;
	for (int i = 1; i < Islands::OUTPUTS; ++i)
		probes.push_back({maps->module->id, i});
	std::vector<std::vector<float>> stages;
	auto live = compareChain(chain, input, ctx, 1, [&](int i) {
		source->module->params[Pattern::SHAPE].setValue(i / 4 % 3);
		source->module->params[Pattern::FREQUENCY].setValue(3.f + .2f * i);
		p[Islands::THRESHOLD].setValue(.35f + .04f * (i % 5));
		p[Islands::MIN_AREA].setValue(i % 3 + 1);
		p[Islands::DIAGONAL].setValue((i / 2) % 2);
		p[Islands::TRACK].setValue(i % 6 != 4);
		p[Islands::INVERT].setValue(i % 7 == 6);
		p[Islands::RESET_BUTTON].setValue(i % 8 == 3);
		p[Islands::ROWS].setValue(i % 8 == 7 ? 48.f : 360.f);
		p[Islands::SEED].setValue(17 + i);
		p[Islands::WIDTH].setValue(1 + i % 4);
	}, probes, true, 12, &stages);
	check(live.front() != live.back(), "static Islands IDs");
	check(stages.size() == live.size() * probes.size(), "missing Islands maps");
	log << "PASS Islands all eight maps, live and replay, " << live.size() << " frames" << std::endl;
}

#ifdef SC_COMBINED
static void checkStrangePact(PortWidget* input, RenderContext& ctx, std::ostream& log) {
    using R = strangepact::StrangePact;
    {
        ChainFixture chain;
        auto* panel=static_cast<StrangePactPanel*>(chain.add("StrangePact"));
        auto* module=static_cast<R*>(panel->module);
        auto onGrid=[](float y){
            for(int i=0;i<8;++i)
                if(y==sc::ui::rowY(i)) return true;
            return false;
        };
        for(auto* port:panel->getInputs())
            check(onGrid(port->box.getCenter().y),"Strange Pact input off grid");
        for(int i=0;i<R::Outputs;++i){
            auto center=panel->getOutput(i)->box.getCenter();
            bool video=i>=R::Image && i<=R::MaskB;
            check(onGrid(center.y) && (!video || center.y==sc::ui::rowY(7)),
                  "Strange Pact output off grid");
            if(video)
                check(center.x==panel->getOutput(R::X+i-R::Image)->box.getCenter().x,
                      "Strange Pact video and motion columns");
        }
        check(panel->cvBanks.size()==7,"Strange Pact CV banks");
        for(bool right:{false,true}){
            module->cvRightBanks=right ? 127u : 0u;
            panel->step();
            int pairs=0;
            for(const auto& bank:panel->cvBanks){
                for(const auto& row:bank.second){
                    auto jack=row.input->box.getCenter();
                    check(jack.x==(right ? row.right : row.left),"Strange Pact jack side");
                    for(auto* part:row.controls){
                        if(!part) continue;
                        auto center=part->box.getCenter();
                        check(center.x==(right ? row.left : row.right) && center.y==jack.y,
                              "Strange Pact knob alignment");
                    }
                    ++pairs;
                }
            }
            check(pairs==28,"Strange Pact missing CV pair");
        }
        log<<"PASS Strange Pact panel grid and reversible CV banks"<<std::endl;
        auto& fx=*static_cast<R*>(panel->module);
        fx.params[R::Echoes].setValue(3);
        fx.trajectory.push(fx.core,48000);
        for(unsigned i=0;i<strangepact::EchoMemory::trail;++i)
            fx.echoes.flash[0].cells[i].store(810+81*i);
        fx.echoes.flash[0].start.store(1);
        fx.echoes.published.store(60);
        ScarPixels base,layer;
        base.refresh(fx);
        for(int id:{R::Ghosts,R::Threads,R::Bloom}){
            fx.params[id].setValue(1);
            layer.valid=false;
            layer.refresh(fx);
            check(layer.data!=base.data,"Missing recall layer");
            fx.params[id].setValue(0);
        }
        log<<"PASS Ghosts, Threads and Bloom independently change recall pixels"<<std::endl;
    }
    {
        ChainFixture chain;
        auto* panel=static_cast<StrangePactPanel*>(chain.add("StrangePact"));
        auto* m=static_cast<R*>(panel->module);
        m->params[R::Scars].setValue(1);
        m->params[R::Projection].setValue(strangepact::XY);
        chain.connect(panel,input,R::MaskA);
        auto masks=compareChain(chain,input,ctx,0,[m,panel](int i){
            if(i==1)check(!panel->evaluator.scars.texture,"Mask requested a scar texture");
            if(i==2)m->params[R::Freeze].setValue(1);
            if(i==3)m->params[R::HideScars].setValue(1);
            if(i==4)m->params[R::HideScars].setValue(0);
        },{},true,5);
        check(masks[2]==masks[3] && masks[3]==masks[4],"Scar trails affected a mask");
    }
    {
        ChainFixture chain;
        auto* panel=static_cast<StrangePactPanel*>(chain.add("StrangePact"));
        auto* m=static_cast<R*>(panel->module);
        chain.connect(panel,input,R::Image);
        auto frames=compareChain(chain,input,ctx,0,[m](int i){
            if(i==0){m->params[R::Encounter].setValue(4);m->params[R::Ghosts].setValue(1);m->params[R::Threads].setValue(1);m->params[R::Bloom].setValue(1);m->params[R::Echoes].setValue(4);m->params[R::Pact].setValue(5);m->params[R::Scars].setValue(1);m->params[R::Projection].setValue(strangepact::XY);}
            if(i==3)m->params[R::Freeze].setValue(1);
            if(i==4)m->params[R::HideScars].setValue(1);
            if(i==5)m->params[R::HideScars].setValue(0);
            if(i==6){m->params[R::Freeze].setValue(0);m->params[R::ViewMode].setValue(strangepact::Overlay);}
        },{},true,8);
        check(frames[3]!=frames[4] && frames[3]==frames[5],"Scar visibility or freeze");
        log<<"PASS Scars: XY image, masks, freeze, visibility and detached replay"<<std::endl;
    }
    for (int first : {R::Image, R::MaskB}) {
        ChainFixture chain;
        auto* panel = chain.add("StrangePact");
        auto* m = panel->module;
        auto* live=static_cast<StrangePactPanel*>(panel);
        check(!live->render(ctx,first).texture.id && !live->evaluator.program &&
              !live->evaluator.stream && live->evaluator.paths.empty(),"StrangePact idle renderer");
        chain.connect(panel, input, first);
        std::vector<std::vector<float>> outputs;
        auto frames = compareChain(chain, input, ctx, 0, [m](int frame) {
            if (frame == 2) m->params[R::Freeze].setValue(1.f);
            if (frame == 4) {
                m->params[R::Freeze].setValue(0.f);
                m->params[R::ViewMode].setValue(strangepact::Overlay);
            }
            if (frame == 6) {
                m->params[R::ViewMode].setValue(strangepact::Spatial);
                m->params[R::Visual + strangepact::Rotation].setValue(.625f);
                m->params[R::Visual + strangepact::Tilt].setValue(.25f);
            }
        }, {{m->id,R::Image},{m->id,R::MaskA},{m->id,R::MaskB}},true,8,&outputs);
        check(frames[2]==frames[3],"StrangePact changed while frozen");
        check(frames[4]!=frames[6],"StrangePact projection unchanged");
        for (int path=0;path<2;++path) {
            const auto& mask=outputs.at(4+path);
            float peak=0.f;
            for (size_t i=0;i<mask.size();i+=4) {
                check(mask[i]==mask[i+1] && mask[i]==mask[i+2] && mask[i+3]==1.f,"StrangePact mask RGBA");
                if (int((i/4)%64)/32!=path) check(mask[i]==0.f,"StrangePact dual mask crossed center");
                peak=std::max(peak,mask[i]);
            }
            check(peak>.1f,"StrangePact empty mask");
        }
    }
    {
        ChainFixture source, chain;
        auto* pattern=source.add("Pattern");
        auto* panel=static_cast<StrangePactPanel*>(chain.add("StrangePact"));
        auto* m=static_cast<R*>(panel->module);
        auto& sampler=panel->sampler;
        sampler.step(m);
        check(!sampler.revision && !sampler.target.fbo,"StrangePact idle image input");
        chain.connect(pattern,panel->getInput(R::VideoIn));
        for(int i=0;i<3;++i){
            sampler.last=-1;
            sampler.step(m);
            glFinish();
        }
        check(sampler.target.fbo && !panel->evaluator.program,"StrangePact input started trace renderer");
        check(!sampler.image,"Hidden map allocated a texture");
        check(!panel->providesVideoOutput(R::Dist) && !panel->providesVideoOutput(R::Orbit),
              "Relationship CV mistaken for video");
        auto* frame=m->fields.consume();
        check(frame && frame->revision==m->revision.load(),"StrangePact missing image");
        auto range=std::minmax_element(frame->pixels.begin(),frame->pixels.end());
        check(*range.second-*range.first>.05f,"StrangePact flat image");
        m->field=frame;
        panel->disconnect();
        sampler.step(m);
        check(!sampler.target.fbo && !sampler.revision && m->field &&
              m->field->revision!=m->revision.load(),"StrangePact stale image after disconnect");
        chain.connect(pattern,panel->getInput(R::VideoIn));
        chain.connect(panel,input,R::Image);
        // The take stores the two sampled values, not the upstream generator.
        compareChain(chain,input,ctx,0,[m](int index){
            strangepact::LumaField f;
            f.revision=m->revision.load();
            for(int i=0;i<int(f.pixels.size());++i)
                f.pixels[i]=float((i+index*17)%f.side)/(f.side-1);
            m->fields.publish(f);
        });
        log<<"PASS StrangePact image sampling, independent input demand and sampled take replay"<<std::endl;
    }
    log<<"PASS StrangePact live and detached take replay, IMAGE and two isolated masks, freeze, all views"<<std::endl;
}
#endif

static void checkReplayFamilies(PortWidget* input,RenderContext& ctx,std::ostream& log){
#ifdef SC_COMBINED
    checkStrangePact(input,ctx,log);
#endif
	// Probe intermediate textures too. A downstream filter can hide a broken input.
	auto sequence=[&](std::initializer_list<const char*> models){
		ChainFixture chain;
		std::vector<GraphOutput> probes;
		ModuleWidget* previous=nullptr;
		for(auto* model:models){
			auto* next=chain.add(model);
			if(auto* flow=dynamic_cast<FlowField*>(next->module))
				flow->params[FlowField::MODE].setValue(5.f);
			if(previous){
				chain.connect(previous,next->getInput(0));
				probes.push_back({previous->module->id,0});
			}
			previous=next;
		}
		chain.connect(previous,input);
		compareChain(chain,input,ctx,models.size()-1,[](int){},probes);
		log<<"PASS live/replay";
		for(auto* model:models)log<<" "<<model;
		log<<std::endl;
	};
	sequence({"Pattern","VideoQuantizer","TileSampler","Scatter"});
	sequence({"Pattern","Islands","FlowField","Relief"});
	// INITIAL is read only when the simulation starts.
	{
		ChainFixture chain;
		auto* seed=chain.add("Pattern");
		auto* simulation=chain.add("ReactionDiffusion");
		chain.connect(seed,simulation->getInput(ReactionDiffusion::INITIAL));
		chain.connect(simulation,input);
		compareChain(chain,input,ctx,1,[](int){},{{simulation->module->id,ReactionDiffusion::B}},true);
		log<<"PASS live/replay seeded ReactionDiffusion and B output"<<std::endl;
	}
	sequence({"Coordinates","Noise","InterferenceField","ColorSynth"});
	sequence({"FieldOscillator","TransferFunction","Pixelate","DistanceTransform"});
	sequence({"VectorScope","Filter","Composite","TimeField"});
	sequence({"Pattern","BucketRot","GridRot"});
	sequence({"Pattern","BrokenFM","RasterRupture","CrtSim"});
	{
		// The take records the CV lane, so the upstream scanner is live only.
		ChainFixture external,chain;
		auto* color=external.add("ColorSource");
		auto* scanner=static_cast<LumaProbePanel*>(external.add("LumaProbe"));
		auto* level=chain.add("LumaDrive");
		external.connect(color,scanner->getInput(LumaProbe::IMAGE));
		chain.connect(scanner,level->getInput(LumaDrive::SIGNAL),LumaProbe::CV);
		chain.connect(level,input);
		auto frames=compareChain(chain,input,ctx,0,[&](int i){
			for(int p:{ColorSource::RED,ColorSource::GREEN,ColorSource::BLUE})
				color->module->params[p].setValue(i/7.f);
			color->module->process({48000.f,1.f/48000,i});
			scanner->sink.readSignal(i/24.,false);
			check(scanner->sink.hadSignal,"scan row readback");
			for(int j=0;j<512;++j)
				scanner->module->process({48000.f,1.f/48000,i*512+j});
			// This fixture runs process() manually, including cable propagation.
			auto& cv=level->module->inputs[LumaDrive::SIGNAL];
			cv.channels=1;
			cv.setVoltage(scanner->module->outputs[LumaProbe::CV].getVoltage());
		});
		check(frames.front()[0]<.05f && frames.back()[0]>.95f,"CV brightness frozen");
		log<<"PASS scan row to captured CV to LumaDrive"<<std::endl;
	}
	{
		ChainFixture chain;
		auto* media=chain.add("Media");
		chain.connect(media,input);
		// A two-pixel, 24-bit BMP works with both native and portable decoders.
		const unsigned char bmp[]={
			'B','M',62,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,2,0,0,0,1,0,0,0,1,0,24,0,
			0,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,255,255,0,0,0,0
		};
		const auto path=asset::user("still-"+std::to_string(rack::random::u64())+".bmp");
		std::ofstream(performance::fs::u8path(path),std::ios::binary).write(reinterpret_cast<const char*>(bmp),sizeof(bmp));
		auto& player=static_cast<Media*>(media->module)->player;
		player.load(path);
		for(int i=0;i<1000 && !player.snapshot().frame;++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		check(bool(player.snapshot().frame),"load still image");
		auto frames=compareChain(chain,input,ctx,0,[](int){});
		performance::fs::remove(performance::fs::u8path(path));
		check(frames.front()[0]>frames.front()[2] && frames.back()[252]<frames.back()[254],"media colors");
		log<<"PASS live/replay Media still"<<std::endl;
	}
	for(auto* model:{"Splice","VideoReceive"}){
		ChainFixture chain;
		chain.connect(chain.add(model),input);
		bool rejected=false;
		try{
			performance::Snapshot snapshot(static_cast<Monitor*>(input->module),input,48000,{24});
		}catch(const std::runtime_error& error){
			rejected=std::string(error.what()).find("live sources")!=std::string::npos;
		}
		check(rejected,"live-only source accepted for take");
	}
	log<<"PASS live-only source diagnostics"<<std::endl;

	{
		ChainFixture chain;
		auto* a=chain.add("DistanceField");
		auto* b=chain.add("DistanceField");
		auto* op=chain.add("SdfBoolean");
		auto* warp=chain.add("Warp");
		chain.connect(a,op->getInput(0),3);
		chain.connect(b,op->getInput(1),3);
		chain.connect(op,warp->getInput(0));
		warp->module->params[Warp::MODE].setValue(1.f);
		chain.connect(b,warp->getInput(1));
		chain.connect(a,warp->getInput(Warp::Y_MAP));
		chain.connect(warp,input);
		compareChain(chain,input,ctx,5,[](int){},{{op->module->id,0},{a->module->id,0}});
		log<<"PASS live/replay DistanceField SdfBoolean Warp"<<std::endl;
	}
	for(auto* source:{"VectorShape","VectorText"}){
		ChainFixture chain;
		auto* shape=chain.add(source);
		auto* array=chain.add("VectorArray");
		auto* transform=chain.add("VectorTransform");
		auto* image=chain.add("VectorRender");
		chain.connect(shape,array->getInput(VectorArray::vecIn));
		chain.connect(array,transform->getInput(VectorTransform::vecIn));
		chain.connect(transform,image->getInput(VectorRender::vecIn));
		chain.connect(image,input);
		compareChain(chain,input,ctx,3,[](int){},{{image->module->id,1}},true);
		log<<"PASS live/replay "<<source<<" VectorArray VectorTransform VectorRender"<<std::endl;
	}
}

static void checkSignatureLocks(std::ostream& log) {
	for (auto slug : {"BrokenFM", "RasterRupture", "GridRot", "BucketRot", "CrtSim"}) {
		ChainFixture chain;
		auto* panel = chain.add(slug);
		auto* m = dynamic_cast<StyledModule*>(panel->module);
		std::map<int,float> held;
		for (auto* param : panel->getParams()) {
			auto* knob = dynamic_cast<LockableCvKnob*>(param);
			if (!knob) continue;
			const int id = knob->paramId;
			widget::EventContext ctx;
			Widget::ButtonEvent event;
			event.context = &ctx;
			event.pos = knob->getRelativeOffset(Vec(15,15), panel);
			event.action = GLFW_PRESS;
			event.button = GLFW_MOUSE_BUTTON_RIGHT;
			event.mods = GLFW_MOD_SHIFT;
			panel->onButton(event);
			check(m->parameterLocked(id), "Signature knob lock mapping");
			APP->history->undo();
			check(!m->parameterLocked(id), "Signature unlock by undo");
			APP->history->redo();
			check(m->parameterLocked(id), "Signature lock by redo");
			held[id] = m->params[id].getValue();
			engine::Input input;
			input.channels = 1;
			input.setVoltage(10.f);
			check(knob->modulation->update(.2f, input, .1f, 0.f, 1.f) == .2f, "Locked CV");
		}
		check(!held.empty(), "Expected Signature controls");
		if (auto* fx = dynamic_cast<CrtSim*>(m))
			for (auto& look : crtPresets()) fx->applyPreset(look);
		if (auto* fx = dynamic_cast<BrokenFm*>(m))
			for (auto& look : brokenFmPresets()) fx->applyPreset(&look);
		if (auto* fx = dynamic_cast<RasterRupture*>(m))
			for (auto& look : rupturePresets()) fx->applyPreset(look, true);
		if (auto* fx = dynamic_cast<GridRot*>(m))
			for (auto& look : gr::kFactoryPresets) fx->apply(look);
		if (auto* fx = dynamic_cast<BucketRot*>(m))
			for (int p = 0; p < 4; ++p)
				for (int i = 0; i < BucketRot::RIDE; ++i) fx->setPresetControl(i, BucketRot::setting(p,i), i);
		auto* doc = m->dataToJson();
		m->dataFromJson(doc);
		json_decref(doc);
		for (auto [id,value] : held)
			check(m->parameterLocked(id) && m->params[id].getValue() == value, "Locked preset and patch restore");
		log << "PASS " << slug << " locks " << held.size() << std::endl;
	}
}

static void checkTextCue(std::ostream& log) {
	ChainFixture sink;
	auto* input = sink.add("Monitor")->getInput(0);
	ChainFixture chain;
	auto* panel = static_cast<TextCuePanel*>(chain.add("TextCue"));
	auto* cue = static_cast<TextCue*>(panel->module);
	{
		performance::TakeControls empty;
		empty.collect(*cue);
		std::vector<float> state(empty.size());
		empty.changes(state.data(), true, 0, [&](size_t i, float value) { empty.apply(i, value); });
		check(cue->replayIndex == -1, "Empty Text Cue take");
		cue->replayIndex = -2;
	}
	auto* text = chain.add("VectorText");
	auto* image = chain.add("VectorRender");
	chain.connect(text, image->getInput(VectorRender::vecIn));
	chain.connect(image, input);
	const Module::ProcessArgs args{48000.f, 1.f/48000, 0};
	const auto lines = textcue::parseLrc("[00:00.00]A\n[00:02.00]\n[00:03.00]WW");
	cue->editDoc(lines, "A.lrc");
	cue->editDoc(textcue::parseLrc("[00:00.00]B"), "B.lrc");
	APP->history->undo();
	check(cue->getRuntimePath() == "A.lrc" && *cue->getDoc() == lines, "Undo file and reload path");
	cue->editDoc({}, "");
	APP->history->undo();
	check(cue->getRuntimePath() == "A.lrc" && *cue->getDoc() == lines, "Undo clear");
	cue->params[TextCue::MODE_PARAM].setValue(1);
	cue->params[TextCue::OFFSET_CV].setValue(1);
	auto& cv = cue->inputs[TextCue::OFFSET_IN];
	cv.channels = 1;
	cv.setVoltage(5.f);
	cue->process(args);
	check(cue->offsetSeconds() == 5.f && cue->offsetVisual().liveNorm == .75f, "Offset positive");
	cue->params[TextCue::OFFSET_CV].setValue(-1);
	cue->pendingNext++;
	cue->process(args);
	panel->step();
	check(cue->offsetSeconds() == -5.f && cue->offsetVisual().liveNorm == .25f, "Offset negative");
	check(panel->previewNow == "(break)" && !cue->outputs[TextCue::ACTIVE_OUT].getVoltage(), "Silent trigger cue");
	cue->pendingNext++;
	cue->process(args);
	check(cue->outputs[TextCue::ACTIVE_OUT].getVoltage() == 10.f, "Active trigger cue");
	log << "PASS cue undo, preview, ACTV and OFFSET" << std::endl;
	VideoProgram shader;
	check(shader.initialize(), "Cue shader");
	RenderContext ctx{shader, APP->window->getFrameTime()};
	{
		VectorText host;
		TextCue first, second;
		first.model = second.model = cue->model;
		first.setDoc(textcue::parseLrc("[00:00.00]A"));
		second.setDoc(textcue::parseLrc("[00:00.00]B"));
		first.params[TextCue::MODE_PARAM].setValue(1);
		second.params[TextCue::MODE_PARAM].setValue(1);
		VectorTextState state;
		state.module = &host;
		host.leftExpander.module = &first;
		auto a = state.renderNode(ctx, 0);
		check(!a.error && a.version && state.renderNode(ctx, 0).version == a.version, "Stable cue cache");
		host.leftExpander.module = &second;
		auto b = state.renderNode(ctx, 0);
		check(!b.error && b.version != a.version && state.cachedText == "B", "Cue swap at matching revision");
		host.leftExpander.module = nullptr;
	}
	auto* source = static_cast<VectorText*>(text->module);
	source->leftExpander.moduleId = cue->id;
	cue->rightExpander.moduleId = source->id;
	source->leftExpander.module = cue;
	cue->rightExpander.module = source;
	cue->inputs[TextCue::NEXT_IN].channels = 1;
	cue->process(args);
	check(cue->linked && cue->trigIndex == 2, "Initial docked line");
	APP->engine->bypassModule(source, true);
	cue->process(args);
	check(!cue->linked, "Bypassed Text must not report a live link");
	APP->engine->bypassModule(source, false);
	cue->process(args);
	check(cue->linked, "Link after unbypass");
	log << "PASS Text Cue cache replacement and bypass" << std::endl;
	const auto frames = compareChain(chain, input, ctx, 1, [&](int frame) {
		if (frame == 1) cue->pendingRst++;
		if (frame == 2) cue->pendingNext++;
		if (frame == 3) cue->pendingPrev++;
		cue->inputs[TextCue::NEXT_IN].setVoltage(frame == 4 ? 10.f : 0.f);
	});
	check(frames[0] != frames[1] && frames[1] != frames[2] && frames[1] == frames[3]
		&& frames[2] == frames[4], "Distinct cue frames and no duplicated cable edges");
	log << "PASS Text Cue initial index, panel and cable live/replay pixels" << std::endl;
}

static void checkLiveCable(std::ostream& log){
	// Rewire only the isolated test host's copy of Format Master.vcv.
	auto* rack=APP->scene->rack;
	PortWidget* input=nullptr;
	for(auto* panel:rack->getModules())
		if(dynamic_cast<MonitorPanel*>(panel))input=panel->getInput(0);
	check(input,"test Monitor missing");
	auto* cable=rack->getTopCable(input);
	check(cable && cable->isComplete(),"test cable missing");
	auto* output=cable->outputPort;
	VideoProgram shader;
	check(shader.initialize(),"cable shader");
	RenderContext ctx{shader,APP->window->getFrameTime()};
	bool patched=false;
	check(readVideo(input,ctx,&patched).texture.id && patched,"live source missing");
	rack->clearCablesOnPort(input);
	auto scans=videoCableScans;
	for(int i=0;i<30;i++){
		ctx.time+=.1;
		check(!readVideo(input,ctx,&patched).texture.id && !patched,"stale cable after disconnect");
	}
	check(videoCableScans==scans+1,"empty port rescanned");
	auto* replacement=new CableWidget;
	replacement->inputPort=input;
	replacement->outputPort=output;
	replacement->updateCable();
	rack->addCable(replacement);
	check(readVideo(input,ctx,&patched).texture.id && patched,"empty cache survived reconnect");
	scans=videoCableScans;
	check(readVideo(input,ctx,&patched).texture.id && patched && scans==videoCableScans,"source rescanned");
	// Stack a second source, then remove only the first cable.
	auto* model=pluginInstance->getModel("ColorSource");
	auto* color=static_cast<ColorSource*>(model->createModule());
	APP->engine->addModule(color);
	auto* panel=model->createModuleWidget(color);
	rack->addModule(panel);
	auto* wire=new CableWidget;
	wire->inputPort=input;
	wire->outputPort=panel->getOutput(0);
	wire->updateCable();
	rack->addCable(wire);
	const GraphInput key{input->module->id,input->portId};
	const GraphOutput expected{color->id,0};
	const GraphOutput first{output->module->id,output->portId};
	const auto stacked=LiveRoutes::current().graph;
	check(stacked.source(key) && *stacked.source(key)==first &&
		readVideo(input,ctx,&patched).texture.id && patched,"stack lost first source");
	rack->removeCable(replacement);
	delete replacement;
	ctx.time+=.1;
	const auto captured=LiveRoutes::current().graph;
	check(captured.source(key) && *captured.source(key)==expected,"wrong replacement ID");
	check(*stacked.source(key)==first && readVideo(input,ctx,&patched).texture.id && patched,
		"stack did not switch to remaining source");
	log<<"PASS Monitor stacked cable handover"<<std::endl;
	performance::Guard beforeBypass(color);
	APP->engine->bypassModule(color,true);
	ctx.time+=.1;
	check(beforeBypass.changed() && !readVideo(input,ctx,&patched).texture.id && patched,"bypassed source");
	performance::Guard beforeResume(color);
	APP->engine->bypassModule(color,false);
	ctx.time+=.1;
	check(beforeResume.changed() && readVideo(input,ctx,&patched).texture.id && patched,"resume source");
	// Capture four actual project frames, then replay after destroying the
	// live panel. Compare the full RGBA16 texture before encoder conversion.
	const auto base=asset::user("color-"+std::to_string(rack::random::u64()));
	const performance::fs::path takeFile=base+".sctake";
	const performance::fs::path movie=base+".mkv";
	RecordingFormat fmt;
	fmt.size={64,32};
	fmt.bits=10;
	fmt.codec=RecordingCodec::Ffv1;
	ctx.format.master=0;
	ctx.format.size=fmt.size;
	auto pixels=[&](Frame image){
		check(image.texture.id && image.texture.size==fmt.size,"color frame size");
		std::vector<GLushort> data(size_t(fmt.size.width)*fmt.size.height*4);
		glBindTexture(GL_TEXTURE_2D,image.texture.id);
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_SHORT,data.data());
		check(glGetError()==GL_NO_ERROR,"color readback");
		return data;
	};
	std::vector<std::vector<GLushort>> live;
	{
		performance::Capture take;
		take.start(static_cast<Monitor*>(input->module),input,takeFile,{24},takeFile.parent_path());
		check(take.rate==48000,"color test requires 48 kHz");
		for(int i=0;i<8000;++i){
			Module::ProcessArgs args{48000.f,1.f/48000,i};
			if(i%2000==0){
				color->params[ColorSource::MODE].setValue(float(i/2000));
				color->params[ColorSource::ALPHA].setValue(.25f+.25f*(i/2000));
			}
			color->process(args);
			take.push(args,0,0);
			if(i%2000==0){
				ctx.time+=1./24.;
				live.push_back(pixels(readVideo(input,ctx)));
				check(std::abs(int(live.back()[3])-int(std::lround(65535.*.25*live.size())))<=1,"color alpha");
			}
		}
		take.stop();
		take.join();
		check(take.state==performance::Capture::State::Saved,"color capture");
	}
	performance::Guard beforeRemoval(color);
	panel->disconnect();
	rack->removeModule(panel);
	delete panel;
	ctx.time+=.1;
	check(beforeRemoval.changed() && !liveNode(expected.module),"deleted module still bound");
	check(!readVideo(input,ctx,&patched).texture.id && !patched,"deleted source retained");
	check(*captured.source(key)==expected,"saved graph lost deleted endpoint");
	{
		performance::Export replay(takeFile,movie,fmt);
		check(replay.nodes.size()==1 && !replay.nodes.front().panel,"Color Source created a panel");
		while(true){
			auto index=replay.frame;
			if(replay.next())break;
			if(index==replay.frame){std::this_thread::yield();continue;}
			check(pixels(replay.preview)==live.at(index),"Color Source live/replay mismatch");
		}
		check(replay.frame==live.size(),"color frame count");
	}
	performance::fs::remove(takeFile);
	performance::fs::remove(movie);
	log<<"PASS Color Source live vs widget-free replay, RGB/Lab/HSV/HSL and alpha"<<std::endl;
	log<<"PASS replacement, bypass, resume, deletion and retained snapshot"<<std::endl;
	checkSceneMix(input, ctx, log);
	if (std::getenv("SC_TEST_LEGACY_VIDEO")) {
		checkImageChain(input,ctx,log,true);
		checkFeedbackTake(input,ctx,log,true);
		log << "PASS legacy video regressions" << std::endl;
		return;
	}
	checkMesh(input,ctx,log);
	checkPattern(input,ctx,log);
	checkPointwise(input,ctx,log);
	checkBlendKey(input,ctx,log);
	checkImageChain(input,ctx,log,false);
	checkImageChain(input,ctx,log,true);
	checkFieldOscillator(input,ctx,log);
	checkBrokenFm(input,ctx,log);
	checkRuptureHistory(input,ctx,log);
	checkRupturePaper(input,ctx,log);
	checkCacheBudget(input,ctx,log);
	checkBlurTargets(input,ctx,log);
	checkGrayReaders(input,ctx,log);
	checkCrtSim(input,ctx,log);
	checkIslandMaps(input,ctx,log);
	checkReplayFamilies(input,ctx,log);
	checkToneChain(input,ctx,log);
	checkChannelChain(input,ctx,log);
	checkChannelPrecision(ctx,log);
	checkBlendGraph(input,ctx,log,false);
	checkBlendGraph(input,ctx,log,true);
	const auto panels=performance::Export::panelCreations;
	checkFeedbackTake(input,ctx,log,false);
	check(performance::Export::panelCreations==panels,"Color Source feedback replay created panels");
	checkFeedbackTake(input,ctx,log,true);
	log<<"Feedback replay panel creations: "<<performance::Export::panelCreations-panels<<std::endl;
	check(performance::Export::panelCreations==panels,"Pattern feedback replay panel count");
	log<<"PASS live cable disconnect, empty cache and reconnect"<<std::endl;
}

static void checkAutomation(std::ostream& log){
	performance::ParamGroups groups;
	std::vector<engine::Param> a(7),b(4);
	groups.add(a);groups.add(b);
	std::vector<float> last(groups.count);
	for(int sample=0;sample<32;++sample){
		a[2].setValue(sample==7);
		a[6].setValue(sample==7);
		b[3].setValue(sample==7);
		std::vector<unsigned> seen;
		groups.changes(last.data(),!sample,[&](unsigned j,float value){
			check(value==(sample==7?1.f:0.f),"sample value");
			seen.push_back(j);
		});
		if(!sample)check(seen.size()==11,"initial params");
		else if(sample==7 || sample==8)check(seen==std::vector<unsigned>{2,6,10},"single sample automation");
		else check(seen.empty(),"redundant automation");
	}
	log<<"PASS sample-accurate automation"<<std::endl;
}
static void checkMedia(std::ostream& log){
	MediaPlanes planes;
	RenderTarget target;
	for(int bits:{8,10}){
		std::string error;
		FfmpegDecoder decoder([]{return false;});
		auto path=asset::user("colors"+std::to_string(bits)+".mkv");
		if(!decoder.open(std::filesystem::u8path(path),error,false,true))throw std::runtime_error(error);
		auto first=decoder.next(error);
		check(first.pixels && first.pixels->planar(),"native YUV decode");
		auto pixels=first.pixels;
		check(pixels->bytes.size()==64*32*3/2*(bits==10?2:1),"plane length");
		check(planes.upload(target,*pixels),"YUV conversion");
		std::array<unsigned char,64*32*4> rgb{};
		glReadPixels(0,0,64,32,GL_RGBA,GL_UNSIGNED_BYTE,rgb.data());
		auto top=&rgb[64*28*4],bottom=&rgb[64*4*4];
		check(top[0]>250 && top[1]<4 && top[2]<4 && bottom[0]<4 && bottom[1]<4 && bottom[2]>250,"YUV color / orientation");
		if(bits==10){
			MediaPixels packed;
			packed.size=pixels->size;
			packed.format=MediaPixels::P010;
			packed.bytes.resize(packed.byteCount());
			auto* src=reinterpret_cast<const uint16_t*>(pixels->bytes.data());
			auto* dst=reinterpret_cast<uint16_t*>(packed.bytes.data());
			constexpr size_t n=64*32;
			for(size_t i=0;i<n;++i)dst[i]=src[i]<<6;
			for(size_t i=0;i<n/4;++i){
				dst[n+2*i]=src[n+i]<<6;
				dst[n+2*i+1]=src[n+n/4+i]<<6;
			}
			check(planes.upload(target,packed),"P010 upload");
			decltype(rgb) result{};
			glReadPixels(0,0,64,32,GL_RGBA,GL_UNSIGNED_BYTE,result.data());
			check(rgb==result,"P010 conversion or chroma order");
		}
		auto copy=pixels->bytes;
		for(int j=0;j<5;j++)check(bool(decoder.next(error).pixels),"decode buffer reuse");
		check(copy==pixels->bytes,"retained frame changed");
		auto pool=std::make_shared<DecoderUpload>();
		MediaUpload transfers;
		FfmpegDecoder rgbDecoder([]{return false;},pool);
		check(rgbDecoder.open(std::filesystem::u8path(path),error,false),"RGB open");
		auto reference=rgbDecoder.next(error).pixels;
		check(bool(reference),"RGB fixture");
		transfers.prepare(pool,reference->byteCount());
		auto frame=std::async(std::launch::async,[&]{return rgbDecoder.next(error).pixels;}).get();
		check(frame && frame->mapped && frame->unpack,"mapped pipe output");
		check(!std::memcmp(frame->mapped,reference->bytes.data(),reference->byteCount()),"mapped RGB data");
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,frame->unpack);
		glBindTexture(GL_TEXTURE_2D,target.texture.id);
		glTexSubImage2D(GL_TEXTURE_2D,0,0,0,64,32,GL_RGB,bits==8?GL_UNSIGNED_BYTE:GL_UNSIGNED_SHORT,nullptr);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
		transfers.submitted(*frame);
		check(transfers.flights[0].pin==frame,"missing GPU pin");
		transfers.release();
		check(!frame->unpack && frame->bytes==reference->bytes,"retained mapped frame");
		auto misses=decoderMisses.load();
		std::vector<ClipFrame> retained;
		for(int j=0;j<6;++j){
			retained.push_back(rgbDecoder.next(error));
			check(bool(retained.back().pixels),"pool fixture");
		}
		check(decoderMisses.load()==misses+1,"pool overflow accounting");
	}
	auto pool=std::make_shared<DecoderUpload>();
	MediaUpload transfers;
	FfmpegDecoder high([]{return false;},pool);
	std::string error;
	check(high.open(std::filesystem::u8path(asset::user("high.mkv")),error,false),"high depth open");
	transfers.prepare(pool,1920*1080*6);
	auto hd=std::async(std::launch::async,[&]{return high.next(error).pixels;}).get();
	check(hd && hd->mapped && hd->format==MediaPixels::RGB16,"HD mapped RGB48");
	transfers.release();
	check(hd->bytes.size()==1920*1080*6,"opaque RGB48");
	log<<"PASS mapped RGB, HD RGB48, retained buffers and overflow"<<std::endl;
	check(glGetError()==GL_NO_ERROR,"YUV GL state");
	log<<"PASS native BT.709 8/10 bit, direction and retained frames"<<std::endl;
}

// These probes advance modules or engine blocks themselves. Prevent Rack's
// fallback audio thread from processing an extra block between assertions.
struct ManualTestClock {
	explicit ManualTestClock(Module* anchor) {
		check(anchor && !APP->engine->getMasterModule(),"Expected isolated Rack test clock");
		APP->engine->setMasterModule(anchor);
	}
	~ManualTestClock() { APP->engine->setMasterModule(nullptr); }
};

#include "luma_analog.inc"
#include "geometry_inputs.inc"

void runPerformanceTests(){
	static bool once=false;
	if(once)return;
	once=true;
	ScopedGlState state;
	glDisable(GL_DITHER);
	std::ofstream log(std::filesystem::u8path(asset::user("perf.txt")));
	try{
		log<<glGetString(GL_RENDERER)<<std::endl;
		if (std::getenv("SC_TEST_GEOMETRY")) {
			ManualTestClock clock(APP->engine->getModule(1));
			checkGeometryInputs(log);
			APP->window->close();
			return;
		}
		if (std::getenv("SC_TEST_LUMA")) {
			ManualTestClock clock(APP->engine->getModule(1));
			checkLuma(log);
			APP->window->close();
			return;
		}
		if (std::getenv("SC_TEST_TEXT_CUE")) {
			checkSignatureLocks(log);
			checkTextCue(log);
			APP->window->close();
			return;
		}
#ifdef SC_COMBINED
        if (std::getenv("SC_TEST_STRANGE_PACT")) {
            VideoProgram shader;
            check(shader.initialize(),"StrangePact shader");
            RenderContext ctx{shader,APP->window->getFrameTime()};
            PortWidget* input=nullptr;
            for(auto* panel:APP->scene->rack->getModules())
                if(dynamic_cast<MonitorPanel*>(panel))input=panel->getInput(0);
            check(input,"StrangePact test monitor");
            ManualTestClock clock(input->module);
            APP->scene->rack->clearCables();
            checkStrangePact(input,ctx,log);
            APP->window->close();
            return;
        }
#endif
		checkLegacyVideo(log);
		if(std::getenv("SC_TEST_LIVE_CABLE") || std::getenv("SC_TEST_LEGACY_VIDEO")){
			checkPasses(log);
			checkAutomation(log);
			checkGraph(log);
			checkLiveCable(log);
			APP->window->close();
			return;
		}
		RecordingFormat fmt;
		fmt.size=std::getenv("SC_UHD")?Size{3840,2160}:Size{1920,1080};
		fmt.bits=10;
		fmt.codec=RecordingCodec::Ffv1;
		if(std::getenv("SC_ALPHA")){
			fmt.size={320,180};
			fmt.bits=12;
			fmt.codec=RecordingCodec::Ffv1Alpha;
		}
		{
			performance::Export job(asset::user("fixture.sctake"),asset::user("render.mkv"),fmt);
			check(bool(job.packer),"GPU packer fallback");
			while(!job.next())if(job.queue.blocked)std::this_thread::yield();
			check(job.queue.mappedReads==job.queue.submitted && job.queue.mappedReads,"worker readback");
			log<<"frames "<<job.frame<<" seconds "<<millisSince(job.start)/1000.<<std::endl;
		}
		checkPasses(log);
		checkAutomation(log);
		checkMedia(log);
		checkGraph(log);
		checkLiveCable(log);
		{
			performance::Export cancel(asset::user("fixture.sctake"),asset::user("cancel.mkv"),fmt);
			cancel.next();
			cancel.next();
		}
		check(!system::exists(asset::user("cancel.mkv")),"cancel published partial video");
		log<<"PASS cancellation"<<std::endl;
	}catch(const std::exception& e){log<<"FAIL "<<e.what()<<std::endl;}
	APP->window->close();
}
} // namespace video
