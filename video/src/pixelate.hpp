#pragma once
namespace video {

struct Pixelate : VideoSynthControls<7> {
	enum { INPUT_COUNT=1, RESET=8, LINK=7, SAMPLE, PARAMS };
	inline static constexpr std::array specs{
		EffectControl{"BLOCK X","Block width",1,512,24," px"},
		EffectControl{"BLOCK Y","Block height",1,512,16," px"},
		EffectControl{"OFFSET X","Grid offset X",-1,1,0,"%",100},
		EffectControl{"OFFSET Y","Grid offset Y",-1,1,0,"%",100},
		EffectControl{"ROTATE","Grid rotation",-180,180,0,"°"},
		EffectControl{"SCROLL","Grid scroll",-4,4,0," Hz"},
		EffectControl{"MIX","Wet mix",0,1,1,"%",100}
	};
	inline static const std::vector<std::string> shapes{"Square","Rectangle"};
	inline static const std::vector<std::string> sampling{"Center","Average 4","Average 16"};
	EffectReset effectReset;
	double phase=0;
	TimedValue<float> drift{0.f};
	Pixelate():VideoSynthControls(specs,PARAMS,1,1,1u<<4,3,1,false){
		configureFields(~(1u<<5));
		configSwitch(LINK,0,1,0,"Grid shape",shapes);
		configSwitch(SAMPLE,0,2,0,"Block sampling",sampling);
		configInput(0,"Source video");
		configInput(RESET,"Reset scroll phase");
		configOutput(0,"Pixelated video");
		configBypass(0,0);
	}
	void snapshotMotion(int64_t f) override {drift.sampleAt(f);}
	void processVideo(const ProcessArgs& args) override {
		auto before=effectReset.revision.load();
		effectReset.process(getInput(RESET));
		if(before!=effectReset.revision.load()){phase=0;drift.store(0,std::memory_order_relaxed);}
		if(!updateControls())return;
		phase+=value(5)*args.sampleTime*sampleControls.getDivision();
		phase-=std::floor(phase);
		drift.store(float(phase),std::memory_order_relaxed);
	}
};

struct PixelateState : SynthState<Pixelate> {
	static constexpr int outputCount = 1;
	Frame renderNode(const RenderContext& context,int) override {
		auto& m=*static_cast<Pixelate*>(module);
		if(m.isBypassed())return readVideo(getInput(0),context);
		auto src=readSampledVideo(getInput(0),context);
		if(!src.texture.id)return src;
		SignalDraw sig;
		auto f=fieldFor(m,sig,context);if(f.error)return f;
		auto& dest=targets[0];auto size=src.texture.size;
		if(!dest.resize(size,GL_RGBA16))return {{},"Pixelate allocation failed"};
		glBindFramebuffer(GL_FRAMEBUFFER,dest.fbo);
		glViewport(0,0,size.width,size.height);
		context.program.draw(Pass::Pixelate,size,src.texture,{},m.choice(Pixelate::SAMPLE),m.choice(Pixelate::LINK),
			m.drift.load(std::memory_order_relaxed),0,0,{},{},nullptr,&sig);
		return {dest.texture,nullptr};
	}
};

struct PixelatePanel : EvaluationPanel<VideoSynthPanel<Pixelate>, PixelateState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<Pixelate>, PixelateState>;
	explicit PixelatePanel(Pixelate* m): Adapter(m,"Pixelate",24,2){
		selector(m,Pixelate::LINK,Pixelate::shapes,0,2,"",188);
		selector(m,Pixelate::SAMPLE,Pixelate::sampling,1,2,"",188);
		inputSection(6);videoIn(0,0,"IN");fieldPorts(m,9,1);resetIn(m,Pixelate::RESET,5);
		outputSection(1);videoOutput(0,0,1,"OUT");
	}
};
} // namespace video
