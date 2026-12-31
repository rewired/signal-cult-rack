#pragma once
#include "project_storage.hpp"
#include "performance.hpp"
#include <ctime>

namespace video {

struct Recorder : StyledModule {
	// Preserve jack IDs for existing patches. Old live encoder params are intentionally ignored.
	enum { IMAGE, RECORD_CV, LEFT, RIGHT, INPUTS };
	performance::Capture take;
	// A second edge before the UI starts recording cancels the pending start.
	std::atomic<unsigned> toggle{0};
	std::atomic<bool> gateMode{false};
	dsp::SchmittTrigger trigger;
	std::string lastTake;

	Recorder() {
		config(0,INPUTS,0,0);
		configInput(IMAGE,"Video");
		configInput(RECORD_CV,"Record trigger or RUN gate");
		configInput(LEFT,"Audio left / mono");
		configInput(RIGHT,"Audio right");
	}
	void process(const ProcessArgs& args) override {
		using State=performance::Capture::State;
		bool rise=trigger.process(getInput(RECORD_CV).getVoltage(),.1f,1.f);
		if(gateMode.load()) {
			auto armed=State::Armed;
			if(rise) take.state.compare_exchange_strong(armed,State::Recording);
			if(!trigger.isHigh() && take.state==State::Recording) take.stop();
		} else if(rise) {
			if(take.busy()) take.stop();
			else toggle.fetch_xor(1u);
		}
		if(take.state!=State::Recording) return;
		float left=clamp(getInput(LEFT).getVoltage()/5.f,-1.f,1.f);
		float right=clamp(getInput(RIGHT).getNormalVoltage(left*5.f)/5.f,-1.f,1.f);
		take.push(args,left,right);
	}
};

struct RecorderPanel : Panel, VideoConsumer {
	// Capture stores graph and sample data, never the live texture. Export
	// requests a fresh root frame without a sampler and retains raw RGBA.
	bool samplesOnly(int port,const GraphSnapshot&) const override {
		return port==Recorder::IMAGE;
	}
	using TakeState=performance::Capture::State;
	using Path=std::filesystem::path;
	Recorder* recorder;
	std::unique_ptr<performance::Export> exporting;
	std::string pendingTake,exportedFile,prompt,takeProject;
	ExportSettings settings;
	FrameRate selectedRate{0};
	ProjectStorage::Layout job;
	TakeState lastState=TakeState::Idle;
	bool autoPending=false;
	bool offlineBusy() const { return exporting || !pendingTake.empty() || (recorder && recorder->take.busy()); }

