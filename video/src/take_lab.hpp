#pragma once
#include "take_render.hpp"

namespace video {
struct TakeLab : StyledModule {
	enum { RUN, RST, DEMO, PARAMS };
	enum { IMAGE, LEFT, RIGHT, INPUTS };
	enum { VIDEO_OUT, L, R, CV, CLOCK, OUTPUTS };
	std::shared_ptr<take::Take> session;
	int64_t first = 0;
	bool replay = false;
	std::atomic<bool> running{false};
	std::atomic<int> position{0};
	std::atomic<bool> abortRequested{false};
#ifdef SC_TAKE_TEST
	std::vector<take::Stereo> observed = std::vector<take::Stereo>(take::samples);
#endif

	TakeLab() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
		configSwitch(RUN,0,1,0,"Run",{"Stop","Start"})->randomizeEnabled=false;
		configButton(RST,"Reset");
		configSwitch(DEMO,0,1,0,"Internal stereo test signal",{"Off","On"});
		configInput(IMAGE,"Pattern via Feedback");
		configInput(LEFT,"Audio left");
		configInput(RIGHT,"Audio right");
		configOutput(VIDEO_OUT,"Video");
		configOutput(L,"Audio left");
		configOutput(R,"Audio right");
		configOutput(CV,"Test modulation");
		configOutput(CLOCK,"Test reset pulses");
	}
	void process(const ProcessArgs& a) override {
		if (params[RST].getValue()>.5f) abortRequested.store(true);
		take::Stereo s{};
		float cv = 0, clock = 0;
		int index = -1;
		if (running.load()) {
			const auto i = a.frame-first;
			if (a.sampleRate != take::rate || abortRequested.load() || !params[RUN].getValue()
				|| (i>=0 && i!=position.load())) {
				abortRequested.store(true);
				running.store(false);
			}
			else if (i>=0 && i<take::samples) {
				index=int(i);
				if (replay) s=session->audio.data[i];
				else {
					const double t = double(i)/take::rate;
					cv = 5.f+4.f*std::sin(6.28318530718*.73*t);
					clock = (i==105731 || i==105740 || i==301123) ? 10.f : 0.f;
					s = {inputs[LEFT].getVoltage(),inputs[RIGHT].getNormalVoltage(inputs[LEFT].getVoltage())};
					if (params[DEMO].getValue()>.5f) {
						const float env = .25f*std::sin(3.14159265*(i%24000)/24000.);
						s = {env*float(std::sin(6.28318530718*220*t)),env*float(std::sin(6.28318530718*330*t))};
					}
					session->audio.data[i]=s;
				}
			}
		}
		outputs[L].setVoltage(s.left);
		outputs[R].setVoltage(s.right);
		outputs[CV].setVoltage(cv);
		outputs[CLOCK].setVoltage(clock);
		if (index>=0) {
#ifdef SC_TAKE_TEST
			observed[index]={outputs[L].getVoltage(),outputs[R].getVoltage()};
#endif
			position.store(index+1);
			if (index+1==take::samples) running.store(false);
		}
	}
};

struct TakePanel : VideoNode {
	using M = TakeLab;
	M* lab;
	VideoProgram shader;
	std::shared_ptr<take::Take> data;
	int frames=0;
	bool playing=false, loaded=false, complete=false;
	std::string message="Pattern > Feedback";
	std::filesystem::path path;
	int64_t patternId=-1, feedbackId=-1;
#ifdef SC_TAKE_TEST
	std::ofstream dump;
	bool launched=false;
#endif

