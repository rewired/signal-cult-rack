#pragma once
#include "gallery_path.hpp"
namespace video {

inline constexpr const char* volumeShader =
#include "field_header.glsl.hpp"
#include "volume.glsl.hpp"
;
inline constexpr const char* postShader =
#include "field_header.glsl.hpp"
#include "volume_post.glsl.hpp"
;

template<bool fractal>
struct Volume : VideoSynthControls<48> {
	enum { INPUT_COUNT=3, RESET=51, TYPE=AFTER_FORMAT, QUALITY, MOTION, PALETTE, SECOND, OP, PARAMS=fractal?SECOND:OP+1 };
	inline static const std::vector<std::string> fractals{
		"Mandelbulb","Mandelbox","Menger Sponge","Sierpinski","Julia Bulb",
		"Quaternion Julia","Kleinian","Apollonian","Kaleidoscopic IFS","Amazing Surf"};
	inline static const std::vector<std::string> shapes{
		"Sphere","Box","Torus","Cylinder","Capsule","Cone","Octahedron","Hex Prism",
		"Pyramid","Link","Rounded Cross","Star Extrusion","Heart Extrusion","Triangular Prism","Gyroid"};
	inline static const std::vector<std::string> operations{"A only","Union","Intersection","A minus B","B minus A","XOR","Morph"};
	inline static const std::vector<std::string> qualities{"Draft · 25%","Live · 50%","High · 75%","Ultra · 100%"};
	inline static const std::vector<std::string> motions=[](){
		std::vector<std::string> paths{"Orbit","Fly through","Zoom","Turntable"};
		if constexpr(fractal)paths.push_back("Labyrinth");
		return paths;
	}();
	inline static const std::vector<std::string> palettes{"Copper & ice","Electric","Ember","Porcelain","Orbit stripes"};
	inline static constexpr auto specs=[]{
		std::array<EffectControl,48> a{{
			{"POWER","Bulb power",2,16,8},{"ITER","Iterations",1,16,7},{"FOLD","Fold limit",.35f,2,1},
			{"SCALE","Fractal scale",1.3f,4,3},{"RADIUS","Inversion radius",.1f,1,.5f},{"BAILOUT","Escape radius",2,16,4},
			{"JULIA X","Julia X",-2,2,-.16f},{"JULIA Y","Julia Y",-2,2,.68f},{"JULIA Z","Julia Z",-2,2,.12f},
			{"JULIA W","Julia W",-2,2,-.25f},{"MUTATE","Julia blend",0,1,0,"%",100},{"PHASE","Fold angle",-180,180,0,"°"},
			{"ROT X","Object rotation X",-180,180,0,"°"},{"ROT Y","Object rotation Y",-180,180,0,"°"},{"ROT Z","Object rotation Z",-180,180,0,"°"},
			{"SIZE X","Object width",.1f,3,1,"%",100},{"SIZE Y","Object height",.1f,3,1,"%",100},{"SIZE Z","Object depth",.1f,3,1,"%",100},
			{"TARGET X","Target X",-4,4,0},{"TARGET Y","Target Y",-4,4,0},{"TARGET Z","Target Z",-4,4,0},
			{"YAW","Camera yaw",-180,180,24,"°"},{"PITCH","Camera pitch",-90,90,17,"°"},{"ROLL","Camera roll",-180,180,0,"°"},
			{"DISTANCE","Camera distance",0,12,4.2f},{"FOV","Field of view",15,115,43,"°"},
			{"RATE","Camera rate",-1,1,.032f," Hz"},{"TWIST","Twist",-180,180,0,"°"},{"BEND","Bend",-1,1,0},
			{"DISPLACE","Displacement",-1,1,0},{"AZIMUTH","Light azimuth",-180,180,-36,"°"},
			{"ELEVATION","Light elevation",-90,90,47,"°"},{"LIGHT","Light intensity",0,3,1.15f},
			{"AMBIENT","Ambient light",0,1,.25f},{"SPECULAR","Specular intensity",0,2,.55f},{"ROUGH","Roughness",.02f,1,.36f},
			{"HUE","Palette phase",0,1,0,"°",360},{"GLOW","Edge glow",0,2,.18f},{"FOG","Distance fog",0,1,.06f},
			{"AO","Ambient occlusion",0,1,.55f},{"STEPS","Ray step limit",8,192,96},{"PRECISION","Hit tolerance",.25f,4,1," px"},
			{"EXPAND","Surface offset",-.3f,.3f,0},{"SHELL","Shell thickness",0,.4f,0},
			{"COLOR RATE","Palette rate",-1,1,0," Hz"},{"FRESNEL","Fresnel",0,2,.35f},
			{"TRAP","Orbit influence",0,3,1},{"STRIPES","Color repeats",1,20,3}
		}};
		if constexpr(!fractal){
			const char* labels[]={"A X","A Y","A Z","A POS X","A POS Y","A POS Z","B X","B Y","B Z","B POS X","B POS Y","B POS Z",
				"A ROT X","A ROT Y","A ROT Z","B ROT X","B ROT Y","B ROT Z"};
			for(int i=0;i<18;i++) {
				bool rotation=i>=12, pos=!rotation && i%6>=3;
				a[i]={labels[i],labels[i],rotation?-180.f:pos?-3.f:.04f,rotation?180.f:3.f,
					rotation?0.f:pos?(i==9?.45f:0.f):i<6?1.f:.78f,rotation?"°":""};
			}
			a[46]={"SMOOTH","Boolean smoothing",0,1,.1f};
			a[47]={"MORPH","Shape morph",0,1,.5f,"%",100};
		}
		return a;
	}();
	EffectReset effectReset;
	double phase[2]{};
	TimedValue<float> clock[2];
	Volume():VideoSynthControls(specs,PARAMS,INPUT_COUNT,7,0,(1ull<<40)|(fractal?2ull:0ull),1){
		configureFields(~((1ull<<26)|(1ull<<44)));
		auto& types=fractal?fractals:shapes;
		configSwitch(TYPE,0,types.size()-1,fractal?0:2,fractal?"Fractal":"Shape A",types);
		if constexpr(!fractal){
			configSwitch(SECOND,0,shapes.size()-1,1,"Shape B",shapes);
			configSwitch(OP,0,operations.size()-1,0,"Combine",operations);
		}
		configSwitch(QUALITY,0,3,1,"Internal resolution",qualities);
		configSwitch(MOTION,0,motions.size()-1,0,"Camera path",motions);
		configSwitch(PALETTE,0,palettes.size()-1,0,"Palette",palettes);
		configInput(0,"Surface color");configInput(1,"Background");configInput(2,"Displacement map");
		configInput(RESET,"Reset camera and color phases");
		const char* names[]={"Shaded video","Depth","Surface normal","Silhouette","Orbit trap","Iterations","Ambient occlusion"};
		for(int i=0;i<7;i++)configOutput(i,names[i]);
	}
	void snapshotMotion(int64_t f) override {for(auto& t:clock)t.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		auto before=effectReset.revision.load();
		effectReset.process(getInput(RESET));
		bool restart=before!=effectReset.revision.load();
		if(!updateControls()&&!restart)return;
		for(int j=0;j<2;j++){
			phase[j]=restart?0.:phase[j]+value(j?44:26)*args.sampleTime*sampleControls.getDivision();
			phase[j]-=std::floor(phase[j]);
			clock[j].store(float(phase[j]),std::memory_order_relaxed);
		}
	}
};

// The three attachments share one march per pixel. Resolve only connected outputs.
template<bool fractal>
struct VolumePanel : VideoSynthPanel<Volume<fractal>> {
	using M=Volume<fractal>;
	using Base=VideoSynthPanel<M>;
	VideoProgram rays,post;
	RenderTarget flight;
	std::array<RenderTarget,3> buffer;
	std::array<RenderTarget,7> result;
	double at=NAN;
	Caption* axes[6]{};
	int lastType[2]={-1,-1};
	explicit VolumePanel(M* m):Base(m,fractal?"Fractal":"Distance Field 3D",84,0,true){
		this->outlets.resize(7);
		const char* groups[]={fractal?"FRACTAL":"SHAPE A",fractal?"MUTATION":"SHAPE B",
			"TRANSFORM","CAMERA","MOTION","LIGHT","RENDER","SURFACE"};
		for(int c=0;c<8;c++){
			float x=c*157.f;
			this->controlBank(x+12,143,6,groups[c]);
			for(int r=0;r<6;r++){
				int i=6*c+r;
				this->cvRow(m,i,3+i,m?&m->cv[i]:nullptr,r,M::specs[i].caption,1.f,x);
				if(c<2&&r<3)axes[c*3+r]=static_cast<Caption*>(this->children.back());
			}
		}
		int n=fractal?4:6;
		this->selector(m,M::TYPE,fractal?M::fractals:M::shapes,0,n,fractal?"":"A  ",239);
		if constexpr(!fractal){
			this->selector(m,M::SECOND,M::shapes,1,n,"B  ",239);
			this->selector(m,M::OP,M::operations,2,n,"",239);
		}
		this->selector(m,M::MOTION,M::motions,n-3,n,"",239);
		this->selector(m,M::PALETTE,M::palettes,n-2,n,"",239);
		this->selector(m,M::QUALITY,M::qualities,n-1,n,"",239);
		this->inputSection(8);
		this->videoIn(0,0,"COLOR");this->videoIn(1,1,"BG");this->videoIn(2,2,"DISP");
		this->fieldPorts(m,52,3);this->resetIn(m,M::RESET,7);
		selectionButton(*this,Vec(410,301),Vec(440,23),[m]{
			auto project=currentProjectFormat();
			if(project.master>=0)return "Master  "+sizeLabel(project.size);
			int mode=m?m->resolutionMode():0;
			return std::string(mode==freeMode?"Free":presets[mode].ratio)+"  "+sizeLabel(m?m->resolution():presets[0].size);
		},[m]{if(m&&currentProjectFormat().master<0)openResolutions(m);});
		this->outputSection(7);
		const char* ports[]={"OUT","DEPTH","NORM","MASK","ORBIT","ITER","AO"};
		for(int i=0;i<7;i++)this->videoOutput(i,i,7,ports[i],i==3 ? VideoKind::Mask : VideoKind::Image);
	}
	void step() override {
		if constexpr(!fractal){
			auto* m=static_cast<M*>(this->module);
			for(int j=0;j<2;j++){
				int s=m?m->choice(j?M::SECOND:M::TYPE):(j?1:2);
				if(lastType[j]==s)continue;
				lastType[j]=s;
				const char* labels[][3]={{"WIDTH","HEIGHT","DEPTH"},{"RADIUS","HEIGHT","DEPTH"},
					{"WIDTH","TUBE Y","DEPTH"},{"WIDTH","HEIGHT","EXTRUDE"}};
				int group=(s==2||s==9)?2:(s>=11&&s<=13)?3:(s==3||s==4||s==5||s==7)?1:0;
				for(int i=0;i<3;i++)axes[j*3+i]->text=std::string(j?"B ":"A ")+labels[group][i];
			}
		}
		Base::step();
	}
	Frame renderNode(const RenderContext& context,int output) override {
		auto& m=*static_cast<M*>(this->module);
		if(this->readingInputs)return {{},"3D cable loop"};
		if(m.isBypassed())return {};
		if(at!=context.time){
			at=NAN;
			Texture maps[3]{};
			auto f=this->readInputs(context,m.resolution(),maps,3);
			if(f.error)return f;
			SignalDraw sig;
			f=this->fieldFor(m,sig,context);if(f.error)return f;
			if(!rays.initialize(volumeShader)||!post.initialize(postShader))return {{},"3D shader failed"};
			auto full=this->currentSize;
			int q=m.choice(M::QUALITY)+1;
			Size size{std::max(1,full.width*q/4),std::max(1,full.height*q/4)};
			for(auto& t:buffer)if(!t.resize(size))return {{},"3D buffer allocation failed"};
			sig.options={fractal?1:0,fractal?0:m.choice(M::SECOND),fractal?0:m.choice(M::OP),m.choice(M::MOTION)};
			const float phase=m.clock[0].load(std::memory_order_relaxed);
			if(m.choice(M::MOTION)==4)gallery::camera(sig,phase);
			auto drawScene=[&](float probe,Texture path){
				rays.draw(Pass::Volume,size,maps[0],maps[1],m.choice(M::TYPE),phase,
				m.clock[1].load(std::memory_order_relaxed),m.choice(M::PALETTE),probe,maps[2],path,nullptr,&sig);
			};
			Texture path{};
			if(m.choice(M::MOTION)==1){
				if(!flight.resize({1,1},GL_RGBA32F))return {{},"Camera buffer allocation failed"};
				glBindFramebuffer(GL_FRAMEBUFFER,flight.fbo);
				glViewport(0,0,1,1);
				drawScene(1,{});
				path=flight.texture;
			}
			glBindFramebuffer(GL_FRAMEBUFFER,buffer[0].fbo);
			GLenum slots[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1,GL_COLOR_ATTACHMENT2};
			for(int j=1;j<3;j++)glFramebufferTexture2D(GL_FRAMEBUFFER,slots[j],GL_TEXTURE_2D,buffer[j].texture.id,0);
			glDrawBuffers(3,slots);
			if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return {{},"Three render targets required"};
			glViewport(0,0,size.width,size.height);
			drawScene(0,path);
			at=context.time;
		}
		auto& dst=result[output];auto size=this->currentSize;
		if(!dst.resize(size,GL_RGBA16))return {{},"3D output allocation failed"};
		glBindFramebuffer(GL_FRAMEBUFFER,dst.fbo);
		glViewport(0,0,size.width,size.height);
		post.draw(Pass::Resolve3D,size,buffer[0].texture,buffer[1].texture,output,0,0,0,1,buffer[2].texture);
		return {dst.texture,nullptr};
	}
	void onContextDestroy(const widget::Widget::ContextDestroyEvent& e) override {
		at=NAN;flight.release();rays.release();post.release();
		for(auto& t:buffer)t.release();
		for(auto& t:result)t.release();
		Base::onContextDestroy(e);
	}
};

struct FastBlur : VideoSynthControls<5> {
	enum {INPUT_COUNT=2,QUALITY=5,PARAMS};
	inline static constexpr std::array specs{
		EffectControl{"RADIUS","Blur radius",0,160,12," px"},
		EffectControl{"ASPECT","Axis balance",-1,1,0,"%",100},
		EffectControl{"ROTATE","Blur rotation",-180,180,0,"°"},
		EffectControl{"PASSES","Pass count",1,8,4},
		EffectControl{"MIX","Wet mix",0,1,1,"%",100}
	};
	inline static const std::vector<std::string> scales{"Quarter","Half","Full"};
	FastBlur():VideoSynthControls(specs,PARAMS,2,1,0,8,0,false){
		configureFields(23);
		configSwitch(QUALITY,0,2,1,"Working resolution",scales);
		configInput(0,"Source video");configInput(1,"Blur mask");configOutput(0,"Blurred video");
		configBypass(0,0);
	}
	void processVideo(const ProcessArgs&) override {updateControls();}
};

struct FastBlurEvaluator final : CachedVideoEvaluator<1> {
	FastBlur& m;
	ScratchTarget scratch[2];
	RenderTarget result;
	VideoProgram post;

