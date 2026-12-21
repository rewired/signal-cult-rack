// Isolated Rack host only. Compile this TU in place of plugin.cpp.
#define SC_PERF_TEST
#include "../src/media_ffmpeg.hpp"
#include "../src/plugin.cpp"
#include "test_routes.hpp"

namespace video {
using performance::check;

static void checkPasses(std::ostream& log){
	VideoProgram shader,second;
	check(shader.initialize() && second.initialize() && shader.id==second.id,"program sharing");
	second.release();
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
	for(auto& variant:shader.variants)check(variant && variant->id,"variant fallback");
	specialize=false;
	LiveRead live;
	std::array<float,257> row{},expected{};
	glReadPixels(0,0,257,1,GL_RED,GL_FLOAT,expected.data());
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
			if(auto* scatter=dynamic_cast<ScatterPanel*>(node))return scatter->initialize();
			return static_cast<VectorScopePanel*>(node)->initialize();
		};
		auto linksBefore=stats.links;
		check(init(first.get()) && init(second.get()) && stats.links<=linksBefore+1,"duplicate shader link");
	}
	auto* g=static_cast<GridRotPanel*>(grid.get());
	check(g->initShader(),"Grid Rot initialization");
	for(int depth:{2,32,1,32,2,1,2}){
		check(g->remember(c.texture,depth,true),"history allocation");
		check(g->layers==depth && g->count==(depth==1?0:1),"stale history");
	}
	for(int j=0;j<31;j++)check(g->remember(c.texture,1,true),"history release");
	check(g->capacity==1 && glGetError()==GL_NO_ERROR,"idle history");
	log<<"PASS target accounting, static invalidation, Grid Rot storage"<<std::endl;
}

static void checkToneChain(PortWidget* input, RenderContext& ctx, std::ostream& log) {
	auto* rack=APP->scene->rack;
	auto add=[&](const char* slug){
		auto* model=pluginInstance->getModel(slug);
		auto* module=model->createModule();
		APP->engine->addModule(module);
		auto* panel=model->createModuleWidget(module);
		rack->addModule(panel);
		return panel;
	};
	auto connect=[&](ModuleWidget* src,PortWidget* dest){
		auto* cable=new CableWidget;
		cable->inputPort=dest;
		cable->outputPort=src->getOutput(0);
		cable->updateCable();
		rack->addCable(cable);
	};
	auto* source=add("ColorSource");
	auto* curvePanel=add("Curves");
	auto* rampPanel=add("ColorRamp");
	connect(source,curvePanel->getInput(Curves::VIDEO));
	connect(curvePanel,rampPanel->getInput(ColorRamp::VIDEO));
	connect(source,rampPanel->getInput(ColorRamp::FIRST_STOP_COLOR));
	connect(rampPanel,input);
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
	const auto base=asset::user("tone-"+std::to_string(rack::random::u64()));
	const performance::fs::path file=base+".sctake", movie=base+".mkv";
	RecordingFormat fmt;
	fmt.size={64,32};
	fmt.bits=10;
	fmt.codec=RecordingCodec::Ffv1;
	ctx.format.master=0;
	ctx.format.size=fmt.size;
	auto pixels=[&](Frame image){
		check(!image.error && image.texture.id && image.texture.size==fmt.size,"tone frame");
		std::vector<float> data(size_t(fmt.size.width)*fmt.size.height*4);
		glBindTexture(GL_TEXTURE_2D,image.texture.id);
		glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_FLOAT,data.data());
		check(glGetError()==GL_NO_ERROR,"tone readback");
		return data;
	};
	std::vector<std::vector<float>> live;
	{
		performance::Capture take;
		take.start(static_cast<Monitor*>(input->module),input,file,{24},file.parent_path());
		check(take.rate==48000 && json_array_size(take.graph->wires)==3,"tone capture graph");
		// Isolate each pass before combining them. Exercise both target formats.
		for(int frame=0;frame<8;++frame){
			curves.params[Curves::MIX].setValue(frame==0 || frame==2 ? 0.f : 1.f);
			ramp.params[ColorRamp::MIX].setValue(frame<2 ? 0.f : 1.f);
			ramp.params[ColorRamp::INTERPOLATION].setValue(frame==4 ? 1.f : frame==5 ? 2.f : 0.f);
			ramp.params[ColorRamp::TRANSFER].setValue(frame==6 ? 1.f : 0.f);
			if(frame==7)color.params[ColorSource::RED].setValue(.9f);
			for(int sample=0;sample<2000;++sample){
				Module::ProcessArgs args{48000.f,1.f/48000,frame*2000+sample};
				color.process(args);
				curves.process(args);
				ramp.process(args);
				take.push(args,0,0);
				if(sample)continue;
				ctx.time=frame/24.;
				auto image=readVideo(input,ctx);
				live.push_back(pixels(image));
				check(readVideo(input,ctx).texture.id==image.texture.id,"tone repeated request");
			}
		}
		take.stop();
		take.join();
		check(take.state==performance::Capture::State::Saved,"tone capture");
		check(live[0][0]<.21f && live[1][0]>.79f,"Curves inversion missing");
		check(live[2]!=live[0] && live[3]!=live[1] && live[3]!=live[2],"tone stage skipped");
	}
	for(auto* panel:{rampPanel,curvePanel,source}){
		panel->disconnect();
		rack->removeModule(panel);
		delete panel;
	}
	{
		performance::Export replay(file,movie,fmt);
		check(replay.nodes.size()==3,"tone node count");
		for(auto& node:replay.nodes)check(!node.panel,"tone replay created a panel");
		while(true){
			auto index=replay.frame;
			if(replay.next())break;
			if(index==replay.frame){std::this_thread::yield();continue;}
			check(pixels(replay.preview)==live.at(index),"tone live/replay mismatch");
		}
		check(replay.frame==live.size(),"tone frame count");
	}
	performance::fs::remove(file);
	performance::fs::remove(movie);
	log<<"PASS Color Source -> Curves -> Color Ramp, eight live/replay frames"<<std::endl;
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
	// Replace the upstream module in the same patch. The previous graph must
	// remain readable even when its live source no longer exists.
	rack->clearCablesOnPort(input);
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
	const auto captured=LiveRoutes::current().graph;
	check(captured.source(key) && *captured.source(key)==expected,"wrong replacement ID");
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
	checkToneChain(input,ctx,log);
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

void runPerformanceTests(){
	static bool once=false;
	if(once)return;
	once=true;
	ScopedGlState state;
	glDisable(GL_DITHER);
	std::ofstream log(std::filesystem::u8path(asset::user("perf.txt")));
	try{
		log<<glGetString(GL_RENDERER)<<std::endl;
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
