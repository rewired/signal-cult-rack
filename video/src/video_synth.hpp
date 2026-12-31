#pragma once

namespace video {

template <size_t count, size_t formatIndex = count, int selectors = 1, int cvGap = count, int tailCV = 0, int extraSwitchAt = count, int extraSwitches = 0, int beforeFields = 0>
struct VideoSynthControls : CvModule<count> {
	enum { RESOLUTION = formatIndex, FREE_WIDTH, FREE_HEIGHT, AFTER_FORMAT };

	// Controls added after the original format and type selectors keep their own IDs.
	static constexpr int knobParam(int i) {
		return i < int(formatIndex) ? i : AFTER_FORMAT + selectors + i - int(formatIndex)
			+ (i >= extraSwitchAt ? extraSwitches : 0);
	}

	const std::array<EffectControl, count>& knobs;
	const int firstCv;
	static constexpr int cvIndex(int i){return i+(i>=cvGap?1+beforeFields:0)+(i>=int(count)-tailCV ? 3 : 0);}
	static constexpr int fieldIndex(int first){return first+beforeFields+(cvGap<count?cvGap:count);}
	const uint64_t wrap;
	const uint64_t stepped;
	dsp::ClockDivider sampleControls;

	VideoSynthControls(const std::array<EffectControl, count>& specs, int params, int videoInputs, int outputs,
		uint64_t wrap, uint64_t stepped = 0, int extraInputs = 0,bool format=true)
		: knobs(specs), firstCv(videoInputs), wrap(wrap), stepped(stepped) {
		this->config(params, videoInputs + count + extraInputs + 4, outputs, 0);
		for (size_t i = 0; i < count; ++i) {
			const auto& knob = knobs[i];
			this->configParam(knobParam(i), knob.min, knob.max, knob.initial, knob.name, knob.unit, 0.f, knob.displayScale)
				->snapEnabled = (stepped & (1ull << i)) != 0;
			this->configInput(firstCv + cvIndex(i), std::string(knob.name) + " CV");
		}
		if(format){
		this->configParam(RESOLUTION, 0.f, freeMode, 0.f, "Resolution preset")->snapEnabled = true;
		this->configParam(FREE_WIDTH, 1.f, dimensionLimit, 1280.f, "Free width", " px")->snapEnabled = true;
		this->configParam(FREE_HEIGHT, 1.f, dimensionLimit, 720.f, "Free height", " px")->snapEnabled = true;
		}
		sampleControls.setDivision(16);
		configureFields(~0ull);
	}

	
	int fieldId;
	// Distance Field keeps A between CV banks and B-D after the second bank.
	static constexpr bool splitFields = cvGap<count && formatIndex<count;
	static constexpr int fieldPortId(int first,int i){
		return first+i+(i && splitFields ? int(count)-tailCV-cvGap : 0);
	}
	int fieldPort(int i){return fieldPortId(fieldId,i);}
	void configureFields(uint64_t mask) {
		fieldId=splitFields?fieldIndex(firstCv):this->getNumInputs()-4;
		for(int i=0;i<4;i++)this->configInput(fieldPort(i),std::string("Field modulation video ")+char('A'+i));
		for(size_t i=0;i<count;i++)this->cv[i].field.supported=mask & (1ull<<i);
	}
	json_t* dataToJson() override {
		auto* root=CvModule<count>::dataToJson();
		auto* routes=json_array();
		for(auto& c:this->cv){
			auto& r=c.field;
			json_array_append_new(routes,json_pack("[ffffibbii]",double(r.depth),double(r.offset),double(r.low),double(r.high),int(r.channel),int(r.bipolar),int(r.invert),int(r.source),int(r.operation)));
		}
		json_object_set_new(root,"fieldRoutes",routes);
		return root;
	}
	void dataFromJson(json_t* root) override {
		CvModule<count>::dataFromJson(root);
		for(size_t i=0;i<count;i++){
			auto& r=this->cv[i].field;
			auto* row=json_array_get(json_object_get(root,"fieldRoutes"),i);
			if(json_array_size(row)<7){r.clear();continue;}
			auto num=[row](int n,float lo=0.f){return clamp(float(json_number_value(json_array_get(row,n))),lo,1.f);};
			r.source=clamp(int(json_integer_value(json_array_get(row,7))),0,3);
			r.operation=clamp(int(json_integer_value(json_array_get(row,8))),0,2);
			r.depth=num(0);r.offset=num(1,-1);r.low=num(2);r.high=num(3);
			r.channel=clamp(int(json_integer_value(json_array_get(row,4))),0,4);
			r.bipolar=json_is_true(json_array_get(row,5));r.invert=json_is_true(json_array_get(row,6));
		}
	}
	void pack(SignalDraw& s) {
		for(size_t i=0;i<count;i++){
			auto& r=this->cv[i].field;
			const auto& k=knobs[i];
			const float range=k.max-k.min;
			float base=value(i);
			auto& a=s.parameters[i];auto& b=s.routing[i];
			a={base,0,base,base}; b={};
			s.source[i]=r.source;
			if(!s.fields[r.source].id||!r.supported||this->cv[i].locked.load()||(!r.depth&&!r.offset))continue;
			float gain=range*r.depth*(r.bipolar?2:1);
			float origin=base-(r.bipolar?gain*.5f:0);
			if(r.operation==1){
				gain=base*r.depth*(r.bipolar?2:1);
				origin=base*(1-r.depth);
			}
			if(r.operation==2){
				// Full depth replaces the knob, partial depth crossfades.
				gain=range*r.depth;
				origin=base*(1-r.depth)+k.min*r.depth;
			}
			a={origin+range*r.offset+(r.invert?gain:0),gain*(r.invert?-1:1),
				k.min+range*std::min(r.low,r.high),k.min+range*std::max(r.low,r.high)};
			if(r.channel)b[r.channel-1]=1;
			else b={.2126f,.7152f,.0722f,0};
		}
	}