	static std::string duration(double seconds) {
		int t=int(seconds);
		return string::f("%02d:%02d:%02d",t/3600,t/60%60,t%60);
	}
	static std::string fpsNumber(FrameRate rate) {
		return rate.denominator==1?std::to_string(rate.numerator):string::f("%.3f",rate.fps());
	}
	void cancelExport() {
		pendingTake.clear();
		exporting.reset();
		prompt="Render cancelled";
	}
	bool selected() const {
		return recorder && !recorder->lastTake.empty() && takeProject==projectStorage().layout().project.u8string();
	}
	void renderTake() {
		if(exporting || !pendingTake.empty()) {cancelExport();return;}
		if(!recorder || offlineBusy()) return;
		auto* master=activeFormatMaster();
		if(!master) {prompt="Need Format Master";return;}
		if(!projectStorage().prepare()) {prompt="Check project folder";return;}
		if(!selected()) {prompt="Select take in Master";return;}
		job=projectStorage().layout();
		settings=master->outputSettings();
		pendingTake=recorder->lastTake;
	}
	void stepTake() {
		auto state=recorder->take.state.load();
		if(state!=lastState) {
			lastState=state;
			if(state==TakeState::Saved) {
				recorder->lastTake=recorder->take.path.u8string();
				takeProject=job.project.u8string();
				selectedRate=settings.rate;
				auto* reason=recorder->take.error.load();
				prompt=reason?reason:"Take saved";
				if(!reason && autoPending) pendingTake=recorder->lastTake;
				autoPending=false;
			}
			if(state==TakeState::Error) {
				auto* reason=recorder->take.error.load();
				prompt=reason?reason:"No samples recorded";
			}
			if(state==TakeState::Idle) prompt="Arm cancelled";
		}
		if((pendingTake.empty()&&!exporting) || !glfwGetCurrentContext()) return;
		ScopedGlState gl;
		while(glGetError()!=GL_NO_ERROR) {}
		glDisable(GL_DITHER);
		try {
			if(!pendingTake.empty()) {
				auto path=std::filesystem::u8path(pendingTake);
				pendingTake.clear();
				exportedFile.clear();
				performance::check(job.writable(),"Check project folder");
				RecordingFormat fmt;
				fmt.size=presets[settings.size].size;
				fmt.codec=settings.encoding();
				fmt.bits=settings.bits();
				fmt.workDirectory=job.temp.u8string();
				auto base=job.videos/path.stem();
				base+=settings.size==2?"-4K":"-1080p";
				const std::string ext=ExportSettings::extensions[settings.codec];
				auto dest=base;
				dest+=ext;
				auto reserved=[&] {
					for(auto* w:APP->scene->rack->getModules()) {
						auto* other=dynamic_cast<RecorderPanel*>(w);
						if(other && other->exporting && other->exporting->destination==dest) return true;
					}
					return false;
				};
				for(int j=2;std::filesystem::exists(dest) || reserved();++j) {
					dest=base; dest+="-"+std::to_string(j)+ext;
				}
				exporting=std::make_unique<performance::Export>(path,dest,fmt);
				prompt.clear();
			}
			const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(15);
			do {
				if(exporting->next()) {
					double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-exporting->start).count();
					exportedFile=exporting->destination.u8string();
					prompt=string::f("Saved · %.2f s",elapsed);
					exporting.reset();
					break;
				}
				if(exporting->queue.blocked) break;
			} while(std::chrono::steady_clock::now()<deadline);
		} catch(const std::exception& e) {
			pendingTake.clear();
			exporting.reset();
			prompt=e.what();
			WARN("Offline export: %s",e.what());
		}
	}
	Path takePath() const {
		auto now=std::time(nullptr);
		std::tm local{};
#ifdef _WIN32
		performance::check(!localtime_s(&local,&now),"Cannot name take");
#else
		performance::check(localtime_r(&now, &local) != nullptr, "Cannot name take");
#endif
		char stamp[32]{};
		std::strftime(stamp,sizeof(stamp),"-%Y-%m-%d_%H-%M-%S",&local);
		auto base=ProjectStorage::patchName()+stamp;
		for(int i=1;i<=1000;++i) {
			auto name=std::filesystem::u8path(base+(i>1?"-"+std::to_string(i):"")+".sctake");
			auto temp=job.temp/name;
			temp+=".part";
			if(!std::filesystem::exists(job.takes/name) && !std::filesystem::exists(temp)) return job.takes/name;
		}
		throw std::runtime_error("Cannot name take");
	}
	void toggleRecord(bool manual=false) {
		if(!recorder || exporting || !pendingTake.empty()) return;
		if(recorder->take.busy()) { recorder->take.stop(); return; }
		stepTake();
		if(offlineBusy()) return;
		auto* master=activeFormatMaster();
		if(!master) {prompt="Need Format Master";return;}
		settings=master->outputSettings();
		if(settings.gate && !manual) return;
		auto& storage=projectStorage();
		if(!storage.prepare() && !(manual && storage.choose())) {prompt="Set project in Master";return;}
		try {
			job=storage.layout();
			recorder->gateMode=settings.gate;
			recorder->take.start(recorder,getInput(Recorder::IMAGE),takePath(),settings.rate,job.temp,settings.gate);
			autoPending=settings.automatic;
			lastState=settings.gate?TakeState::Armed:TakeState::Recording;
			prompt.clear();
		} catch(const std::exception& e) {prompt=e.what();}
	}

	explicit RecorderPanel(Recorder* m):Panel(m,12,"Recorder"),recorder(m) {
		addChild(new Section({Vec(inset,56),Vec(156,111)},Section::Glass));
		auto* render=selectionButton(*this,Vec(inset,179),Vec(156,choiceHeight),
			[this]{return exporting?"Cancel render":"Render take";},[this]{renderTake();});
		render->menuIndicator=false;
		render->symbol("save");
		controlBank(inset,156,1,nullptr,rowTop(6)+10.f);
		const float y=rowY(6)+10.f;
		addInput(createInputCentered<CvPort>(Vec(portOffset,y),m,Recorder::RECORD_CV));
		auto* record=createWidget<RoundAction>(Vec(49,y-12));
		record->lit=[this]{return recorder && recorder->take.busy();};
		record->fire=[this]{toggleRecord(true);};
		addChild(record);
		addChild(new Caption(Vec(80,y),"REC / STOP",NVG_ALIGN_LEFT));
		addChild(new Caption(Vec(portOffset,ioTop-8),"VIDEO"));
		addChild(new Caption(Vec(115,ioTop-8),"AUDIO"));
		inputSection(1);
		videoIn(Recorder::IMAGE);
		addChild(new Section({Vec(64,ioTop),Vec(104,ioHeight)},Section::InputArea));
		for(int i=0;i<2;++i) {
			float x=90+52*i;
			addInput(createInputCentered<CvPort>(Vec(x,portY),m,Recorder::LEFT+i));
			portCaption(x,i?"R":"L / MONO",false);
		}
	}

