#pragma once

namespace video {

struct BucketRot : ResettableEffect<PresetCvModule<11>> {
	enum { MEMORY, AREA, AMOUNT, RATE, FEEDBACK, DAMAGE, SPAN, DECAY, EVERY, LFO, TAP,
		RIDE, WAVE, REVERSE, WAVE_REVERSE, FINAL_ONLY, MOTION, PARAMS };
	enum { IMAGE, RESET, CLOCK_IN, FIRST_CV };
	struct Field { const char* name; float lo, hi, initial; bool snap; };
	inline static constexpr Field fields[] = {
		{"Memory",1,3,2,true}, {"Area",1,8,8,true}, {"Amount",0,1,.9f,false},
		{"Clock",1,30,12,true}, {"Feedback",0,.95f,.3f,false}, {"Damage",0,1,.6f,false},
		{"Travel",1,64,12,true}, {"Decay",0,1,.06f,false}, {"Every",1,16,2,true},
		{"LFO rate",.02f,2,.2f,false}, {"Tap",1,64,16,true}
	};
	inline static const std::vector<std::string> motions{"Step right","Step left","Random","LFO"};
	inline static constexpr const char* presets[]{"Counterflow","Packet Train","Wandering Wave","Sine Drift"};
	dsp::SchmittTrigger pulse;
	TimedValue<uint64_t> pulses;
	uint64_t count = 0;