	bool updateControls() {
		if (!sampleControls.process())
			return false;
		for (size_t i = 0; i < count; ++i) {
			const auto& knob = knobs[i];
			this->cv[i].update(this->getParam(knobParam(i)).getValue(), this->getInput(firstCv + cvIndex(i)),
				(knob.max - knob.min) / 10.f, knob.min, knob.max, (wrap & (1ull << i)) != 0,
				(stepped & (1ull << i)) != 0);
		}
		return true;
	}

	float value(int i) { return this->cv[i].value(this->getParam(knobParam(i)).getValue()); }
	int choice(int i) {
		return clamp(static_cast<int>(std::round(this->getParam(i).getValue())), 0,
			static_cast<int>(this->getParamQuantity(i)->getMaxValue()));
	}

	int resolutionMode() { return clamp(static_cast<int>(this->getParam(RESOLUTION).getValue()), 0, freeMode); }
	Size freeSize() {
		return {clamp(static_cast<int>(this->getParam(FREE_WIDTH).getValue()), 1, dimensionLimit),
			clamp(static_cast<int>(this->getParam(FREE_HEIGHT).getValue()), 1, dimensionLimit)};
	}
	Size resolution() {
		const int mode = resolutionMode();
		return mode == freeMode ? freeSize() : presets[mode].size;
	}
};

// Legacy panels still use their port adapter. Detached 2D evaluators
// resolve video and field inputs through graph endpoints.
template<class Input>
static Frame synthInput(Input input,const RenderContext& context) {
	if constexpr (std::is_same_v<Input,GraphInput>)
		return readSampledVideo(input,context);
	else
		return readVideo(input,context);
}

template<class Node>
inline Frame readSynthInputs(Node& node, const RenderContext& context, Size fallback,
	Texture* inputs, int count, Size& size) {
	size = {};
	for (int i = 0; i < count; ++i) {
		const Frame frame = synthInput(node.getInput(i), context);
		if (frame.error)
			return frame;
		inputs[i] = frame.texture;
		if (frame.texture.id && size.width == 0)
			size = frame.texture.size;
	}
	size = context.format.canvas(size.width ? size : fallback);
	return {};
}

template<class ModuleType, class Owner>
struct SynthInputs {
	Size currentSize;
	bool readingInputs = false;

	Frame fieldFor(ModuleType& m,SignalDraw& signal,const RenderContext& context){
		if(readingInputs)return {{},"Field cable loop"};
		readingInputs=true;
		for(int i=0;i<4;i++){
			Frame f=synthInput(static_cast<Owner&>(*this).getInput(m.fieldPort(i)),context);
			if(f.error){readingInputs=false;return f;}
			signal.fields[i]=f.texture;
		}
		readingInputs=false;
		m.pack(signal);
		return {};
	}

