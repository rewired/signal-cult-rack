#pragma once
namespace video {
// Keep the original AMOUNT CV and RESET at inputs 2 and 3.
struct Warp : VideoSynthControls<12,12,1,1> {
	enum { INPUT_COUNT=2, RESET=3, Y_MAP=15, MODE=12, BORDER, PARAMS };
	inline static constexpr std::array specs{
		EffectControl{"AMOUNT X","Displacement X",-1,1,.45f,"%",100},
		EffectControl{"AMOUNT Y","Displacement Y",-1,1,.45f,"%",100},
		EffectControl{"ANGLE","Direction",-180,180,0,"°"},
		EffectControl{"CENTER X","Center X",0,1,.5f},
		EffectControl{"CENTER Y","Center Y",0,1,.5f},
		EffectControl{"RADIUS","Radius in frame heights",.001f,3,1.5f},
		EffectControl{"FALLOFF","Radial falloff",0,1,0},
		EffectControl{"FREQ","Ripple cycles",.1f,64,6},
		EffectControl{"PHASE","Ripple phase",0,1,0,"°",360},
		EffectControl{"STEPS","Flow iterations",1,16,6},
		EffectControl{"DISPERSION","Chromatic dispersion",0,1,0},
		EffectControl{"MIX","Wet mix",0,1,1,"%",100}
	};
	inline static const std::vector<std::string> modes{"Directional","Vector","RGB Vector","Radial","Twist","Ripple","Lens","Gradient","Contour","Flow"};
	inline static const std::vector<std::string> borders{"Clamp","Repeat","Mirror","Transparent"};
	EffectReset effectReset;
	Warp():VideoSynthControls(specs,PARAMS,2,1,1u<<2,1u<<9,2,false){
		configSwitch(MODE,0,9,0,"Warp mode",modes);
		configSwitch(BORDER,0,3,0,"Border",borders);
		configInput(0,"Source video");
		configInput(1,"Displacement map or X");
		configInput(Y_MAP,"Y displacement map");
		configInput(RESET,"Reset render cache");
		configOutput(0,"Warped video");
		configBypass(0,0);
	}
	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(RESET));
		updateControls();
	}
};

struct WarpState : SynthState<Warp> {
	bool samplesOnly(int port) const override {
		if (!SampledState::samplesOnly(port)) return false;
		if (port!=0) return true;
		auto& m=*static_cast<Warp*>(module);
		const int mode=m.choice(Warp::MODE);
		return (mode>=3 && mode<=6) || m.getInput(1).isConnected()
			|| ((mode==1 || mode==9) && m.getInput(Warp::Y_MAP).isConnected());
	}
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port == Warp::Y_MAP || SynthState<Warp>::accepts(port); }
	Frame renderNode(const RenderContext& context,int) override {
		auto& m=*static_cast<Warp*>(module);
		auto src=readSampledVideo(getInput(0),context);
		if(!src.texture.id||m.isBypassed())return GrayExpansion{}.forward(src,targets[0]);
		int mode=m.choice(Warp::MODE);
		auto x=readSampledVideo(getInput(1),context);
		if(x.error)return x;
		Frame y{};
		if(mode==1||mode==9)y=readSampledVideo(getInput(Warp::Y_MAP),context);
		if(y.error)return y;
		if(!x.texture.id&&!y.texture.id&&(mode<3||mode>6))return GrayExpansion{}.forward(src,targets[0]);
		SignalDraw sig;
		auto f=fieldFor(m,sig,context);if(f.error)return f;
		auto& dest=targets[0];auto size=src.texture.size;
		if(!dest.resize(size,GL_RGBA16))return {{},"Warp allocation failed"};
		glBindFramebuffer(GL_FRAMEBUFFER,dest.fbo);
		glViewport(0,0,size.width,size.height);
		sig.options[0]=m.choice(Warp::BORDER);
		context.program.draw(Pass::Warp,size,src.texture,x.texture,mode,0,0,0,0,y.texture,{},nullptr,&sig);
		return {dest.texture,nullptr};
	}
};

struct WarpPanel : EvaluationPanel<VideoSynthPanel<Warp>, WarpState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<Warp>, WarpState>;
	explicit WarpPanel(Warp* m): Adapter(m,"Warp",24,2){
		selector(m,Warp::MODE,Warp::modes,0,2);
		selector(m,Warp::BORDER,Warp::borders,1,2);
		inputSection(8);
		videoIn(0,0,"IN");videoIn(1,1,"MAP X");videoIn(Warp::Y_MAP,2,"MAP Y");
		fieldPorts(m,16,3);resetIn(m,Warp::RESET,7);
		outputSection(1);videoOutput(0,0,1,"OUT");
	}
};

