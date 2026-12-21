// Compiled only for the isolated offline host. Uses the actual Rack widget graph.
#include "../src/plugin.cpp"
#include <iostream>
#include <iomanip>
#include <map>
#include <stdexcept>

namespace video::offline {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
constexpr int rate=48000, fps=24, stride=rate/fps, frames=240, samples=frames*stride;
double elapsed(Clock::time_point start) {return std::chrono::duration<double>(Clock::now()-start).count();}
void require(bool ok,const std::string& msg) { if(!ok) throw std::runtime_error(msg); }

struct Graph {
	RecorderPanel* sink=nullptr;
	Module* transport=nullptr;
	std::map<int64_t,Module*> nodes;
	std::map<std::pair<int64_t,int>,engine::Input*> lanes;
	std::vector<engine::Param*> params;
	void visit(ModuleWidget* panel) {
		auto* m=panel->module;
		if(!nodes.emplace(m->id,m).second) return;
		require(m->model->slug!="Media" && m->model->slug!="TakeLab","Unsupported live source "+m->model->slug);
		for(auto* input:panel->getInputs()) {
			for(auto* cable:APP->scene->rack->getCablesOnPort(input)) {
				if(!cable->isComplete() || cable->inputPort!=input) continue;
				auto* output=cable->outputPort;
				if(dynamic_cast<VideoPort*>(output)) {
					auto* src=output->getAncestorOfType<VideoNode>();
					require(src && src->module,"Unsupported video source");
					visit(src);
				}
				else lanes[{m->id,input->portId}]=&m->inputs[input->portId];
			}
		}
	}
	Graph() {
		for(auto* panel:APP->scene->rack->getModules()) {
			auto* m=panel->module;
			if(auto* rec=dynamic_cast<RecorderPanel*>(panel)) {
				require(!sink,"Select a patch with one Recorder");
				sink=rec;
			}
			if(m->model->slug=="PatchMaster") transport=m;
			if(dynamic_cast<FormatMaster*>(m)) visit(panel);
		}
		require(sink,"No Recorder");
		visit(sink);
		nodes.erase(sink->module->id);
		for(auto& entry:nodes) {
			auto* m=entry.second;
			for(auto& p:m->params) params.push_back(&p);
			std::cout<<m->id<<" "<<m->model->slug<<" ";
		}
		std::cout<<"\nnodes="<<nodes.size()<<" lanes="<<lanes.size()<<" params="<<params.size()<<std::endl;
	}
};

uint64_t hashBytes(uint64_t hash,const void* bytes,size_t size) {
	auto p=static_cast<const unsigned char*>(bytes);
	for(size_t i=0;i<size;++i) hash=(hash^p[i])*1099511628211ull;
	return hash;
}
struct TrackFile {
	std::fstream file;
	bool save;
	uint64_t hash=14695981039346656037ull;
	TrackFile(const fs::path& path,bool capture):save(capture) {
		require(!save || !fs::exists(path),"Take exists");
		file.open(path,std::ios::binary|(save?std::ios::out:std::ios::in));
		require(bool(file),"Cannot open take");
	}
	void block(void* data,size_t n) {
		if(save) file.write(static_cast<char*>(data),n);
		else file.read(static_cast<char*>(data),n);
		require(bool(file),"Truncated take or write error");
		hash=hashBytes(hash,data,n);
	}
	template<class T> void scalar(T& value) { block(&value,sizeof value); }
	void check(uint64_t expected) {
		auto got=expected; scalar(got);
		require(got==expected,"Take does not match patch or graph");
	}
	void finish() {
		check(hash);
		if(!save) require(file.peek()==EOF,"Trailing take data");
		file.close();
		require(!file.fail(),"Could not close take");
	}
};

struct Event {int sample; int param; float value;};
struct Take {
	std::vector<float> audio=std::vector<float>(samples*2);
	std::vector<unsigned char> cv;
	std::vector<Event> events;
	void transfer(Graph& g,const fs::path& path,const fs::path& patch,bool save) {
		std::ifstream in(patch,std::ios::binary);
		require(bool(in),"Missing graph snapshot");
		std::string contents((std::istreambuf_iterator<char>(in)),{});
		TrackFile file(path,save);
		file.check(0x3248504152474353ull);
		file.check(hashBytes(14695981039346656037ull,contents.data(),contents.size()));
		file.check(g.params.size());
		file.check(g.lanes.size());
		for(auto& pair:g.lanes) {file.check(pair.first.first);file.check(pair.first.second);}
		uint64_t bytes=cv.size(), changes=events.size();
		file.scalar(bytes);file.scalar(changes);
		require(bytes<=uint64_t(samples)*g.lanes.size()*65 && changes<=uint64_t(samples)*g.params.size()
			&& (save || bytes+changes*sizeof(Event)<=fs::file_size(path)),"Invalid stream size");
		cv.resize(bytes);events.resize(changes);
		file.block(cv.data(),bytes);
		file.block(events.data(),changes*sizeof(Event));
		file.block(audio.data(),audio.size()*sizeof(float));
		file.finish();
		std::cout<<"cv_bytes="<<bytes<<" param_events="<<changes<<" take_hash="<<file.hash<<std::endl;
	}
	size_t pos=0, event=0;
	int sample=0;
	void to(Graph& g,int end) {
		for(;sample<=end;++sample) {
			while(event<events.size() && events[event].sample==sample) {
				auto& e=events[event++];
				g.params.at(e.param)->setValue(e.value);
			}
			for(auto& pair:g.lanes) {
				auto* port=pair.second;
				auto count=cv.at(pos++);
				if(count>16 || pos+count*4>cv.size()) throw std::runtime_error("Invalid CV data");
				port->channels=count;
				std::memcpy(port->voltages,cv.data()+pos,count*4);
				pos+=count*4;
			}
			Module::ProcessArgs args{float(rate),1.f/rate,sample};
			for(auto& entry:g.nodes) {
				auto* m=entry.second;
				if(!m->isBypassed()) m->process(args);
			}
		}
	}
};

void render(Graph& graph,Take& take,Size size,const fs::path& output) {
	ScopedGlState gl;
	glDisable(GL_DITHER);
	VideoProgram shader;
	require(shader.initialize(),"Shader initialization failed");
	VideoEncoder encoder;
	RecordingFormat format;
	format.size=size; format.bits=10; format.rate={fps}; format.sampleRate=rate;
	format.codec=RecordingCodec::HevcNvenc; format.gpuPlanes=true;
	std::string error;
	if(!encoder.open(output.u8string(),format,error) || !encoder.writeAudio(take.audio.data(),samples,error))
		throw std::runtime_error(error);
	RenderTarget planes;
	Size layout{size.width/4,size.height*3};
	require(planes.resize(layout,GL_RGBA16),"Cannot allocate planes");
	std::vector<uint16_t> pixels(size_t(size.width)*size.height*3);
	double process=0,draw=0,pipe=0;
	auto start=Clock::now();
	for(int i=0;i<frames;++i) {
		auto tick=Clock::now();
		take.to(graph,i*stride);
		process+=elapsed(tick);
		tick=Clock::now();
		const double now=double(i)/fps;
		RenderContext context{shader,now};
		context.time=now;
		context.format.master=0;
		context.format.size=size;
		context.format.rate={fps};
		auto image=readVideo(graph.sink->getInput(Recorder::IMAGE),context);
		if(image.error) throw std::runtime_error(image.error);
		require(image.texture.id && image.texture.size==size,"No video or wrong resolution");
		glBindFramebuffer(GL_FRAMEBUFFER,planes.fbo);
		glViewport(0,0,layout.width,layout.height);
		shader.draw(Pass::NvencPlanes,size,image.texture);
		glReadPixels(0,0,layout.width,layout.height,GL_RGBA,GL_UNSIGNED_SHORT,pixels.data());
		auto err=glGetError();
		if(err) throw std::runtime_error("GL error "+std::to_string(err));
		draw+=elapsed(tick);
		tick=Clock::now();
		if(!encoder.writePlanes(pixels,error)) throw std::runtime_error(error);
		pipe+=elapsed(tick);
		if(i==0 || (i+1)%24==0) std::cout<<i+1<<"/240 "<<elapsed(start)<<" s"<<std::endl;
	}
	auto end=Clock::now();
	if(!encoder.finish(error)) throw std::runtime_error(error);
	std::cout<<"process_s="<<process<<" draw_pack_read_s="<<draw<<" pipe_s="<<pipe<<" finish_s="<<elapsed(end)<<std::endl;
}

extern "C" __declspec(dllexport) int graphJob(const char* patch,const char* mode,const char* folder) try {
	auto start=Clock::now();
	std::cout<<std::fixed<<std::setprecision(4)<<"GPU "<<glGetString(GL_RENDERER)<<std::endl;
	while(glGetError()!=GL_NO_ERROR) {}
	const std::string action=mode;
	const auto dir=fs::u8path(folder);
	Graph g;
	auto* panel=g.sink;
	auto* rec=panel->recorder;
	auto* master=activeFormatMaster();
	require(master,"Format Master required");
	master->params[FormatMaster::CODEC].setValue(float(RecordingCodec::HevcNvenc));
	master->params[FormatMaster::OUTPUT_RATE].setValue(3);
	master->params[FormatMaster::AUTO_RENDER].setValue(0);
	master->params[FormatMaster::GATE].setValue(0);
	projectStorage().root=fs::absolute(dir).u8string();
	const auto file=dir/"performance.sctake";
	if(action=="capture") {
		require(!fs::exists(file),"Take already exists");
		double seconds=std::getenv("SC_DURATION")?std::stod(std::getenv("SC_DURATION")):10.;
		require(seconds>0 && seconds<double(INT64_MAX)/rate,"Invalid duration");
		const int64_t length=std::llround(seconds*rate);
		panel->toggleRecord();
		require(rec->take.busy(),"Cannot start Recorder: "+panel->prompt);
		if(g.transport) {
			g.transport->params.at(1).setValue(0);
			g.transport->params.at(0).setValue(1);
		}
		for(int64_t i=0;i<length && rec->take.busy();) {
			int n=int(std::min<int64_t>(256,length-i));
			APP->engine->stepBlock(n);
			i+=n;
			if(i%rate<n) std::cout<<"sample="<<i<<std::endl;
		}
		if(rec->take.busy()) panel->toggleRecord();
		rec->take.join();
		panel->stepTake();
		require(rec->take.state==RecorderPanel::TakeState::Saved && rec->take.count==uint64_t(length),
			"Recorder capture failed: "+panel->prompt);
		fs::rename(rec->take.path,file);
		std::cout<<"samples="<<rec->take.count<<" bytes="<<fs::file_size(file)<<std::endl;
	} else {
		require(action=="1080p"||action=="4k","Unknown resolution");
		const auto dest=dir/(action+".mp4");
		require(!fs::exists(dest),"Output exists");
		if(fs::exists(file)) {
			master->params[FormatMaster::OUTPUT_SIZE].setValue(action=="4k"?1:0);
			rec->lastTake=file.u8string();
			panel->takeProject=projectStorage().layout().project.u8string();
			panel->renderTake();
			do {
				panel->stepTake();
				if(panel->exporting && panel->exporting->frame%24==0)
					std::cout<<panel->exporting->frame<<"/"<<panel->exporting->frames<<std::endl;
			} while(panel->exporting);
			require(!panel->exportedFile.empty(),"Recorder export failed: "+panel->prompt);
			fs::rename(fs::u8path(panel->exportedFile),dest);
		} else {
			// Read-only compatibility with the first ten-second graph benchmark.
			Take t;
			t.transfer(g,dir/"performance.scgraph",fs::u8path(patch),false);
			render(g,t,action=="4k"?Size{3840,2160}:Size{1920,1080},dest);
		}
	}
	std::cout<<"mode="<<action<<" total_s="<<elapsed(start)<<std::endl;
	return 0;
} catch(const std::exception& e) {
	std::cerr<<"Graph error: "<<e.what()<<std::endl;
	return 1;
}
}