	Frame readInputs(const RenderContext& context, Size fallback, Texture* inputs, int count) {
		readingInputs = true;
		const Frame frame = readSynthInputs(static_cast<Owner&>(*this), context, fallback, inputs, count, currentSize);
		readingInputs = false;
		return frame;
	}
};

template<class ModuleType>
struct SynthState : SampledState, SynthInputs<ModuleType, SynthState<ModuleType>> {
	bool accepts(int port) const {
		if (port < ModuleType::INPUT_COUNT) return true;
		auto* m = static_cast<ModuleType*>(module);
		for (int i = 0; i < 4; ++i)
			if (port == m->fieldPort(i)) return true;
		return false;
	}
};

template<class ModuleType>
struct VideoSynthPanel : VideoNode, SynthInputs<ModuleType, VideoSynthPanel<ModuleType>> {
	VideoSynthPanel(ModuleType* synth, const char* name, int hp=36,int columns=0, bool customLayout=false) : VideoNode(synth,hp,name) {
		if(customLayout)return;
		int cols=columns?columns:hp/12, rows=(ModuleType::specs.size()+cols-1)/cols;
		for(int c=0;c<cols;c++){
			int len=std::min(rows,int(ModuleType::specs.size())-c*rows);
			if(len>0)controlBank(inset+180*c,156,len);
		}
		for(int i=0;i<int(ModuleType::specs.size());i++)
			cvRow(synth,ModuleType::knobParam(i),ModuleType::INPUT_COUNT+ModuleType::cvIndex(i),synth?&synth->cv[i]:nullptr,
				i%rows,ModuleType::specs[i].caption,1.f,180*(i/rows));
		if(!columns)selectionButton(*this,Vec(inset,254),Vec(box.size.x-24,choiceHeight),[synth] {
			auto project=currentProjectFormat();
			if(project.master>=0)return "Master  "+sizeLabel(project.size);
			int mode=synth?synth->resolutionMode():0;
			Size size=synth?synth->resolution():presets[0].size;
			return std::string(mode==freeMode?"Free":presets[mode].ratio)+"  "+sizeLabel(size);
		},[synth]{if(synth&&currentProjectFormat().master<0)openResolutions(synth);});
	}
	void selector(ModuleType* m,int id,const std::vector<std::string>& labels,int i,int count,const char* prefix="",float y=225){
		float pitch=(this->box.size.x-18)/count;
		selectionButton(*this,Vec(12+i*pitch,y),Vec(pitch-6,23),[m,id,&labels,prefix]{
			return std::string(prefix)+labels[m?m->choice(id):0];
		},[m,id,&labels]{if(m)parameterMenu(m,id,labels);});
	}
	void fieldPorts(ModuleType* m,int first,int slot){
		static const char* labels[]={"FLD A","FLD B","FLD C","FLD D"};
		for(int i=0;i<4;i++)this->videoIn(m?m->fieldPort(i):ModuleType::fieldPortId(first,i),slot+i,labels[i]);
	}
};

struct FieldOscillator : VideoSynthControls<18> {
	enum { FREQUENCY, FINE, ANGLE, PHASE, RATE, AMPLITUDE, SHAPE, PM_AMOUNT };
	enum { WAVE = AFTER_FORMAT, MODE, WAVE_B, PARAMS };
	enum { RAMP, SYNC, FM, PM, AM, MIX, TABLE, INPUT_COUNT, AUDIO=INPUT_COUNT+18 };
	enum { OUT, SINE, SQUARE, SAW, OUTPUT_COUNT };
	enum { HORIZONTAL, VERTICAL, ANGLED, LFO };
	inline static constexpr std::array specs{
		EffectControl{"FREQ", "Frequency", .25f, 128.f, 4.f, " cycles"},
		EffectControl{"FINE", "Fine frequency", -1.f, 1.f, 0.f, " cycles"},
		EffectControl{"ANGLE", "Scan angle", -180.f, 180.f, 0.f, "°"},
		EffectControl{"PHASE", "Phase", 0.f, 1.f, 0.f, "°", 360.f},
		EffectControl{"RATE", "Roll or LFO rate", -4.f, 4.f, 0.f, " Hz"},
		EffectControl{"AMP", "Amplitude", 0.f, 1.f, 1.f, "%", 100.f},
		EffectControl{"SHAPE", "Wave shape", .02f, .98f, .5f, "%", 100.f},
		EffectControl{"PM AMT", "Phase modulation amount", 0.f, 4.f, 1.f, " turns"},
		EffectControl{"MORPH","Wave morph",0,1,0},
		EffectControl{"SKEW","Skew",-.98f,.98f,0},
		EffectControl{"BEND","Phase distortion",-1,1,0},
		EffectControl{"SUB","Subharmonic amount",0,1,0},
		EffectControl{"DETUNE","Voice detune",0,1,.05f},
		EffectControl{"VOICES","Voice count",1,5,1},
		EffectControl{"RED","Red phase",-1,1,0},
		EffectControl{"GREEN","Green phase",-1,1,0},
		EffectControl{"BLUE","Blue phase",-1,1,0},
		EffectControl{"ROW","Wavetable row",0,1,.5f},
	};
	inline static const std::vector<std::string> waves{"Pulse", "Heartbeat", "Ramp up", "Triangle", "Sine", "Ramp down", "Log","Wavetable","Audio"};
	inline static const std::vector<std::string> modes{"H sync", "V sync", "Angle", "LFO"};