	explicit FastBlurEvaluator(FastBlur& module) : m(module) {}
	static bool accepts(FastBlur& m,int port) {
		if (port >= 0 && port < FastBlur::INPUT_COUNT) return true;
		for (int i=0; i<4; ++i)
			if (port == m.fieldPort(i)) return true;
		return false;
	}

	bool samplesOnly(int port, const GraphSnapshot&) const override { return !m.isBypassed() && accepts(m,port); }
	bool acceptsVideoInput(int port) const override { return accepts(m,port); }

	Frame evaluate(const RenderContext& context,int) override {
		const GraphInput image{m.graphId(),0};
		if(m.isBypassed())return readVideo(image,context);
		auto src=readSampledVideo(image,context);
		if(!src.texture.id)return src;
		auto mask=readSampledVideo(GraphInput{m.graphId(),1},context);if(mask.error)return mask;
		SignalDraw sig;
		for(int i=0;i<4;++i){
			auto field=readSampledVideo(GraphInput{m.graphId(),m.fieldPort(i)},context);
			if(field.error)return field;
			sig.fields[i]=field.texture;
		}
		m.pack(sig);
		if(!post.initialize(postShader))return {{},"Blur shader failed"};
		auto full=src.texture.size;
		int div=4>>m.choice(FastBlur::QUALITY);
		Size small{std::max(1,full.width/div),std::max(1,full.height/div)};
		int count=clamp(int(std::round(m.value(3))),1,8);
		// At full resolution the result can hold every other intermediate.
		// Count backwards so the resolve always reads a distinct scratch target.
		const bool reuse = !pointwise::useReference && small==full;
		const bool gray = !pointwise::useReference && src.opaqueGray
			&& RenderTarget::supportsGraySampling();
		if (reuse || count==1) scratch[1].release();
		if (!result.resize(full)) return {{},"Blur buffer allocation failed"};
		Texture previous=src.texture;
		for(int i=0;i<=count;i++){
			bool final=i==count;
			auto size=final?full:small;
			RenderTarget* dest=&result;
			if (!final && !(reuse && (count-i)%2==0)) {
				const int side=reuse ? 0 : i%2;
				dest=gray ? scratch[side].get(size,side,GL_R16F) : nullptr;
				if (!dest) dest=scratch[side].get(size,side);
				if (!dest) return {{},"Blur buffer allocation failed"};
			}
			glBindFramebuffer(GL_FRAMEBUFFER,dest->fbo);
			glViewport(0,0,size.width,size.height);
			post.draw(Pass::FastBlur,full,previous,final?src.texture:Texture{},final?-1:i,
				float(1<<i)/float((1<<count)-1),0,0,0,final?mask.texture:Texture{},{},nullptr,&sig);
			previous=dest->texture;
		}
		return {previous,nullptr};
	}
};

struct FastBlurPanel : VideoSynthPanel<FastBlur> {
	std::unique_ptr<FastBlurEvaluator> evaluator;
	bool samplesOnly(int port, const GraphSnapshot&) const override { return module && !module->isBypassed() && FastBlurEvaluator::accepts(*static_cast<FastBlur*>(module),port); }

	explicit FastBlurPanel(FastBlur* m):VideoSynthPanel(m,"Fast Blur",24,1,true){
		controlBank(12,336,5);
		for(int i=0;i<5;i++)cvRow(m,i,2+i,m?&m->cv[i]:nullptr,i,FastBlur::specs[i].caption);
		selector(m,FastBlur::QUALITY,FastBlur::scales,0,1,"Resolution  ",231);
		inputSection(6);videoIn(0,0,"IN");videoIn(1,1,"MASK");fieldPorts(m,7,2);
		outputSection(1);videoOutput(0,0,1,"OUT");
	}
	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<FastBlurEvaluator>(*static_cast<FastBlur*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};
} // namespace video
