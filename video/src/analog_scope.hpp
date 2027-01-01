#pragma once
#include "analog_scope_gl.hpp"
#include "graticule_selector.hpp"

namespace video {

struct AnalogScope : VectorControls<8> {
	enum { SIZE, X_GAIN, Y_GAIN, FOCUS, BLOOM, DECAY, LIGHT, GRID,
		SCALE = 16, TWO, BEAM_RGB, TAIL_RGB, GRID_RGB, RESOLUTION, FREE_WIDTH, FREE_HEIGHT, SCALE_DEPTH, SKIP_OFF };
	enum { X = vecIn, RST = resetIn, Y, Z, VIDEO, SCALE_CV };
	enum { IMAGE, TRACE, GRATICULE, MASK };
	inline static const std::vector<std::string> scales{"Off","Classic","Dotted","XY","Polar"};
	inline static const std::vector<std::string> modes{"Single","Two colors"};
	inline static constexpr unsigned defaults[]{0x20e6c1,0x259448,0x58ab92};
	inline static constexpr const char* colors[]{"Beam","Trail","Grid"};
	static constexpr int capacity = 32768;
	struct Sample { std::atomic<float> x{0}, y{0}, z{0}; };
	std::unique_ptr<Sample[]> ring = std::make_unique<Sample[]>(capacity);
	int head = 0;
	TimedValue<int> cursor, available;
	TimedValue<float> intensity{1.f};
	std::atomic<float> rate{48000.f};
	int valid = 0;
	EffectReset effectReset;
	GraticuleSelector selector;
	TimedValue<int> liveScale{2};
	std::atomic<bool> scalePatched{false};

	int scaleBase() { return clamp(int(std::round(params[SCALE].getValue())),0,4); }
	int effectiveScale() {
		return scalePatched.load(std::memory_order_relaxed)
			? liveScale.load(std::memory_order_relaxed) : scaleBase();
	}
	sc::ui::CvKnobVisualState scaleVisual() {
		sc::ui::CvKnobVisualState state;
		const int base=scaleBase();
		state.baseNorm=base*.25f;
		state.cvConnected=scalePatched.load(std::memory_order_relaxed);
		const bool skip=params[SKIP_OFF].getValue()>.5f;
		const float depth=std::abs(params[SCALE_DEPTH].getValue());
		const float u=GraticuleSelector::position(base,skip);
		state.spanLow=depth>0 ? .25f*GraticuleSelector::bin(std::max(0.f,u-depth),skip) : state.baseNorm;
		state.spanHigh=depth>0 ? .25f*GraticuleSelector::bin(std::min(1.f,u+depth),skip) : state.baseNorm;
		state.liveNorm=.25f*effectiveScale();
		return state;
	}