struct DistanceTransform : VideoSynthControls<4> {
	enum { INPUT_COUNT=1, CHANNEL=4, PARAMS };
	inline static constexpr std::array specs{
		EffectControl{"THRESHOLD","Threshold",0,1,.5f},
		EffectControl{"RANGE","Distance range",1,2048,64," px"},
		EffectControl{"OFFSET","Contour expansion",-1024,1024,0," px"},
		EffectControl{"SOFTNESS","Edge softness",0,128,2," px"}
	};
	inline static const std::vector<std::string> channels{"Luma","Alpha","Red","Green","Blue","Inverted luma","Inverted alpha"};
	DistanceTransform():VideoSynthControls(specs,PARAMS,1,6,0,0,0,false){
		configSwitch(CHANNEL,0,6,0,"Source channel",channels);
		configInput(0,"Mask video");
		configOutput(0,"Signed distance centered at 50%");
		configOutput(1,"Inside distance");configOutput(2,"Outside distance");
		configOutput(3,"Soft edge");configOutput(4,"Normal X");configOutput(5,"Normal Y");
	}
	void processVideo(const ProcessArgs&) override {updateControls();}
};

struct DistanceTransformState : SynthState<DistanceTransform> {
	static constexpr int outputCount = 6;
	RenderTarget scratch[2],results[6];
	Texture nearest;
	double stamp=-1;
	void releaseState() override {
		for(auto& t:scratch)t.release();
		for(auto& t:results)t.release();
		stamp=-1;nearest={};
	}
	Frame renderNode(const RenderContext& context,int out) override {
		if(readingInputs)return {{},"Distance Transform cable loop"};
		auto& m=*static_cast<DistanceTransform*>(module);
		if(m.isBypassed())return {};
		auto src=readSampledVideo(getInput(0),context);
		if(!src.texture.id)return GrayExpansion{}.forward(src,targets[0]);
		auto size=src.texture.size;
		SignalDraw sig;
		auto field=fieldFor(m,sig,context);if(field.error)return field;
		auto run=[&](RenderTarget& t,int step){
			glBindFramebuffer(GL_FRAMEBUFFER,t.fbo);
			glViewport(0,0,size.width,size.height);
			context.program.draw(Pass::DistanceTransform,size,src.texture,nearest,m.choice(DistanceTransform::CHANNEL),step,out,0,0,{},{},nullptr,&sig);
		};
		if(stamp!=context.time||!(nearest.size==size)){
			// Normalized 16-bit seed coordinates retain subpixel accuracy at 4K.
			for(auto& t:scratch)if(!t.resize(size,GL_RGBA16))return {{},"Distance buffer allocation failed"};
			nearest={};run(scratch[0],0);nearest=scratch[0].texture;
			int step=1,index=0;
			while(step<std::max(size.width,size.height))step*=2;
			auto jump=[&](int stride){
				index=1-index;run(scratch[index],stride);nearest=scratch[index].texture;
			};
			while(step>1){step/=2;jump(step);}
			jump(1); // JFA+1 local refinement
			stamp=context.time;
		}
		auto& t=results[out];
		if(!t.resize(size,GL_RGBA16))return {{},"Distance output allocation failed"};
		run(t,-1);
		return {t.texture,nullptr};
	}
};

struct DistanceTransformPanel : EvaluationPanel<VideoSynthPanel<DistanceTransform>, DistanceTransformState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<DistanceTransform>, DistanceTransformState>;
	explicit DistanceTransformPanel(DistanceTransform* m): Adapter(m,"Distance Transform",24,2){
		outlets.resize(6);
		selector(m,DistanceTransform::CHANNEL,DistanceTransform::channels,0,1,"",150);
		inputSection(1);videoIn(0,0,"IN")->kind = VideoKind::Mask;
		for(int i=0;i<4;i++){
			float x=84+64*i;
			addInput(createInputCentered<VideoPort>(Vec(x,220),m,5+i));
			addChild(new Caption(Vec(x,240),std::string("FIELD ")+char('A'+i)));
		}
		outputSection(6);
		const char* names[]={"DIST","IN","OUT","EDGE","NX","NY"};
		for(int i=0;i<6;i++)videoOutput(i,i,6,names[i],i==0 ? VideoKind::Distance : i==3 ? VideoKind::Mask : VideoKind::Image);
	}
};
} // namespace video