	BucketRot() {
		config(PARAMS, FIRST_CV + RIDE, 1, 0);
		configInput(IMAGE,"Video");
		configInput(RESET,"Clear delay");
		configInput(CLOCK_IN,"External transfer clock");
		configOutput(0,"Delayed video");
		configBypass(IMAGE,0);
		for (int i=0; i<RIDE; ++i) {
			auto f = fields[i];
			configParam(i,f.lo,f.hi,f.initial,f.name,(i==RATE || i==LFO) ? " Hz" : "")->snapEnabled = f.snap;
			configInput(FIRST_CV+i,std::string(f.name)+" CV");
		}
		configSwitch(RIDE,0,1,1,"Ride",{"Off","On"});
		configSwitch(WAVE,0,1,1,"Wave",{"Off","On"});
		configSwitch(REVERSE,0,1,0,"Signal direction",{"Right","Left"});
		configSwitch(WAVE_REVERSE,0,1,1,"Wave direction",{"Right","Left"});
		configSwitch(FINAL_ONLY,0,1,0,"Final only",{"Off","On"});
		configSwitch(MOTION,0,3,0,"Trigger motion",motions);
	}
	void processVideo(const ProcessArgs& args) override {
		effectReset.process(getInput(RESET));
		if (pulse.process(getInput(CLOCK_IN).getVoltage(),.1f,1.f))
			pulses.store(++count,std::memory_order_relaxed);
		if (args.frame % 16) return;
		for (int i=0; i<RIDE; ++i) {
			auto f=fields[i];
			cv[i].update(getParam(i).getValue(),getInput(FIRST_CV+i),.1f*(f.hi-f.lo),f.lo,f.hi,false,f.snap);
		}
	}
	void snapshotMotion(int64_t at) override { pulses.sampleAt(at); }
	float v(int i) { return i<RIDE ? cv[i].value(getParam(i).getValue()) : getParam(i).getValue(); }
	int tap() { return v(FINAL_ONLY) ? (v(REVERSE) ? 0 : 63) : clamp(int(std::round(v(TAP))) - 1, 0, 63); }
	static float setting(int preset, int i) {
		if (preset==1) {
			if (i==WAVE) return 0;
			if (i==EVERY) return 4;
			if (i==SPAN) return 24;
			if (i==DECAY) return .02f;
		} else if (preset==2) {
			if (i==RIDE || i==WAVE_REVERSE) return 0;
			if (i==SPAN) return 20;
			if (i==EVERY) return 3;
			if (i==FEEDBACK) return .5f;
			if (i==MOTION) return 2;
		} else if (preset==3) {
			if (i==REVERSE) return 1;
			if (i==WAVE_REVERSE) return 0;
			if (i==SPAN) return 18;
			if (i==LFO) return .16f;
			if (i==MOTION) return 3;
		}
		return i<RIDE ? fields[i].initial : float(i==RIDE || i==WAVE || i==WAVE_REVERSE);
	}
	std::string nameOfPreset() {
		for (int p=0; p<4; ++p) {
			int i=0;
			while (i<PARAMS && std::abs(getParam(i).getValue()-setting(p,i))<1e-5f) ++i;
			if (i==PARAMS) return presets[p];
		}
		return "Custom";
	}
};

// The stage order changes, the textures never move.
struct BucketChain {
	struct Disturbance { int cell=0, life=0; float level=0; };
	struct Packet { int slot=0; bool filled=false; Disturbance ride; };
	std::array<Packet,64> packets{};
	std::vector<Disturbance> waves;
	int cursor=-1, motion=-1;
	uint32_t seed=13579;
	uint64_t ticks=0;
	double seconds=0.;
	BucketChain() { for (int i=0;i<64;++i) packets[i].slot=i; }
	float waveAt(int i) const {
		float sum=0;
		for (auto& w:waves) if (w.cell==i) sum+=w.level;
		return std::min(sum,1.f);
	}
	int advance(BucketRot& m, double interval) {
		using B=BucketRot;
		bool reverse=m.v(B::REVERSE);
		std::rotate(packets.begin(),packets.begin()+(reverse?1:63),packets.end());
		auto& fresh=packets[reverse?63:0];
		fresh.filled=true;
		fresh.ride={};
		float retain=1.f-m.v(B::DECAY);
		for (auto& p:packets) {
			if (p.ride.life && --p.ride.life) p.ride.level*=retain;
			else p.ride.level=0;
		}
		for (auto& w:waves) {
			w.cell+=m.v(B::WAVE_REVERSE)?-1:1;
			--w.life;
			w.level*=retain;
		}
		waves.erase(std::remove_if(waves.begin(),waves.end(),[](const auto& w){
			return w.life<=0 || w.cell<0 || w.cell>=64;
		}),waves.end());
		const int every = std::max(1, int(std::round(m.v(B::EVERY))));
		if (ticks % every == 0) {
			int mode=int(m.v(B::MOTION));
			if (motion!=mode) { cursor=-1; motion=mode; }
			if (mode==2) {
				seed=seed*1664525u+1013904223u;
				cursor=(seed>>16)%64;
			} else if (mode==3)
				cursor=int(std::round((std::sin(seconds*m.v(B::LFO)*6.28318530718)+1.)*31.5));
			else if (mode==1) cursor=cursor<0?63:(cursor+63)%64;
			else cursor=(cursor+1)%64;
			Disturbance d{cursor,int(m.v(B::SPAN)),1.f};
			if (m.v(B::RIDE)) packets[cursor].ride=d;
			if (m.v(B::WAVE)) waves.push_back(d);
		}
		++ticks;
		seconds+=interval;
		return fresh.slot;
	}
};

struct BucketRotState : SampledState {
	using B = BucketRot;
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port < 1; }
	BucketChain chain;
	std::array<RenderTarget,64> memory;
	double last=-1, accumulator=0, lastPulse=-1;
	uint64_t seen=0;
	int scale=0;
	bool solo=false, external=false;
	void resetVideo() override {
		chain=BucketChain{};
		last=lastPulse=-1;
		accumulator=0;
		external=false;
	}
	void releaseState() override {
		for (auto& t:memory) t.release();
		resetVideo();
	}
	Frame renderNode(const RenderContext& context,int) override {
		auto& m=*static_cast<B*>(module);
		if (m.isBypassed()) { resetVideo(); return readVideo(getInput(B::IMAGE),context); }
		auto input=readSampledVideo(getInput(B::IMAGE),context);
		if (!input.texture.id) { resetVideo(); return input; }
		const Size size=input.texture.size;
		bool finalOnly=m.v(B::FINAL_ONLY);
		if (scale!=int(m.v(B::MEMORY)) || targets[0].texture.size!=size) {
			scale=int(m.v(B::MEMORY));
			for (auto& t:memory) t.release();
			resetVideo();
		}
		if (finalOnly && !solo) resetVideo();
		solo=finalOnly;
		double ratio=std::min(1.,320.*scale/std::max(size.width,size.height));
		Size small{std::max(1,int(std::round(size.width*ratio))),std::max(1,int(std::round(size.height*ratio)))};
		if (!targets[0].resize(size) || !targets[1].resize(size)) return {{},"Bucket Rot allocation failed"};
		auto bind=[](RenderTarget& t) {
			glBindFramebuffer(GL_FRAMEBUFFER,t.fbo);
			glViewport(0,0,t.texture.size.width,t.texture.size.height);
		};
		auto wet=[&] {
			int i=m.tap();
			auto& p=chain.packets[i];
			SignalDraw info;
			info.values={float(p.slot),m.v(B::RIDE)?p.ride.level:0.f,m.v(B::WAVE)?chain.waveAt(i):0.f,m.v(B::DAMAGE)};
			info.details={float(chain.ticks),m.v(B::AREA),float(p.ride.cell),float(i)};
			bind(targets[0]);
			context.program.draw(Pass::BucketDamage,size,input.texture,p.filled?memory[p.slot].texture:Texture{},
				solo,0,0,0,0,{},{},nullptr,&info);
		};
		uint64_t head=m.pulses.load(std::memory_order_relaxed);
		bool patched=m.getInput(B::CLOCK_IN).isConnected();
		double interval=1./m.v(B::RATE);
		int steps=0;
		if (last<0 || patched!=external) {
			accumulator=0;
			lastPulse=-1;
		} else if (patched) {
			steps=head>=seen?int(std::min<uint64_t>(8,head-seen)):0;
			if (steps) {
				if (lastPulse>=0) interval=(context.time-lastPulse)/steps;
				lastPulse=context.time;
			}
		} else {
			accumulator+=std::clamp(context.time-last,0.,.25);
			steps=std::min(8,int((accumulator+1e-9)/interval));
			accumulator-=steps*interval;
		}
		last=context.time;
		external=patched;
		seen=head;
		for (int k=0;k<steps;++k) {
			auto& slot=memory[chain.advance(m,interval)];
			if (!slot.resize(small)) { resetVideo(); return {{},"Delay memory unavailable"}; }
			bind(slot);
			context.program.draw(Pass::BucketMix,small,input.texture,
				chain.ticks>1 && !solo?targets[0].texture:Texture{},0,m.v(B::FEEDBACK));
			wet();
		}
		if (!steps) wet();
		bind(targets[1]);
		context.program.draw(Pass::BucketMix,size,input.texture,targets[0].texture,0,solo?1.f:m.v(B::AMOUNT));
		return {targets[1].texture,nullptr};
	}
};

