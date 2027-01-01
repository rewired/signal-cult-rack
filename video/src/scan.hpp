#pragma once
#include "latest_frame.hpp"
#include "luma_codec.hpp"
#include <dsp/fft.hpp>
#include <chrono>
#include <thread>
#include <sc/passive_display.hpp>

namespace video {

// The native jacks transmit a scan in Rack engine time. Direct cables
// deliver the preceding sample. Pitch never changes the capture clock.
struct ScanCapture {
	using Trace = std::array<float,luma::count>;
	Trace x{}, y{}, field{};
	int path = 0;
	float position = .5f, radius = .8f;
	unsigned generation = 0;
	bool vec = false, dist = false;

	static float periodic(const Trace& v, float phase) {
		const float z = phase*luma::count;
		const int i = int(z);
		return crossfade(v[i], v[(i+1)%luma::count], z-i);
	}
	float pixel(float u,float v) const {
		float x = clamp(u,0.f,1.f)*(luma::width-1);
		float y = clamp(v,0.f,1.f)*(luma::height-1);
		int a = int(x), b = int(y);
		auto row = [&](int j) {
			auto p = field.data()+j*luma::width;
			return crossfade(p[a],p[std::min(a+1,luma::width-1)],x-a);
		};
		return crossfade(row(b),row(std::min(b+1,luma::height-1)),y-b);
	}
	float distance(float t) const {
		if (path == 0) return periodic(field,t);
		if (path == 1) return pixel(t,position);
		if (path == 2) return pixel(position,t);
		float angle = sc::kFullRotation*t*(path == 4 ? 4.f : 1.f);
		float r = .5f*radius*(path == 4 ? t : 1.f);
		return pixel(.5f + r*(luma::height-1)/(luma::width-1)*std::cos(angle),
			position-r*std::sin(angle));
	}
};

// A module-owned worker prepares harmonic-limited tables off the audio thread.
// The audio thread owns its reader slot until the next consume().
struct ScanBank {
	static constexpr int size = 2048, levels = 11;
	using Wave = std::array<float,size>;
	alignas(16) Wave waves[3][levels];
	unsigned generation = 0;
	void build(const ScanCapture& c, dsp::RealFFT& fft) {
		generation = c.generation;
		alignas(16) float bins[2*size]{};
		for (int axis=0;axis<3;++axis) {
			auto& w = waves[axis];
			for (int i=0;i<size;++i) {
				float t = float(i)/size;
				w[0][i] = axis==2 ? c.distance(t) : ScanCapture::periodic(axis ? c.y : c.x,t);
			}
			fft.rfft(w[0].data(),bins);
			bins[1]=0.f;
			for (int j=1;j<levels;++j) {
				const int harmonics = size >> (j+1);
				std::fill(bins+2*(harmonics+1),bins+size,0.f);
				fft.irfft(bins,w[j].data());
				fft.scale(w[j].data());
			}
		}
	}
	float sample(int axis,float phase,float level) const {
		float p = phase*size;
		int i = int(p), j = int(level);
		auto at = [&](int band) {
			const auto& w = waves[axis][band];
			return crossfade(w[i&(size-1)],w[(i+1)&(size-1)],p-i);
		};
		return crossfade(at(j),at(std::min(j+1,levels-1)),level-j);
	}
};

struct Scan : StyledModule {
	enum { COARSE, FINE, FM_DEPTH, PHASE, POSITION, RADIUS, MIX, KNOBS,
		DEPTH = KNOBS, PATH = 2*KNOBS, RANGE, DC, PARAMS };
	enum { VEC = KNOBS, DIST, PITCH, FM, SYNC, INPUTS };
	enum { X, Y, FIELD, SUM, EOC, OUTPUTS };
	static const std::vector<std::string>& choices(int p) {
		static const std::vector<std::string> paths{"Raster","Horizontal","Vertical","Circular","Spiral"};
		static const std::vector<std::string> ranges{"Audio · C4","LFO · 1 Hz"};
		static const std::vector<std::string> filters{"DC coupled","DC filter"};
		return p==PATH ? paths : p==RANGE ? ranges : filters;
	}
	inline static constexpr const char* names[KNOBS] = {
		"Frequency","Fine","FM depth","Phase","Position","Radius","Mix"
	};
	inline static constexpr float lo[KNOBS] = {-5,-100,0,0,0,0,0};
	inline static constexpr float hi[KNOBS] = {5,100,2,1,1,1,1};
	Scan() {
		config(PARAMS,INPUTS,OUTPUTS,0);
		configParam(COARSE,-5,5,0,"Frequency"," oct");
		configParam(FINE,-100,100,0,"Fine"," cents");
		configParam(FM_DEPTH,0,2,.1f,"FM depth","%",0,100);
		configParam(PHASE,0,1,0,"Phase","°",0,360);
		configParam(POSITION,0,1,.5f,"Position","%",0,100);
		configParam(RADIUS,0,1,.8f,"Radius","%",0,100);
		configParam(MIX,0,1,.5f,"Mix","% DIST",0,100);
		for(int i=0;i<KNOBS;++i) {
			configParam(DEPTH+i,-1,1,0,std::string(names[i])+" influence","%",0,100);
			configInput(i,std::string(names[i])+" CV");
		}
		configSwitch(PATH,0,4,0,"Distance path",choices(PATH));
		configSwitch(RANGE,0,1,0,"Frequency range",choices(RANGE));
		configSwitch(DC,0,1,1,"Audio coupling",choices(DC));
		configInput(VEC,"Vector scene / XY scan");
		configInput(DIST,"Signed distance scan");
		configInput(PITCH,"Pitch (1 V/oct)");
		configInput(FM,"Linear frequency modulation");
		configInput(SYNC,"Hard sync");
		configOutput(X,"Vector X"); configOutput(Y,"Vector Y");
		configOutput(FIELD,"Distance waveform"); configOutput(SUM,"X / distance mix");
		configOutput(EOC,"End of cycle");
		worker = std::thread([this] { prepareBanks(); });
	}
	~Scan() override {
		stopping.store(true);
		worker.join();
	}
	json_t* dataToJson() override { return sc::ui::CvBankModule::dataToJson(); }
	void dataFromJson(json_t* j) override { sc::ui::CvBankModule::dataFromJson(j); }

