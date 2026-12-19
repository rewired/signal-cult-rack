// Isolated Rack host only. Compile this TU in place of plugin.cpp.
#define SC_PERF_TEST
#include "../src/media_ffmpeg.hpp"
#include "../src/plugin.cpp"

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
	OfflineLinks links;
	links[grade->getInput(0)]={source.get(),0};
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
		auto copy=pixels->bytes;
		for(int j=0;j<5;j++)check(bool(decoder.next(error).pixels),"decode buffer reuse");
		check(copy==pixels->bytes,"retained frame changed");
	}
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
			log<<"frames "<<job.frame<<" seconds "<<millisSince(job.start)/1000.<<std::endl;
		}
		checkPasses(log);
		checkMedia(log);
		checkGraph(log);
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