struct BucketRotPanel : EvaluationPanel<VideoNode, BucketRotState> {
	using Adapter = EvaluationPanel<VideoNode, BucketRotState>;
	using B=BucketRot;
	struct Matrix : widget::OpaqueWidget {
		B* effect=nullptr;
		BucketChain* chain=nullptr;
		static constexpr float pitch=32;
		void onButton(const ButtonEvent& e) override {
			if (effect && e.action==GLFW_PRESS && e.button==GLFW_MOUSE_BUTTON_LEFT) {
				e.consume(this);
				int i=int(e.pos.y/pitch)*8+int(e.pos.x/pitch);
				if (!effect->v(B::FINAL_ONLY) && !effect->cv[B::TAP].locked.load())
					setVideoParamWithHistory(*effect,B::TAP,std::clamp(i+1,1,64));
				return;
			}
			OpaqueWidget::onButton(e);
		}
		void draw(const DrawArgs& args) override {
			auto vg=args.vg;
			int tap=effect?effect->tap():15;
			for (int i=0;i<64;++i) {
				float x=i%8*pitch, y=i/8*pitch;
				auto& p=chain->packets[i];
				nvgBeginPath(vg);
				nvgRoundedRect(vg,x+2,y+2,28,28,3);
				nvgFillColor(vg,i==tap?brandRed():p.filled?themed(0xc5c5c6,0x444446):themed(0xe4e4e6,0x222224));
				nvgFill(vg);
				if (i==chain->cursor) {
					nvgStrokeColor(vg,panelInk());
					nvgStrokeWidth(vg,1);
					nvgStroke(vg);
				}
				drawText(vg,Vec(x+16,y+16),string::f("%02d",i+1),10,NVG_ALIGN_CENTER,i==tap?rgb(0xffffff):panelInk());
				if (!effect) continue;
				for (int wave=0;wave<2;++wave) {
					float strength=wave?chain->waveAt(i):p.ride.level;
					if (!strength || !effect->v(wave?B::WAVE:B::RIDE)) continue;
					nvgBeginPath(vg);
					nvgRect(vg,x+5,y+(wave?25:5),22*strength,2);
					nvgFillColor(vg,i==tap?rgb(0xffffff):wave?panelInk():brandRed());
					nvgFill(vg);
				}
			}
		}
	};