	// Separate SPSC queues for engine -> worker and worker -> optional display.
	LatestFrame<ScanCapture> captures, display;
	std::atomic<bool> stopping{false};
	std::thread worker;
	void prepareBanks() {
		dsp::RealFFT fft{ScanBank::size};
		ScanCapture last;
		while (!stopping.load()) {
			auto* c = captures.consume();
			if (!c) {
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
				continue;
			}
			if (c->generation==last.generation && c->vec==last.vec && c->dist==last.dist &&
				c->path==last.path && c->position==last.position && c->radius==last.radius &&
				c->x==last.x && c->y==last.y && c->field==last.field) continue;
			banks.writing().build(*c,fft);
			banks.publishWritten();
			display.publish(*c);
			last=*c;
		}
	}
	LatestFrame<ScanBank> banks;
	const ScanBank* active = nullptr;
	std::atomic<unsigned> generation{1};
	std::atomic<float> frequency{0}, cursor{0};
	std::atomic<float> live[KNOBS]{};
	struct Voice {
		double phase = 0;
		float dc[3]{}, last[3]{}, correction[3]{};
		sc::SchmittGate sync;
		dsp::PulseGenerator pulse;
	};
	Voice voices[16];
	int previousChannels = 0;
	void invalidate() { ++generation; }
	void onPortChange(const PortChangeEvent& e) override {
		StyledModule::onPortChange(e);
		if (e.type==engine::Port::INPUT && (e.portId==VEC || e.portId==DIST)) invalidate();
	}
	void onBypass(const BypassEvent& e) override { StyledModule::onBypass(e); invalidate(); }
	void onUnBypass(const UnBypassEvent& e) override { StyledModule::onUnBypass(e); invalidate(); }
	void onReset(const ResetEvent& e) override {
		StyledModule::onReset(e); invalidate(); previousChannels=0;
	}
	int choice(int p) { return clamp(int(std::round(params[p].getValue())),0,p==PATH ? 4 : 1); }
	float value(int i) {
		float v = params[i].getValue() + params[DEPTH+i].getValue()*
			clamp(inputs[i].getVoltage()*.1f,-1.f,1.f)*(hi[i]-lo[i]);
		return std::isfinite(v) ? clamp(v,lo[i],hi[i]) : params[i].getValue();
	}
	void capture(int64_t frame,unsigned gen) {
		auto& c=captures.writing();
		const int i=luma::phaseIndex(frame,1);
		if(!i) {
			c.generation=gen;
			c.vec=inputs[VEC].getChannels()>=2;
			c.dist=inputs[DIST].isConnected();
		}
		auto read=[](float v){return std::isfinite(v)?clamp(v,-5.f,5.f):0.f;};
		c.x[i]=c.vec ? read(inputs[VEC].getVoltage(0)) : 0.f;
		c.y[i]=c.vec ? read(inputs[VEC].getVoltage(1)) : 0.f;
		c.field[i]=c.dist ? read(inputs[DIST].getVoltage()) : 0.f;
		if(i==luma::count-1 && c.generation==gen) {
			c.path=choice(PATH);
			c.position=value(POSITION); c.radius=value(RADIUS);
			captures.publishWritten();
		}
	}
	void process(const ProcessArgs& args) override {
		const unsigned gen=generation.load(std::memory_order_relaxed);
		capture(args.frame,gen);
		const auto* next=banks.consume();
		if(next) active=next;
		const bool valid=active && active->generation==gen;
		float v[KNOBS];
		for(int i=0;i<KNOBS;++i) {
			v[i]=value(i);
			if(!(args.frame&31)) live[i].store(v[i],std::memory_order_relaxed);
		}
		const bool lfo=params[RANGE].getValue()>.5f;
		const bool filter=!lfo && params[DC].getValue()>.5f;
		const float root=(lfo ? 1.f : dsp::FREQ_C4)*std::exp2(v[COARSE]+v[FINE]*.01f);
		const int count=std::max(1,inputs[PITCH].getChannels());
		for(auto& out:outputs) out.setChannels(count);
		for(int n=0;n<count;++n) {
			auto& voice=voices[n];
			if(n>=previousChannels) voice=Voice{};
			float pitch=inputs[PITCH].getPolyVoltage(n);
			float fm=inputs[FM].getPolyVoltage(n);
			float hz=root*std::exp2(clamp(pitch,-16.f,16.f))*(1.f+fm*.2f*v[FM_DEPTH]);
			hz=std::isfinite(hz) ? clamp(hz,0.f,.45f*args.sampleRate) : 0.f;
			const float delta=hz*args.sampleTime;
			if(voice.sync.process(inputs[SYNC].getPolyVoltage(n))) {
				voice.phase=0; voice.pulse.reset();
			}
			float p=float(voice.phase)+v[PHASE];
			p-=std::floor(p);
			if(!n && !(args.frame&31)) { frequency.store(hz); cursor.store(p); }
			const float level=clamp(std::log2(std::max(.5f,delta*ScanBank::size))+1.f,0.f,10.f);
			float signal[3];
			for(int a=0;a<3;++a) {
				const float raw=valid ? active->sample(a,p,level) : 0.f;
				voice.dc[a]+=std::min(1.f,62.83f*args.sampleTime)*(raw-voice.dc[a]);
				float sample=raw-(filter ? voice.dc[a] : 0.f);
				if(next && valid && n<previousChannels) voice.correction[a]=voice.last[a]-sample;
				sample+=voice.correction[a];
				voice.correction[a]*=std::max(0.f,1.f-3000.f*args.sampleTime);
				voice.last[a]=signal[a]=valid ? clamp(sample,-5.f,5.f) : 0.f;
				outputs[a].setVoltage(signal[a],n);
			}
			outputs[SUM].setVoltage(crossfade(signal[X],signal[FIELD],v[MIX]),n);
			voice.phase+=delta;
			if(voice.phase>=1.) {voice.phase-=1.;voice.pulse.trigger(std::min(.001f,.5f/std::max(hz,1.f)));}
			outputs[EOC].setVoltage(voice.pulse.process(args.sampleTime)?10.f:0.f,n);
		}
		previousChannels=count;
	}
};

struct ScanPanel : Panel {
	ScanCapture last;
	ScanPanel(Scan* m) : Panel(m,24,"Scan") {
		addChild(new Section({Vec(inset,50),Vec(150,224)},Section::Controls,7));
		for(int i=0;i<Scan::KNOBS;++i) {
			float y=66.f+32.f*i;
			auto* jack=createInputCentered<CvPort>(Vec(31,y),m,i);
			addInput(jack);
			auto pair=sc::ui::addCvKnobPair(*this,{144,y},m,i,Scan::DEPTH+i,[m,i] {
				sc::ui::CvKnobVisualState st;
				if(m) {
					float range=Scan::hi[i]-Scan::lo[i];
					st.baseNorm=(m->params[i].getValue()-Scan::lo[i])/range;
					st.cvConnected=m->inputs[i].isConnected();
					st.signedInfluence=m->params[Scan::DEPTH+i].getValue();
					st.spanLow=std::max(0.f,st.baseNorm-std::abs(st.signedInfluence));
					st.spanHigh=std::min(1.f,st.baseNorm+std::abs(st.signedInfluence));
					st.liveNorm=(m->live[i].load()-Scan::lo[i])/range;
				}
				return st;
			},[]()->const sc::AccentSpec& {return sc::kSignalCultRed;});
			registerCvRow(jack,144,pair);
			addChild(new Caption(Vec(87,y),string::uppercase(Scan::names[i])));
		}
		float y=50;
		for(int p:{Scan::RANGE,Scan::PATH,Scan::DC}) {
			selectionButton(*this,{172,y},{176,choiceHeight},[m,p]{
				return Scan::choices(p)[m ? m->choice(p) : int(p==Scan::DC)];
			},[m,p]{if(m) parameterMenu(m,p,Scan::choices(p));});
			y+=choicePitch;
		}
		auto* glass=new sc::ui::PassiveDisplay;
		glass->box={{172,y},{176,274-y}};
		glass->emission=[this,m](NVGcontext* vg,Vec size){
			float mid=size.y*.5f;
			float phase=m ? m->cursor.load() : 0.f;
			drawText(vg,{88,13},m ? string::f("%.2f Hz",m->frequency.load()) : "261.63 Hz",
				11,NVG_ALIGN_CENTER,nvgRGB(225,225,225));
			for(int a=0;a<2;++a) {
				auto color=videoSignalInk(a ? VideoKind::Distance : VideoKind::Vector);
				if(!(a ? last.dist : last.vec)) {
					drawText(vg,{88,mid*(a+.5f)+6},a ? "DIST" : "VEC",10,NVG_ALIGN_CENTER,color);
					continue;
				}
				auto point=[&](float t) {
					if(a) return Vec(10+156*t,mid*1.5f-last.distance(t)*mid*.08f);
					return Vec(88+ScanCapture::periodic(last.x,t)*mid*.075f,
						mid*.56f-ScanCapture::periodic(last.y,t)*mid*.075f);
				};
				nvgBeginPath(vg);
				for(int j=0;j<luma::count;++j) {
					auto pt=point(float(j)/luma::count);
					if(j) nvgLineTo(vg,pt.x,pt.y); else nvgMoveTo(vg,pt.x,pt.y);
				}
				nvgStrokeColor(vg,color); nvgStrokeWidth(vg,1.2f); nvgStroke(vg);
				auto pt=point(phase);
				nvgBeginPath(vg); nvgCircle(vg,pt.x,pt.y,2.4f);
				nvgFillColor(vg,color); nvgFill(vg);
			}
		};
		addChild(glass);
		inputSection(5); outputSection(5);
		auto* xy = videoIn(Scan::VEC,0,"VEC");
		auto* field = videoIn(Scan::DIST,1,"DIST");
		xy->kind = VideoKind::Vector;
		field->kind = VideoKind::Distance;
		xy->directScan = field->directScan = true;
		signalIn(Scan::PITCH,2,"V/OCT"); signalIn(Scan::FM,3,"FM"); signalIn(Scan::SYNC,4,"SYNC");
		const char* labels[]={"X","Y","DIST","MIX","EOC"};
		for(int i=0;i<Scan::OUTPUTS;++i) {
			float x=outputX(i,5);
			addOutput(createOutputCentered<sc::ui::OutputPort>({x,portY},m,i));
			portCaption(x,labels[i],true);
		}
	}
	void step() override {
		Panel::step();
		auto* m=static_cast<Scan*>(module);
		if(!m) return;
		if (auto* c=m->display.consume()) last=*c;
	}
};

} // namespace video