		std::array<std::atomic<float>,8192> samples{};
	std::atomic<int> head{0};
	double phase = 0.0;
	TimedValue<double> position{0.0};
	void snapshotMotion(int64_t frame) override { position.sampleAt(frame); }

	FieldOscillator() : VideoSynthControls(specs, PARAMS, INPUT_COUNT, OUTPUT_COUNT, (1u << ANGLE) | (1u << PHASE),1u<<13,1) {
		configureFields(~((1u<<2)|(1u<<4)));
		for(auto& f:samples)f.store(0);
		configInput(AUDIO,"Audio carrier ±5 V");
		configSwitch(WAVE_B,0,waves.size()-1,3,"Morph target",waves);
		const char* inputs[] = {"Ramp video", "Hard sync video", "Frequency modulation video",
			"Phase modulation video", "Amplitude modulation video", "Mix video","Wavetable video"};
		const char* outputs[] = {"Selected waveform", "Sine", "Square", "Saw"};
		for (int i = 0; i < INPUT_COUNT; ++i)
			configInput(i, inputs[i]);
		for (int i = 0; i < OUTPUT_COUNT; ++i)
			configOutput(i, outputs[i]);
		configSwitch(WAVE, 0.f, waves.size() - 1, 4.f, "Waveform", waves);
		configSwitch(MODE, 0.f, modes.size() - 1, 0.f, "Oscillator mode", modes);
		configBypass(MIX, OUT);
	}

	float frequency() { return std::max(.01f, value(FREQUENCY) + value(FINE)); }

	void processVideo(const ProcessArgs& args) override {
		if(getInput(AUDIO).isConnected()){
			int h=head.load(std::memory_order_relaxed);
			const float raw = getInput(AUDIO).getVoltage();
			const float safe = std::isfinite(raw) ? raw : 0.f;
			samples[h].store(clamp(.5f+.1f*safe,0.f,1.f),std::memory_order_relaxed);
			head.store((h+1)%8192,std::memory_order_release);
		}
		if (updateControls()) {
			const float rate = value(RATE) * (choice(MODE) == LFO ? 1.f : frequency());
			phase += rate * sampleControls.getDivision() * static_cast<double>(args.sampleTime);
			position.store(phase, std::memory_order_relaxed);
		}
	}
};

struct FieldOscillatorState : SynthState<FieldOscillator> {
	using Osc = FieldOscillator;
	static constexpr int outputCount = 4;
	std::array<Texture, Osc::INPUT_COUNT> inputs{};
	std::array<RenderTarget, 2> modulationField;
	SignalDraw signal;
	RenderTarget audio;
	Frame status;
	double preparedAt = std::numeric_limits<double>::quiet_NaN();
	double clockPosition = 0.0;
	int clockIndex = -1;
	float frequency = 0.f;
	float phase = 0.f;
	float angle = 0.f;

	void drawPass(const RenderContext& context, Pass pass) {
		context.program.draw(pass, currentSize, inputs[Osc::RAMP], inputs[Osc::SYNC], 0,
			frequency, phase, angle, 0.f, inputs[Osc::FM], inputs[Osc::PM], nullptr, &signal);
	}

