#pragma once
namespace video {

struct TransferFunction : VideoSynthControls<6> {
	enum { INPUT_COUNT=1, RESET=7, MODE=6, CHANNEL, PARAMS };
	inline static constexpr std::array specs{
		EffectControl{"AMOUNT","Amount",1,16,4},
		EffectControl{"BIAS","Bias",-1,1,0},
		EffectControl{"MIX","Wet mix",0,1,1},
		EffectControl{"RED","Red gain",0,2,1},
		EffectControl{"GREEN","Green gain",0,2,1},
		EffectControl{"BLUE","Blue gain",0,2,1}
	};
	inline static const std::vector<std::string> modes{"Fold","Sine fold","Wrap","Steps","Exponential","Logarithmic","Sigmoid","Posterize","Quantize","Solarize","Rectify","Curve"};
	inline static const std::vector<std::string> channels{"RGB","Red","Green","Blue"};
	std::array<TonePoints<1>,4> curves{identityCurve,identityCurve,identityCurve,identityCurve};
	unsigned revision=0;
	EffectReset effectReset;
	TransferFunction():VideoSynthControls(specs,PARAMS,1,1,0,0,1,false){
		configSwitch(MODE,0,modes.size()-1,0,"Transfer",modes);
		configSwitch(CHANNEL,0,3,0,"Edit curve",channels);
		configInput(0,"Source video");configInput(RESET,"Reset histogram trigger");
		configOutput(0,"Mapped video");configBypass(0,0);
	}
	void processVideo(const ProcessArgs&) override {updateControls();effectReset.process(getInput(RESET));}
	json_t* dataToJson() override {
		auto* root=VideoSynthControls::dataToJson();
		auto* a=json_array();
		for(auto& c:curves)json_array_append_new(a,tonePointsToJson(c));
		json_object_set_new(root,"curves",a);
		return root;
	}
	void dataFromJson(json_t* root) override {
		VideoSynthControls::dataFromJson(root);
		for(int i=0;i<4;i++)curves[i]=tonePointsFromJson(json_array_get(json_object_get(root,"curves"),i),identityCurve);
		++revision;
	}
	void onReset(const ResetEvent& e) override {
		VideoSynthControls::onReset(e);curves.fill(identityCurve);++revision;
	}
};

struct Histogram : widget::Widget {
	const std::array<int,64>& bins;
	explicit Histogram(const std::array<int,64>& values) : bins(values) {}
	void draw(const DrawArgs& args) override {
		auto* vg=args.vg;
		nvgBeginPath(vg);nvgRoundedRect(vg,0,0,box.size.x,box.size.y,4);
		nvgFillColor(vg,rgb(0x101012));nvgFill(vg);
		float peak=std::max(1,*std::max_element(bins.begin(),bins.end()));
		float w=(box.size.x-12)/64;
		nvgBeginPath(vg);
		for(int i=0;i<64;i++){
			float h=(box.size.y-14)*std::sqrt(bins[i]/peak);
			nvgRect(vg,6+i*w,box.size.y-7-h,w-.35f,h);
		}
		nvgFillColor(vg,brandRed(true));nvgFill(vg);
	}
};

struct TransferFunctionState : SynthState<TransferFunction> {
	using T = TransferFunction;
	static constexpr int outputCount = 1;
	RenderTarget lut,small;
	std::array<int,64> bins{};
	double last=-1;
	unsigned updated=~0u;
	LiveRead readback;
	void resetVideo() override {readback.release();bins.fill(0);last=-1;}
	Frame renderNode(const RenderContext& context,int) override {
		auto& m=*static_cast<T*>(module);
		if(m.isBypassed())return readVideo(getInput(0),context);
		auto src=readSampledVideo(getInput(0),context);
		if(!src.texture.id)return src;
		SignalDraw s;
		auto f=fieldFor(m,s,context);if(f.error)return f;
		currentSize=src.texture.size;
		if(m.choice(T::MODE)==11 && (!lut.texture.id||updated!=m.revision)){
			if(!lut.resize({1024,1},GL_RGBA16))return {{},"Curve allocation failed"};
			std::array<float,4096> pixels{};
			for(int i=0;i<1024;i++){
				float x=curveValue(m.curves[0],i/1023.f);
				for(int j=0;j<3;j++)pixels[4*i+j]=curveValue(m.curves[j+1],x);
			}
			glBindTexture(GL_TEXTURE_2D,lut.texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1024,1,GL_RGBA,GL_FLOAT,pixels.data());
			updated=m.revision;
		}
		auto& out=targets[0];
		if (pointwise::useReference) {
			if(!out.resize(currentSize,GL_RGBA16))return {{},"Transfer allocation failed"};
			glBindFramebuffer(GL_FRAMEBUFFER,out.fbo);glViewport(0,0,currentSize.width,currentSize.height);
			context.program.draw(Pass::TransferFunction,currentSize,src.texture,lut.texture,m.choice(T::MODE),0,0,0,0,{},{},nullptr,&s);
		} else {
			const pointwise::Transfer op{pointwise::Transfer::Mode(m.choice(T::MODE))};
			auto frame = pointwise::render(context.program, out, currentSize, op,
				"Transfer allocation failed", src.texture, lut.texture, s);
			if (frame.error) return frame;
		}
		if(!context.offline && (last<0||std::abs(context.time-last)>=.15)&&small.resize({80,45},GL_RGBA8)){
			last=context.time;
			glBindFramebuffer(GL_READ_FRAMEBUFFER,out.fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,small.fbo);
			glBlitFramebuffer(0,0,currentSize.width,currentSize.height,0,0,80,45,GL_COLOR_BUFFER_BIT,GL_NEAREST);
			glBindFramebuffer(GL_FRAMEBUFFER,small.fbo);
			std::array<unsigned char,80*45*4> pixels;
			if(!readback.read({80,45},GL_RGBA,GL_UNSIGNED_BYTE,pixels.data(),sizeof(pixels),true))return {out.texture,nullptr};
			bins.fill(0);
			for(size_t i=0;i<pixels.size();i+=4)++bins[(54*pixels[i]+183*pixels[i+1]+19*pixels[i+2])/1024];
		}
		return {out.texture,nullptr};
	}
	void releaseState() override {
		readback.release();lut.release();small.release();
	}
};

struct TransferFunctionPanel : EvaluationPanel<VideoSynthPanel<TransferFunction>, TransferFunctionState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<TransferFunction>, TransferFunctionState>;
	using T=TransferFunction;
	explicit TransferFunctionPanel(T* m): Adapter(m,"Transfer Function",36,1){
		selector(m,T::MODE,T::modes,0,2);
		selector(m,T::CHANNEL,T::channels,1,2,"Edit ");
		auto* editor=new ToneEditor<1>(*this,identityCurve);
		editor->box={Vec(183,60),Vec(168,162)};
		if(m){
			editor->resolve=[m]()->TonePoints<1>&{return m->curves[m->choice(T::CHANNEL)];};
			editor->revision=&m->revision;
		}
		addChild(editor);
		addChild(new Caption(Vec(267,51),"CUSTOM CURVE"));
		addChild(new Caption(Vec(446,51),"OUTPUT HISTOGRAM"));
		auto* histogram=new Histogram(renderer.bins);histogram->box={Vec(362,60),Vec(166,162)};addChild(histogram);
		inputSection(6);videoIn(0,0,"IN");fieldPorts(m,8,1);resetIn(m,T::RESET,5);
		outputSection(1);videoOutput(0,0,1,"OUT");
	}
};
} // namespace video