	TakePanel(M* m) : VideoNode(m,20,"Take Lab",nullptr,M::OUTPUTS),lab(m) {
		addChild(new Section({Vec(12,65),Vec(276,72)},Section::Glass));
		addParam(createParamCentered<CKSS>(Vec(46,173),m,M::RUN));
		addParam(createParamCentered<VCVButton>(Vec(46,220),m,M::RST));
		addParam(createParamCentered<CKSS>(Vec(46,266),m,M::DEMO));
		for (int i=0;i<3;i++)
			addChild(new Caption(Vec(70,173+46*i),i==0?"RUN":i==1?"RST":"TEST TONE",NVG_ALIGN_LEFT));
		auto button = [&](int y,const char* text,std::function<void()> fn) {
			auto b=createWidget<RoundAction>(Vec(166,y-12));
			b->fire=fn;
			addChild(b);
			addChild(new Caption(Vec(196,y),text,NVG_ALIGN_LEFT));
		};
		button(173,"CAPTURE",[this]{if(lab&&!playing) {loaded=false;message="Ready to capture";}});
		button(220,"OPEN",[this]{
			if(!lab||playing) return;
			char* p=osdialog_file(OSDIALOG_OPEN,nullptr,nullptr,nullptr);
			if(p) {openTake(std::filesystem::u8path(p));std::free(p);}
		});
		button(266,"REPLAY",[this]{if(lab&&!playing&&complete) {loaded=true;message="Ready to replay";}});
		inputSection(3);
		videoIn(M::IMAGE);
		signalIn(M::LEFT,1,"L");
		signalIn(M::RIGHT,2,"R");
		outputSection(5);
		videoOutput(M::VIDEO_OUT,0,5,"OUT");
		signalOut(M::L,1,5,"L");
		signalOut(M::R,2,5,"R");
		signalOut(M::CV,3,5,"CV");
		signalOut(M::CLOCK,4,5,"RST");
	}
	void openTake(const std::filesystem::path& p) {
		auto t=std::make_shared<take::Take>();
		if(!take::transfer(p,*t,false)) {message="Invalid take";return;}
		data=t; path=p; loaded=complete=true; frames=0;
		message="Ready to replay";
	}
	ModuleWidget* source(PortWidget* port) {
		for(auto* cable:APP->scene->rack->getCablesOnPort(port))
			if(cable->isComplete()&&cable->inputPort==port&&cable->outputPort->portId==0)
				return cable->outputPort->getAncestorOfType<ModuleWidget>();
		return nullptr;
	}
	bool graph(Pattern*& p,Feedback*& f) {
		auto* fp=dynamic_cast<FeedbackPanel*>(source(getInput(M::IMAGE)));
		if(!fp) return false;
		auto* pp=dynamic_cast<PatternPanel*>(source(fp->getInput(Feedback::IMAGE)));
		if(!pp) return false;
		p=static_cast<Pattern*>(pp->module);
		f=static_cast<Feedback*>(fp->module);
		return p&&f&&!p->isBypassed()&&!f->isBypassed()&&!f->inputs[Feedback::MASK].isConnected()
			&&!f->inputs[Feedback::RETURN_IN].isConnected();
	}
	bool start() {
		if(APP->engine->getSampleRate()!=take::rate) {message="Requires 48 kHz";return false;}
		Pattern* p=nullptr;
		Feedback* f=nullptr;
		if(!loaded) {
			if(!graph(p,f)) {message="Need Pattern > Feedback";return false;}
			if(p->tap.busy.load()||f->tap.busy.load()) {message="Taps busy";return false;}
			data=std::make_shared<take::Take>();
			complete=false;
			patternId=p->id; feedbackId=f->id;
			path=std::filesystem::u8path(asset::user("Take-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".sctake"));
		}
		frames=0;
		lab->position.store(0);
		lab->abortRequested.store(false);
		lab->session=data;
		lab->replay=loaded;
		lab->first=APP->engine->getFrame()+4096;
		if(!loaded) {
			p->tap.arm(data,data->pattern,lab->first);
			f->tap.arm(data,data->feedback,lab->first);
		}
		lab->running.store(true);
		message=loaded?"Replaying":"Capturing";
		return true;
	}

	bool drawFrame() {
		if (!take::draw(*data,shader,targets,take::size,frames)) return false;
#ifdef SC_TAKE_TEST
		if(dump.is_open()) {
			std::vector<uint16_t> pixels(take::size.width*take::size.height*4);
			glReadPixels(0,0,take::size.width,take::size.height,GL_RGBA,GL_HALF_FLOAT,pixels.data());
			dump.write(reinterpret_cast<char*>(pixels.data()),pixels.size()*2);
		}
#endif
		++frames;
		return true;
	}
	Frame renderNode(const RenderContext&,int output) override {
		if(output!=M::VIDEO_OUT||!frames) return {};
		return {targets[(frames-1)%2].texture,nullptr};
	}
	void stop(const std::string& msg) {
		message=msg;
		playing=false;
		lab->params[M::RUN].setValue(0);
		if(data) data->cancel.store(true);
		lab->abortRequested.store(true);
#ifdef SC_TAKE_TEST
		if(dump.is_open()) {
			dump.close();
			std::ofstream pcm(asset::user("observed.f32"),std::ios::binary);
			pcm.write(reinterpret_cast<char*>(lab->observed.data()),lab->observed.size()*sizeof(take::Stereo));
			pcm.close();
			std::ofstream(asset::user("result.txt"))<<msg<<" "<<frames<<" "<<lab->position.load();
		}
#endif
	}
	void advance() {
		if(lab->abortRequested.load()||data->pattern.failed.load()||data->feedback.failed.load()) {
			stop("Interrupted"); return;
		}
		int count=lab->position.load();
		if(!loaded) {
			Pattern* p=nullptr;
			Feedback* f=nullptr;
			if(!graph(p,f)||p->id!=patternId||f->id!=feedbackId) {stop("Graph changed");return;}
			count=std::min({count,data->pattern.ready.load(),data->feedback.ready.load()});
		}
		if(frames*take::stride<count) {
			ScopedGlState gl;
			while(frames*take::stride<count)
				if(!drawFrame()) {stop("GPU error");return;}
		}
		if(count==take::samples&&!lab->running.load()) {
			if(!loaded && !take::transfer(path,*data,true)) {stop("Save failed");return;}
			complete=true;
			stop(loaded?"Replay complete":"Saved in Rack user folder");
		}
	}
	void step() override {
		VideoNode::step();
		if(!lab) return;
#ifdef SC_TAKE_TEST
		if(!launched && std::getenv("SC_TEST_MODE") && APP->engine->getFrame()>24000) {
			launched=true;
			dump.open(asset::user("frames.rgba16f"),std::ios::binary);
			if(std::string(std::getenv("SC_TEST_MODE"))=="play") {
				openTake(std::filesystem::u8path(asset::user("reference.sctake")));
				if(!loaded) {stop("Load failed");return;}
			}
			lab->params[M::RUN].setValue(1);
		}
		if(playing&&!loaded&&frames>=84) {
			auto* m=APP->engine->getModule(patternId);
			if(m) m->params[Pattern::FREQUENCY].setValue(17.25f);
		}
#endif
		if(playing) {
			advance();
			if(!playing && !complete) frames=0;
		}
		else if(!lab->running.load()) {
			if(lab->params[M::RST].getValue()>.5f) {frames=0;lab->params[M::RUN].setValue(0);}
			else if(lab->params[M::RUN].getValue()>.5f) {
				playing=start();
				if(!playing) stop(message);
			}
		}
	}
	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto line=[&](int y,std::string s){
			drawText(args.vg,Vec(23,y),s,12,NVG_ALIGN_LEFT,brandRed(true),"ShareTechMono-Regular.ttf");
		};
		line(80,loaded?"REPLAY   48 kHz / 24 fps":"CAPTURE  48 kHz / 24 fps");
		line(101,message);
		line(122,string::f("%03d / 240   320 x 180",frames));
	}
	~TakePanel() override {
		if(playing) stop("Removed");
	}
	void onContextDestroy(const ContextDestroyEvent& e) override {
		if(playing) stop("Context lost");
		shader.release();
		VideoNode::onContextDestroy(e);
	}
};
}