	bool spatialModulation(const RenderContext& context, bool stable) {
		const ScanField field = scanField(currentSize, angle, stable);
		auto& front = modulationField[0];
		auto& back = modulationField[1];
		if (!front.resize(field.size, GL_RG32F) || !back.resize(field.size, GL_RG32F))
			return false;
		signal.details = {static_cast<float>(field.size.width), static_cast<float>(field.size.height), field.step, 0.f};
		glBindFramebuffer(GL_FRAMEBUFFER, front.fbo);
		glViewport(0, 0, field.size.width, field.size.height);
		drawPass(context, Pass::OscillatorScan);
		signal.auxiliary[2] = runScanPrefix(context.program, &front, &back);
		clockIndex = -1;
		return true;
	}

	bool temporalModulation(const RenderContext& context, double position) {
		if (clockIndex >= 0 && modulationField[clockIndex].texture.size != currentSize)
			clockIndex = -1;
		const int next = clockIndex == 0 ? 1 : 0;
		auto& target = modulationField[next];
		if (!target.resize(currentSize, GL_RG32F))
			return false;
		if (clockIndex >= 0) {
			signal.auxiliary[2] = modulationField[clockIndex].texture;
			signal.details[3] = static_cast<float>(position - clockPosition);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, currentSize.width, currentSize.height);
		drawPass(context, Pass::OscillatorClock);
		signal.auxiliary[2] = target.texture;
		clockIndex = next;
		clockPosition = position;
		return true;
	}

	void prepare(const RenderContext& context, Osc& osc) {
		preparedAt = context.time;
		status = readInputs(context, osc.resolution(), inputs.data(), inputs.size());
		if (status.error)
			return;
		const int mode = osc.choice(Osc::MODE);
		frequency = osc.frequency();
		phase = osc.value(Osc::PHASE);
		angle = mode == Osc::VERTICAL ? -1.570796327f
			: (mode == Osc::ANGLED ? -osc.value(Osc::ANGLE) * 0.017453293f : 0.f);
		const double position = osc.position.load(std::memory_order_relaxed);
		signal = {};
		status=fieldFor(osc,signal,context);
		if(status.error)return;
		signal.auxiliary[0] = inputs[Osc::AM];
		signal.auxiliary[1] = inputs[Osc::MIX];
		signal.options = {mode, osc.choice(Osc::WAVE), 0, 0};
		signal.values = {osc.value(Osc::SHAPE), osc.value(Osc::AMPLITUDE), osc.value(Osc::PM_AMOUNT),
			static_cast<float>(position - std::floor(position))};
		if (inputs[Osc::SYNC].id || inputs[Osc::FM].id) {
			const bool ready = mode == Osc::LFO ? temporalModulation(context, position)
				: spatialModulation(context, mode == Osc::ANGLED && osc.cv[Osc::ANGLE].connected.load(std::memory_order_relaxed));
			if (!ready)
				status = {{}, "Could not allocate oscillator modulation"};
		} else {
			clockIndex = -1;
			for (auto& target : modulationField)
				target.release();
		}
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (readingInputs)
			return {{}, "Cable loop. Use Feedback for frame history."};
		auto& osc = *static_cast<Osc*>(module);
		if (osc.isBypassed()) {
			preparedAt = std::numeric_limits<double>::quiet_NaN();
			clockIndex = -1;
			return output == Osc::OUT ? readVideo(getInput(Osc::MIX), context) : Frame{};
		}
		if (preparedAt != context.time)
			prepare(context, osc);
		if (status.error)
			return status;
		auto& target = targets[output];
		if (!target.resize(currentSize, pointwise::useReference ? GL_RGBA16 : pointwise::format<pointwise::Oscillator>()))
			return {{}, "Could not allocate oscillator frame"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, currentSize.width, currentSize.height);
		const int waveB = osc.choice(Osc::WAVE_B);
		signal.table=inputs[Osc::TABLE];
		if(osc.getInput(Osc::AUDIO).isConnected()&&(signal.options[1]==8||waveB==8)){
			std::array<float,2048> buffer;
			int h=osc.head.load(std::memory_order_acquire);
			for(int i=0;i<2048;i++)buffer[i]=osc.samples[(h+6144+i)%8192].load(std::memory_order_relaxed);
			if(!audio.resize({2048,1},GL_R32F))return {{},"Audio texture allocation failed"};
			glBindTexture(GL_TEXTURE_2D,audio.texture.id);
			glTexSubImage2D(GL_TEXTURE_2D,0,0,0,2048,1,GL_RED,GL_FLOAT,buffer.data());
			signal.audioTable=audio.texture;
			glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		}
		if (pointwise::useReference) {
			signal.options[2] = output;
			signal.options[3] = waveB;
			drawPass(context, Pass::FieldOscillator);
		} else {
			const pointwise::Oscillator op{{}, frequency, phase, angle, signal.options[0], signal.options[1], waveB, output};
			pointwise::draw(context.program, currentSize, op, inputs[Osc::RAMP], inputs[Osc::SYNC],
				inputs[Osc::FM], inputs[Osc::PM], signal);
		}
		return {target.texture, nullptr};
	}