	AnalogScope() : VectorControls({{
		{"Size",.01f,1.f,.56f}, {"Gain X",0,4,1}, {"Gain Y",0,4,1}, {"Focus",0,1,.76f},
		{"Bloom",0,1,.42f}, {"Decay",0,3,.12f}, {"Brightness",0,2,1}, {"Grid",0,1,.46f}
	}},false,false,false,{},10,6,3) {
		paramQuantities[DECAY]->unit = " s";
		configSwitch(SCALE,0,4,2,"Graticule",scales);
		configParam(SCALE_DEPTH,-1,1,0,"Graticule CV influence","%",0,100);
		configSwitch(SKIP_OFF,0,1,0,"Graticule CV range",{"Include Off","Skip Off"});
		configInput(SCALE_CV,"Graticule selection CV");
		configSwitch(TWO,0,1,1,"Phosphor",modes);
		for(int i=0;i<3;i++)
			configParam(BEAM_RGB+i,0,16777215,defaults[i],std::string(colors[i])+" RGB")->snapEnabled = true;
		configParam(RESOLUTION,0,freeMode,0,"Resolution")->snapEnabled = true;
		configParam(FREE_WIDTH,1,dimensionLimit,1280,"Width"," px");
		configParam(FREE_HEIGHT,1,dimensionLimit,720,"Height"," px");
		configInput(X,"X deflection ±5 V");
		configInput(Y,"Y deflection ±5 V");
		configInput(Z,"Beam intensity 0–10 V");
		configInput(VIDEO,"External video trace");
		configInput(RST,"Clear phosphor");
		configOutput(IMAGE,"Oscilloscope video");
		configOutput(TRACE,"Beam and afterglow");
		configOutput(GRATICULE,"Graticule");
		configOutput(MASK,"Beam mask");
	}
	int resolutionMode() { return clamp(int(params[RESOLUTION].getValue()),0,freeMode); }
	Size freeSize() {
		return {clamp(int(params[FREE_WIDTH].getValue()),1,dimensionLimit),
			clamp(int(params[FREE_HEIGHT].getValue()),1,dimensionLimit)};
	}
	Size resolution() { int i=resolutionMode(); return i==freeMode?freeSize():presets[i].size; }
	void onReset(const ResetEvent& e) override {
		VectorControls::onReset(e);
		selector={};
		valid=0;
		available.store(0,std::memory_order_release);
		effectReset.revision.fetch_add(1,std::memory_order_relaxed);
	}
	void process(const ProcessArgs& args) override {
		const bool high=resetGate.isHigh();
		VectorControls::process(args);
		const bool patched=inputs[SCALE_CV].isConnected();
		const int scale=selector.process(scaleBase(),patched,params[SKIP_OFF].getValue()>.5f,
			params[SCALE_DEPTH].getValue(),inputs[SCALE_CV].getNormalVoltage(0.f));
		liveScale.store(scale,std::memory_order_relaxed);
		scalePatched.store(patched,std::memory_order_relaxed);
		if (!high && resetGate.isHigh()) {
			valid=0;
			effectReset.revision.fetch_add(1,std::memory_order_relaxed);
		}
		auto voltage=[&](int port,float normal) {
			float v=inputs[port].getNormalVoltage(normal);
			return std::isfinite(v)?v:0.f;
		};
		const float z=clamp(.1f*voltage(Z,10.f),0.f,1.f);
		intensity.store(z,std::memory_order_relaxed);
		if (inputs[X].isConnected() || inputs[Y].isConnected()) {
			auto& s=ring[head];
			s.x.store(clamp(.2f*voltage(X,0),-1.f,1.f),std::memory_order_relaxed);
			s.y.store(clamp(.2f*voltage(Y,0),-1.f,1.f),std::memory_order_relaxed);
			s.z.store(z,std::memory_order_relaxed);
			head=(head+1)%capacity;
			valid=std::min(valid+1,capacity/2);
			rate.store(args.sampleRate,std::memory_order_relaxed);
		} else valid=0;
		available.store(valid,std::memory_order_relaxed);
		cursor.store(head,std::memory_order_release);
		if(args.frame%CaptureClock::stride==0 && CaptureClock::readers.load(std::memory_order_relaxed)) {
			liveScale.sampleAt(args.frame);
			cursor.sampleAt(args.frame);
			available.sampleAt(args.frame);
			intensity.sampleAt(args.frame);
		}
	}
};

struct AnalogScopeState : SampledState {
	using M=AnalogScope;
	static constexpr int outputCount=4;
	bool accepts(int port) const { return port==M::VIDEO; }
	RenderTarget energy[2];
	int current=0;
	double last=-1.;
	bool busy=false;
	std::shared_ptr<LinkedProgram> line,history,display;
	int previousEnd=-1;
	void resetVideo() override { last=-1.; previousEnd=-1; }
	void releaseState() override {
		energy[0].release();energy[1].release();
		line.reset(); history.reset(); display.reset();
		resetVideo();
	}
	static void bind(GLuint p,const char* name,int slot,GLuint texture) {
		glActiveTexture(GL_TEXTURE0+slot);
		glBindTexture(GL_TEXTURE_2D,texture);
		glUniform1i(glGetUniformLocation(p,name),slot);
	}
	static void fullscreen() {
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1,-1);glVertex2f(1,-1);
		glVertex2f(-1,1);glVertex2f(1,1);
		glEnd();
	}
	void drawXY(M& m,Size size,GLuint p) {
		const int end=m.cursor.load(std::memory_order_acquire);
		// Include the previous endpoint so adjacent draws have no gap at
		// low frame rates. Never read beyond the retained half-ring.
		const int span=previousEnd<0 ? 0 : (end-previousEnd+M::capacity)%M::capacity+1;
		previousEnd=end;
		const int count=std::min(m.available.load(std::memory_order_relaxed),
			std::max(span,int(m.rate.load(std::memory_order_relaxed)*.017f)));
		if(count<2)return;
		const float w=size.width,h=size.height;
		const float sx=h*m.value(M::SIZE)*m.value(M::X_GAIN);
		const float sy=h*m.value(M::SIZE)*m.value(M::Y_GAIN);
		const float width=.53f+4.f*(1.f-m.value(M::FOCUS));
		const float edge=width+1.f;
		glUseProgram(p);
		glUniform1f(glGetUniformLocation(p,"width"),width);
		glEnable(GL_BLEND);
		glBlendEquation(GL_MAX);
		float x=0,y=0,z=0;
		glBegin(GL_QUADS);
		for(int j=count;j>0;--j) {
			auto& sample=m.ring[(end-j+M::capacity)%M::capacity];
			float nx=w*.5f+sx*sample.x.load(std::memory_order_relaxed);
			float ny=h*.5f+sy*sample.y.load(std::memory_order_relaxed);
			float nz=sample.z.load(std::memory_order_relaxed);
			if(j<count && (z>0 || nz>0)) {
				float dx=nx-x,dy=ny-y;
				const float length=std::sqrt(dx*dx+dy*dy);
				if(length<.0001f){dx=edge;dy=0;}
				else {dx*=edge/length;dy*=edge/length;}
				glMultiTexCoord4f(GL_TEXTURE0,x,y,nx,ny);
				glMultiTexCoord2f(GL_TEXTURE1,z,nz);
				auto vertex=[&](float a,float b){ glVertex2f(2.f*a/w-1.f,2.f*b/h-1.f); };
				vertex(x-dx-dy,y-dy+dx); vertex(x-dx+dy,y-dy-dx);
				vertex(nx+dx+dy,ny+dy-dx); vertex(nx+dx-dy,ny+dy+dx);
			}
			x=nx;y=ny;z=nz;
		}
		glEnd();
		glDisable(GL_BLEND);
	}
	Frame renderNode(const RenderContext& context,int output) override {
		if(!module || module->isBypassed())return {};
		if(busy)return {{},"AS-01 cable loop"};
		busy=true;
		struct Finish { bool& flag; ~Finish(){flag=false;} } finish{busy};
		auto& m=*static_cast<M*>(module);
		const Size size=context.format.canvas(m.resolution());
		ScopedGlState guard;
		if(!line) {
			line=LinkedProgram::acquire("analog-line",[]{return VideoProgram::link(analog::vertex,analog::line);});
			history=LinkedProgram::acquire("analog-memory",[]{return VideoProgram::link(analog::vertex,analog::history);});
			display=LinkedProgram::acquire("analog-display",[]{return VideoProgram::link(analog::vertex,analog::display);});
		}
		if(!line->id || !history->id || !display->id)return {{},"AS-01 shader failed"};
		if(!targets[output].resize(size,GL_RGBA16))return {{},"Scope output allocation failed"};
		glViewport(0,0,size.width,size.height);
		if(last!=context.time || !(energy[current].texture.size==size)) {
			auto extra=readSampledVideo(getInput(M::VIDEO),context);
			if(extra.error)return extra;
			auto& prior=energy[current];
			auto& next=energy[1-current];
			if(!next.resize(size,RenderTarget::supportsGraySampling()?GL_RG16:GL_RGBA16))return {{},"Phosphor allocation failed"};
			const double dt=context.time-last;
			const float tau=m.value(M::DECAY);
			float fade=last>=0 && dt>0 && tau>0 && prior.texture.size==size ? std::exp(-dt/tau) : 0.f;
			glBindFramebuffer(GL_FRAMEBUFFER,next.fbo);
			glViewport(0,0,size.width,size.height);
			GLuint p=history->id;
			glUseProgram(p);
			bind(p,"previous",0,prior.texture.id);
			bind(p,"externalImage",1,extra.texture.id);
			glUniform1i(glGetUniformLocation(p,"externalOn"),extra.texture.id!=0);
			glUniform2f(glGetUniformLocation(p,"size"),size.width,size.height);
			glUniform2f(glGetUniformLocation(p,"fade"),fade,std::pow(fade,4.f));
			glUniform2f(glGetUniformLocation(p,"gain"),2*m.value(M::SIZE)*m.value(M::X_GAIN),2*m.value(M::SIZE)*m.value(M::Y_GAIN));
			glUniform1f(glGetUniformLocation(p,"z"),m.intensity.load(std::memory_order_relaxed));
			fullscreen();
			drawXY(m,size,line->id);
			current=1-current;
			last=context.time;
		}
		glBindFramebuffer(GL_FRAMEBUFFER,targets[output].fbo);
		GLuint p=display->id;
		glUseProgram(p);
		bind(p,"store",0,energy[current].texture.id);
		glUniform2f(glGetUniformLocation(p,"size"),size.width,size.height);
		glUniform1i(glGetUniformLocation(p,"scale"),m.effectiveScale());
		glUniform1i(glGetUniformLocation(p,"mode"),output);
		glUniform1f(glGetUniformLocation(p,"bloom"),m.value(M::BLOOM));
		glUniform1f(glGetUniformLocation(p,"brightness"),m.value(M::LIGHT));
		glUniform1f(glGetUniformLocation(p,"grid"),m.value(M::GRID));
		auto tint=[&](const char* name,int param){
			auto c=sc::rgbHex(int(m.params[param].getValue()));
			glUniform3f(glGetUniformLocation(p,name),c.r,c.g,c.b);
		};
		tint("beam",M::BEAM_RGB);
		tint("tail",m.params[M::TWO].getValue()>.5f?M::TAIL_RGB:M::BEAM_RGB);
		tint("ink",M::GRID_RGB);
		fullscreen();
		return {targets[output].texture,nullptr};
	}
};