	BucketRotPanel(B* m): Adapter(m,48,"Bucket Rot") {
		controlBank(12,191,6,"DELAY");
		controlBank(212,191,5,"DISTURBANCE");
		const int order[]={B::RATE,B::MEMORY,B::TAP,B::AMOUNT,B::FEEDBACK,B::DAMAGE,
			B::AREA,B::SPAN,B::DECAY,B::EVERY,B::LFO};
		for (int j=0;j<11;++j) {
			int i=order[j];
			cvRow<LockableCvKnob>(m,i,B::FIRST_CV+i,m?&m->cv[i]:nullptr,j%6,B::fields[i].name,1.f,j<6?0:200);
		}
		selectionButton(*this,Vec(212,199),Vec(191,24),[m]{
			return m?B::motions[int(m->v(B::MOTION))]:B::motions[0];
		},[m]{ if (m) parameterMenu(m,B::MOTION,B::motions); });
		const char* names[]={"RIDE","WAVE","REV SIGNAL","REV WAVE","FINAL ONLY"};
		for (int j=0;j<5;++j) {
			int i=B::RIDE+j;
			auto b=createWidget<BlendStripButton>(Vec(12+79*j,242));
			b->box.size=Vec(75,21);
			b->text=names[j];
			b->glow=true;
			b->lit=[m,i]{return m && m->v(i)>.5f;};
			b->fire=[m,i]{if (m) setVideoParamWithHistory(*m,i,!m->v(i));};
			addChild(b);
		}
		inputSection(3);
		videoIn(B::IMAGE);
		resetIn(m,B::RESET,1);
		signalIn(B::CLOCK_IN,2,"CLOCK");
		selectionButton(*this,Vec(128,footerChoiceY),Vec(275,24),[m]{
			return m?m->nameOfPreset():std::string(B::presets[0]);
		},[m]{
			if (!m) return;
			const int64_t id = m->id;
			auto menu=createMenu();
			for (int p=0;p<4;++p) menu->addChild(createMenuItem(B::presets[p],"",[id,p]{
				auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
				auto* self = dynamic_cast<BucketRotPanel*>(w);
				auto* target = sc::findModule<B>(id);
				if (!self || !target) return;
				auto change=new history::ModuleChange;
				change->name="load Bucket Rot preset";
				change->moduleId=id;
				change->oldModuleJ=self->toJson();
				for (int i=0;i<B::RIDE;++i) target->setPresetControl(i,B::setting(p,i),i);
				for (int i=B::RIDE;i<B::PARAMS;++i) target->getParamQuantity(i)->setValue(B::setting(p,i));
				self->resetVideo();
				change->newModuleJ=self->toJson();
				APP->history->push(change);
			}));
		});
		addChild(new Caption(Vec(538,groupTitleY),"STAGE / TAP"));
		auto matrix=createWidget<Matrix>(Vec(410,60));
		matrix->box.size=Vec(256,256);
		matrix->chain=&renderer.chain;
		matrix->effect=m;
		addChild(matrix);
		addChild(new Caption(Vec(536,328),"RIDE ABOVE / WAVE BELOW"));
		videoOut();
	}
};

} // namespace video