	void releaseState() override {
		audio.release();
		for (auto& target : modulationField)
			target.release();
		preparedAt = std::numeric_limits<double>::quiet_NaN();
		clockIndex = -1;
	}
};

struct FieldOscillatorPanel : EvaluationPanel<VideoSynthPanel<FieldOscillator>, FieldOscillatorState> {
	using Adapter = EvaluationPanel<VideoSynthPanel<FieldOscillator>, FieldOscillatorState>;
	using Osc = FieldOscillator;
	explicit FieldOscillatorPanel(Osc* osc) : Adapter(osc, "Field Oscillator",36,3,true) {
		const char* inputsText[]={"RAMP","SYNC","FM","PM","AM","MIX","TABLE","AUDIO","FLD A","FLD B","FLD C","FLD D"};
		addChild(new Caption(Vec(55,groupTitleY),"INPUTS"));
		addChild(new Section({Vec(12,60),Vec(86,276)},Section::InputArea));
		for(int i=0;i<12;i++){
			int id=i<7?i:Osc::AUDIO+i-7;
			Vec at(34+42*(i/6),77+46*(i%6));
			if(id==Osc::AUDIO)addInput(createInputCentered<CvPort>(at,osc,id));
			else addInput(createInputCentered<VideoPort>(at,osc,id));
			addChild(new Caption(at.plus(Vec(0,18)),inputsText[i]));
		}
		const char* sections[]={"OSCILLATOR","SHAPING","VOICES / RGB"};
		for(int c=0;c<3;c++){
			float x=107+122*c;
			addChild(new Caption(Vec(x+57,groupTitleY),sections[c]));
			addChild(new Section({Vec(x,60),Vec(114,204)},Section::Controls,6));
			for(int row=0;row<6;row++){
				int i=c*6+row;
				float y=77+34*row;
				addInput(createInputCentered<CvPort>(Vec(x+15,y),osc,Osc::INPUT_COUNT+i));
				auto* knob=createParamCentered<CvKnob>(Vec(x+99,y),osc,i);
				registerCvRow(getInput(Osc::INPUT_COUNT+i),x+99,{knob});
				knob->modulation=osc?&osc->cv[i]:nullptr;
				knob->span=1.f;
				addParam(knob);
				addChild(new Caption(Vec(x+32,y),Osc::specs[i].caption,NVG_ALIGN_LEFT));
			}
		}
		auto choice=[this,osc](int id,const std::vector<std::string>& labels,Vec at,const char* prefix){
			selectionButton(*this,at,Vec(175,choiceHeight),[osc,id,&labels,prefix]{
				return std::string(prefix)+labels[osc?osc->choice(id):id==Osc::WAVE?4:id==Osc::WAVE_B?3:0];
			},[osc,id,&labels]{if(osc)parameterMenu(osc,id,labels);});
		};
		choice(Osc::WAVE,Osc::waves,Vec(107,278),"A ");
		choice(Osc::WAVE_B,Osc::waves,Vec(290,278),"B ");
		choice(Osc::MODE,Osc::modes,Vec(107,312),"");
		selectionButton(*this,Vec(290,312),Vec(175,choiceHeight),[osc]{
			auto project=currentProjectFormat();
			return sizeLabel(project.master>=0?project.size:osc?osc->resolution():presets[0].size);
		},[osc]{if(osc&&currentProjectFormat().master<0)openResolutions(osc);});
		addChild(new Caption(Vec(501,groupTitleY),"OUTPUTS"));
		addChild(new Section({Vec(474,60),Vec(54,184)},Section::OutputArea));
		const char* outputsText[]={"OUT","SINE","SQR","SAW"};
		for(int i=0;i<Osc::OUTPUT_COUNT;i++){
			Vec at(501,77+46*i);
			addOutput(createOutputCentered<VideoPort>(at,osc,i));
			addChild(new Caption(at.plus(Vec(0,18)),outputsText[i],NVG_ALIGN_CENTER,true));
		}
	}
};


} // namespace video