struct ScopeColorEdit : sc::ui::palette::ColorEdit {
	int64_t id;
	int param;
	unsigned before;
	ScopeColorEdit(AnalogScope* m,int p) : id(m->id),param(p),before(unsigned(m->params[p].getValue())) {
		color=before;
		readColor();
	}
	void apply(unsigned next) override {
		if(auto* m=sc::findModule<AnalogScope>(id)) {
			color=next;
			m->params[param].setValue(next);
		}
	}
	~ScopeColorEdit() override {
		if(before==color || !sc::findModule<AnalogScope>(id))return;
		auto* a=new history::ParamChange;
		a->name="change scope color";
		a->moduleId=id;
		a->paramId=param;
		a->oldValue=before;
		a->newValue=color;
		APP->history->push(a);
	}
};

struct AnalogScopePanel : EvaluationPanel<VideoNode,AnalogScopeState> {
	using M=AnalogScope;
	using Adapter=EvaluationPanel<VideoNode,AnalogScopeState>;
	static void openColor(M* m,int slot) {
		auto* menu=createMenu();
		menu->addChild(createMenuLabel(std::string(M::colors[slot])+" color"));
		auto edit=std::make_shared<ScopeColorEdit>(m,M::BEAM_RGB+slot);
		sc::ui::palette::addColorEditor(menu,edit);
		menu->addChild(new ui::MenuSeparator);
		static constexpr unsigned values[]{0x63ff55,0x20e6c1,0xffb43c,0x69cfff,0xf2f4ff,0xe5334b};
		static constexpr const char* names[]{"Classic Green","Mint","Amber","Ice Blue","White","Signal Red"};
		for(int i=0;i<6;i++) {
			auto* item=createMenuItem<sc::ui::palette::SwatchItem>(names[i],"          ",
				[edit,i]{ edit->apply(values[i]); });
			item->color=values[i];
			menu->addChild(item);
		}
	}
	explicit AnalogScopePanel(M* m) : Adapter(m,24,"as-01") {
		constexpr auto layout=sc::ui::PanelGrid::Compact;
		constexpr float pitch=sc::ui::rowPitch(layout);
		constexpr const char* names[]{"SIZE","GAIN X","GAIN Y","FOCUS","BLOOM","DECAY","BRIGHTNESS","GRID"};
		for(int bank=0;bank<2;bank++) {
			float left=172.f*bank;
			addChild(new Section({{left+inset,sc::ui::rowY(0,layout)-pitch/2},{164.f,(bank?4:5)*pitch}},Section::Controls,bank?4:5));
			for(int row=0;row<4;row++) {
				int i=4*bank+row;
				float y=sc::ui::rowY(row,layout);
				addInput(createInputCentered<CvPort>({left+sc::ui::kCvInputX,y},m,i));
				auto knobs=sc::ui::addCvKnobPair(*this,{left+145.f,y},m,i,i+8,
					[m,i]{return m?m->visual(i):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
				registerCvRow(getInput(i),left+145.f,knobs);
				addChild(new Caption({left+sc::ui::kCvCaptionX,y},names[i],NVG_ALIGN_LEFT));
			}
		}
		const float y=sc::ui::rowY(4,layout);
		addInput(createInputCentered<CvPort>({sc::ui::kCvInputX,y},m,M::SCALE_CV));
		auto pair=sc::ui::addCvKnobPair<sc::ui::InfluenceRingKnob,sc::ui::SteppedBaseCenterKnob>(
			*this,{145.f,y},m,M::SCALE,M::SCALE_DEPTH,
			[m]{return m?m->scaleVisual():sc::ui::CvKnobVisualState{};},VectorPanel::accent);
		pair.center->speed=4.f;
		registerCvRow(getInput(M::SCALE_CV),145.f,pair);
		selectionButton(*this,{sc::ui::kCvCaptionX,y-12.f},{74,24},[m]{
			return M::scales[m?m->effectiveScale():2];
		},[m]{if(m)parameterMenu(m,M::SCALE,M::scales);});
		addChild(new Section({{49,215},{127,62}},Section::Glass));
		if(m) {
			auto* screen=new Preview;
			screen->box={{51,217},{123,58}};
			screen->fullscreen=true;
			screen->source=[this](const RenderContext& context){return render(context,0);};
			addChild(screen);
		}
		auto* skip=selectionButton(*this,{184,187},{80,24},[m]{
			return std::string(m && m->params[M::SKIP_OFF].getValue()>.5f ? "Skip Off" : "Include Off");
		},[m]{
			if(m)setVideoParamWithHistory(*m,M::SKIP_OFF,m->params[M::SKIP_OFF].getValue()>.5f?0.f:1.f);
		});
		skip->menuIndicator=false;
		skip->selected=[m]{return m && m->params[M::SKIP_OFF].getValue()>.5f;};
		skip->hint=[] {return std::string("Graticule CV range: include or skip Off");};
		selectionButton(*this,{268,187},{80,24},[m]{
			return M::modes[m?int(m->params[M::TWO].getValue()>.5f):1];
		},[m]{if(m)parameterMenu(m,M::TWO,M::modes);});
		for(int i=0;i<3;i++) {
			auto* tint=selectionButton(*this,{184.f+84.f*(i%2),219.f+32.f*(i/2)},{80,24},
				[i]{return std::string(M::colors[i]);},[m,i]{if(m)openColor(m,i);});
			tint->symbol("palette");
			tint->hint=[m,i] {
				unsigned c=m?unsigned(m->params[M::BEAM_RGB+i].getValue()):M::defaults[i];
				return std::string(M::colors[i])+" color "+sc::ui::palette::ColorEdit::hexColor(c);
			};
		}
		selectionButton(*this,{268,251},{80,24},[m]{
			auto project=currentProjectFormat();
			if(project.master>=0)return std::string("Master");
			auto size=m?m->resolution():presets[0].size;
			return string::f("%dx%d",size.width,size.height);
		},[m]{if(m && currentProjectFormat().master<0)openResolutions(m);});
		inputSection(5);
		signalIn(M::X,0,"X"); signalIn(M::Y,1,"Y"); signalIn(M::Z,2,"Z");
		videoIn(M::VIDEO,3,"VIDEO"); resetIn(m,M::RST,4);
		outputSection(4);
		videoOutput(M::IMAGE,0,4,"VIDEO"); videoOutput(M::TRACE,1,4,"TRACE");
		videoOutput(M::GRATICULE,2,4,"GRID"); videoOutput(M::MASK,3,4,"MASK",VideoKind::Mask);
	}
};
} // namespace video