	void step() override {
		if(recorder) {
#ifdef SC_MEDIA_QA
			#include "../tests/media_qa.inc"
#endif
#ifdef SC_RECORDER_QA
			#include "../tests/recorder_qa.inc"
#endif
			stepTake();
			if(recorder->toggle.exchange(0) && !exporting && pendingTake.empty()) {
				toggleRecord();
				// Preparation may span another edge before Capture becomes busy.
				if(recorder->take.busy() && recorder->toggle.exchange(0))
					recorder->take.stop();
			}
			if(!offlineBusy()) {
				if(auto* master=activeFormatMaster()) {
					recorder->gateMode=master->outputSettings().gate;
					if(prompt=="Need Format Master" || (prompt=="Set project in Master" && projectStorage().ready)) prompt.clear();
				}
			}
		}
		Panel::step();
	}
	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		auto* vg=args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg,14,57,152,109);
		auto line=[&](int i,const std::string& text){
			drawText(vg,Vec(90,69+i*21),text,11,NVG_ALIGN_CENTER,brandRed(true),"ShareTechMono-Regular.ttf");
		};
		if(exporting) {
			auto& e=*exporting;
			double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-e.start).count();
			line(0,string::f("RENDER %.1f%%",100.*e.frame/e.frames));
			line(1,std::to_string(e.frame)+" / "+std::to_string(e.frames));
			line(2,string::f("%.1f fps",e.frame/std::max(.001,elapsed)));
			line(3,"Elapsed "+duration(elapsed));
			if(e.frame) line(4,"Left "+duration(elapsed*(e.frames-e.frame)/e.frame));
		} else if(recorder && recorder->take.busy()) {
			auto& cap=recorder->take;
			line(0,cap.state==TakeState::Armed?"WAITING FOR RUN":cap.state==TakeState::Saving?"SAVING TAKE":"RECORDING");
			line(1,duration(double(cap.count.load())/cap.rate));
			line(2,string::f("%.1f MB",double(cap.head.load())/1e6));
			line(3,fpsNumber(settings.rate)+" fps");
			line(4,autoPending?"Render after stop":"Save take only");
		} else {
			auto* master=activeFormatMaster();
			auto out=master?master->outputSettings():ExportSettings{};
			if(selected() && selectedRate.numerator) out.rate=selectedRate;
			line(0,prompt.empty()?(recorder && !master?"Need Format Master":selected()?"TAKE READY":"READY"):prompt);
			line(1,std::string(out.size==2?"4K UHD":"1080p")+" · "+fpsNumber(out.rate)+" fps");
			line(2,out.encoding()==RecordingCodec::ProRes4444?"ProRes 4444 + Alpha":ExportSettings::codecs[out.codec]);
			line(3,std::to_string(out.displayBits())+" bit · "+(out.gate?"RUN gate":"Manual"));
			line(4,out.automatic?"Render after stop":"Save take only");
		}
		nvgRestore(vg);
	}
	void onContextDestroy(const ContextDestroyEvent& event) override {
		if(recorder) recorder->take.stop();
		exporting.reset();
		pendingTake.clear();
		Panel::onContextDestroy(event);
	}
};

inline Frame offlinePreview(PortWidget* input) {
	auto* rack=APP->scene->rack;
	for(auto* w:rack->getModules()) {
		auto* panel=dynamic_cast<RecorderPanel*>(w);
		if(!panel || !panel->exporting || !panel->settings.monitor) continue;
		const auto& graph=LiveRoutes::current().graph;
		auto* monitor=graph.source({input->module->id,input->portId});
		auto* recording=graph.source({panel->module->id,Recorder::IMAGE});
		if(monitor && recording && *monitor==*recording)
			return panel->exporting->preview;
	}
	return {};
}
} // namespace video
