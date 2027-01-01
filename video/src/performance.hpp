#pragma once
#include <chrono>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif
#include <filesystem>
#include <fstream>
#include <thread>
#include <stdexcept>
#include <map>
#include "frame_rate.hpp"
#include "text_cue.hpp"

namespace video::performance {
namespace fs=std::filesystem;
using Json=std::unique_ptr<json_t,decltype(&json_decref)>;
constexpr uint64_t magic=0x33564b544353ull;
constexpr uint64_t seed=14695981039346656037ull;
inline void check(bool ok,const char* why) { if(!ok) throw std::runtime_error(why); }
inline void digest(uint64_t& hash,const void* bytes,size_t length) {
	auto p=static_cast<const unsigned char*>(bytes);
	while(length--) hash=(hash^*p++)*1099511628211ull;
}
// Inspect only the bounded header for the idle recorder display. Export
// separately validates the graph, sample stream and checksum.
inline FrameRate takeRate(const fs::path& file) {
	std::ifstream f(file,std::ios::binary);
	uint64_t tag=0,length=0;
	f.read(reinterpret_cast<char*>(&tag),8);
	f.read(reinterpret_cast<char*>(&length),8);
	if(!f || tag!=magic || !length || length>64*1024*1024) return {0};
	std::string data(size_t(length),' ');
	if(!f.read(data.data(),length)) return {0};
	Json root(json_loadb(data.data(),length,0,nullptr),json_decref);
	auto* clock=json_object_get(root.get(),"clock");
	int n=int(json_integer_value(json_array_get(clock,1)));
	int d=int(json_integer_value(json_array_get(clock,2)));
	if(d<=0 || d>1001 || n<d || n>60*d) return {0};
	return {n,d};
}
struct Guard {
	std::shared_ptr<std::atomic<uint64_t>> token;
	uint64_t version;
	explicit Guard(StyledModule* m):token(m->takeRevision),version(token->load()) {}
	bool changed() const { return version!=token->load(std::memory_order_relaxed); }
};

} // namespace video::performance
#include "take_media.hpp"
namespace video::performance {

// Extension of the take parameter index space. Keep all original Rack
// indices unchanged. Order is node, control, then slot as defined here.
// Older takes contain no such changes and retain their JSON defaults.
struct TakeControls {
	std::vector<CvControl*> controls;
	static constexpr size_t width = 14;
	// Append cue state after all modulation slots to preserve old take indices.
	std::vector<TextCue*> cues;
	void collect(StyledModule& m) {
		m.collectTakeControls(controls);
		if (auto* cue = dynamic_cast<TextCue*>(&m)) cues.push_back(cue);
	}
	size_t size() const { return width * controls.size() + cues.size(); }

	template<class Emit>
	void changes(float* last, bool first, uint32_t index, Emit emit) const {
		auto sample = [&](const auto& setting) {
			const float value = float(setting.load(std::memory_order_relaxed));
			if (first || value != last[index])
				emit(index, last[index] = value);
			++index;
		};
		for (auto* c : controls) {
			sample(c->depth); sample(c->offset); sample(c->additive);
			sample(c->bipolar); sample(c->locked);
			auto& f = c->field;
			if (!f.supported) {
				index += width - 5;
				continue;
			}
			sample(f.depth); sample(f.offset); sample(f.low); sample(f.high);
			sample(f.bipolar); sample(f.invert); sample(f.channel);
			sample(f.source); sample(f.operation);
		}
		for (auto* cue : cues) sample(cue->trigIndex);
	}

	void apply(size_t index, float value) {
		if (index >= width * controls.size()) {
			auto* cue = cues.at(index - width * controls.size());
			const int count = cue->cueCount.load();
			check(std::isfinite(value) && value == std::floor(value) &&
				(count ? value >= 0 && value < count : value == -1), "Invalid take cue index");
			cue->replayIndex = int(value);
			return;
		}
		auto* c = controls.at(index / width);
		auto& f = c->field;
		const auto slot = index % width;
		check(std::isfinite(value) && (slot < 5 || f.supported), "Invalid take modulation");
		auto discrete = [&](int max) {
			check(value >= 0 && value <= max && std::floor(value) == value, "Invalid take option");
			return int(value);
		};
		auto normalized = [&](float min = 0.f) {
			check(value >= min && value <= 1.f, "Invalid take modulation range");
			return value;
		};
		switch (slot) {
			case 0: c->depth = normalized(-1); break;
			case 1: c->offset = normalized(-1); break;
			case 2: c->additive = discrete(1); break;
			case 3: c->bipolar = discrete(1); break;
			case 4: c->locked = discrete(1); break;
			case 5: f.depth = normalized(); break;
			case 6: f.offset = normalized(-1); break;
			case 7: f.low = normalized(); break;
			case 8: f.high = normalized(); break;
			case 9: f.bipolar = discrete(1); break;
			case 10: f.invert = discrete(1); break;
			case 11: f.channel = discrete(4); break;
			case 12: f.source = discrete(3); break;
			case 13: f.operation = discrete(2); break;
		}
	}
};

// Module parameter arrays are stable for the lifetime of the take. Compare
// four values per pass, including on samples between video frames.
struct ParamGroups {
	struct Group { engine::Param* data; size_t count; };
	std::vector<Group> groups;
	size_t count=0;
	TakeControls modulation;
	void add(StyledModule& m) {
		add(m.params);
		const auto before = modulation.size();
		modulation.collect(m);
		count += modulation.size() - before;
	}
	void add(std::vector<engine::Param>& params){
		if(!params.empty())groups.push_back({params.data(),params.size()});
		count+=params.size();
	}
	template<class Emit>
	void changes(float* last,bool first,Emit emit) const {
		uint32_t index=0;
		for(auto group:groups){
			auto* data=group.data;
			size_t j=0;
#if defined(__SSE__) || defined(_M_X64)
			for(;j+4<=group.count;j+=4,index+=4){
				auto values=_mm_setr_ps(data[j].getValue(),data[j+1].getValue(),data[j+2].getValue(),data[j+3].getValue());
				int mask=first?15:_mm_movemask_ps(_mm_cmpneq_ps(values,_mm_loadu_ps(last+index)));
				if(!mask)continue;
				_mm_storeu_ps(last+index,values);
				for(int lane=0;lane<4;++lane)
					if(mask&(1<<lane))emit(index+lane,last[index+lane]);
			}
#endif
			for(;j<group.count;++j,++index){
				float value=data[j].getValue();
				if(first || value!=last[index])emit(index,last[index]=value);
			}
		}
		modulation.changes(last, first, index, emit);
	}
};

// Only the UI traverses Rack widgets. The engine gets stable, pre-indexed inputs.
struct Snapshot {
	Json root{json_object(),json_decref};
	std::vector<Guard> guards;
	std::vector<MediaTrack> media;
	ParamGroups params;
	std::vector<engine::Input*> inputs;
	std::map<int64_t,int> ids;
	json_t* nodes=json_array();
	json_t* wires=json_array();
	json_t* lanes=json_array();
	json_t* expanders=json_array();

	// Stop at the actual analog boundary. Record the received samples, so
	// replay needs neither the external plugin nor a live feedback loop.
	engine::Input phase{};
	bool hasAnalog=false;
	int analogSource(const LiveRoutes& routes, StyledModule* dest, PortWidget* input) {
		auto* jack=dynamic_cast<VideoPort*>(input);
		if (!jack || !jack->acceptsAnalog()) return -1;
		const GraphInput key{dest->id,input->portId};
		auto* lane=dest->wire(key.port,false);
		const int options=lane ? lane->settings.load() : 0;
		if (!routes.lanes.count(key) && (!(options&15) || !routes.graph.source(key))) return -1;
		const int index=int(json_array_size(nodes));
		auto* model=pluginInstance->getModel("LumaDrive");
		check(model,"Missing analog decoder");
		std::unique_ptr<Module> decoder(model->createModule());
		// Rack assigns live IDs within the JSON-safe 53-bit range.
		decoder->id=(int64_t(1)<<60)+index;
		const int mode=geometryInput::decodeMode(jack->kind, options&15);
		const bool geometry=mode>=geometryInput::Closed;
		decoder->params[LumaDrive::MODE].setValue(geometry ? int(luma::Mono) : mode ? mode : int(luma::Adaptive));
		decoder->params[LumaDrive::ANALOG_RANGE].setValue((options>>4)&3);
		decoder->params[LumaDrive::SYNC_DELAY].setValue(options>>6);
		auto* node=decoder->toJson();
		json_object_set_new(node,"takeAnalog",json_boolean(mode==0));
		if (geometry) json_object_set_new(node,"takeGeometry",json_integer(mode));
		json_array_append_new(nodes,node);
		inputs.push_back(&dest->inputs.at(key.port));
		json_array_append_new(lanes,json_pack("[ii]",index,LumaDrive::SIGNAL));
		hasAnalog=true;
		return index;
	}

	int visit(const LiveRoutes& routes, int64_t moduleId) {
		auto it=ids.find(moduleId);
		if(it!=ids.end()) return it->second;
		auto* node=liveNode(moduleId);
		check(node && node->module,"Unsupported video source");
		auto* m=dynamic_cast<StyledModule*>(node->module);
		check(m && !m->isBypassed(),"Unbypass video modules");
		check(m->model->slug!="TakeLab","Unsupported take source");
		check(m->model->slug!="Splice" && m->model->slug!="VideoReceive",
			"Bridge and Video Receive need live sources. Record their output as media first.");
		int id=int(json_array_size(nodes));
		ids[moduleId]=id;
		guards.emplace_back(m);
		json_array_append_new(nodes,m->toJson());
		if(auto* mesh=dynamic_cast<Mesh*>(m))
			check(mesh->loadError.empty(),"Reload GLB in Mesh before recording");
		if(auto* source=dynamic_cast<Media*>(m)) {
			auto state=source->player.snapshot();
			check(state.frame && state.error.empty() && state.timeline->valid,"Load Media before recording");
			auto* data=json_object_get(json_array_get(nodes,id),"data");
			json_object_set_new(data,"takeSource",json_string(mediaStamp(state.path).c_str()));
			json_object_set_new(data,"takeVideo",json_boolean(state.video));
			json_object_set_new(data,"takeFfmpeg",json_boolean(state.ffmpeg));
			if(state.frame->planar())json_object_set_new(data,"take420",json_true());
			media.push_back({state.timeline,{}});
			state.timeline->read(media.back().selected);
		}
		// An explicit Luma Drive may switch to a synchronized mode during
		// the take. Keep its automation and record the clock even in Level.
		if (dynamic_cast<LumaDrive*>(m)) hasAnalog=true;
		params.add(*m);
		for(auto* input:node->getInputs()) {
			const GraphInput key{moduleId,input->portId};
			check(!routes.invalid.count(key),"Unsupported video source");
			if(auto* sampled=m->sampledTakeInput(key.port); sampled && (routes.graph.source(key) || routes.lanes.count(key))) {
				inputs.push_back(sampled);
				json_array_append_new(lanes,json_pack("[ii]",id,key.port));
			} else if(int analog=analogSource(routes,m,input); analog>=0) {
				json_array_append_new(wires,json_pack("[iiii]",id,key.port,analog,0));
			} else if(auto* output=routes.graph.source(key)) {
				const TakeWire wire{id,key.port,visit(routes,output->module),output->port};
				json_array_append_new(wires,json_pack("[iiii]",wire.destination,wire.input,wire.source,wire.output));
			} else if(routes.lanes.count(key)) {
				inputs.push_back(&m->inputs.at(key.port));
				json_array_append_new(lanes,json_pack("[ii]",id,key.port));
			}
		}
		if(auto* mesh=dynamic_cast<Mesh*>(m)) {
			if(auto* exp=dynamic_cast<MeshCV*>(mesh->rightExpander.module); exp && !exp->isBypassed() && !ids.count(exp->id)) {
				int expId=int(json_array_size(nodes));
				ids[exp->id]=expId;
				guards.emplace_back(exp);
				json_array_append_new(nodes,exp->toJson());
				params.add(*static_cast<StyledModule*>(exp));
				for(int p=0;p<int(exp->inputs.size());++p) {
					if(exp->inputs[p].isConnected()) {
						inputs.push_back(&exp->inputs[p]);
						json_array_append_new(lanes,json_pack("[ii]",expId,p));
					}
				}
				json_array_append_new(expanders,json_pack("[ii]",id,expId));
			}
		}
		if(m->model && m->model->plugin==pluginInstance &&
			(m->model->slug=="VectorText" || m->model->slug=="ShaderRite")) {
			const char* expected = m->model->slug=="VectorText" ? "TextCue" : "ShaderRiteAudio";
			auto* exp=m->leftExpander.module;
			if(exp && exp->model && exp->model->plugin==pluginInstance && exp->model->slug==expected &&
				!exp->isBypassed() && !ids.count(exp->id)) {
				int expId=int(json_array_size(nodes));
				ids[exp->id]=expId;
				guards.emplace_back(static_cast<StyledModule*>(exp));
				json_array_append_new(nodes,exp->toJson());
				params.add(*static_cast<StyledModule*>(exp));
				for(int p=0;p<int(exp->inputs.size());++p) {
					if(exp->inputs[p].isConnected()) {
						inputs.push_back(&exp->inputs[p]);
						json_array_append_new(lanes,json_pack("[ii]",expId,p));
					}
				}
				json_array_append_new(expanders,json_pack("[ii]",expId,id));
			}
		}
		if(auto* sc=dynamic_cast<ShaderRite*>(m)) {
			engine::Module* leftMod=sc;
			int leftId=id;
			for(int bank=0;bank<kShaderRiteMaxBanks;++bank) {
				auto* exp=dynamic_cast<ShaderRiteCV*>(leftMod->rightExpander.module);
				if(!exp || exp->isBypassed() || ids.count(exp->id)) break;
				int expId=int(json_array_size(nodes));
				ids[exp->id]=expId;
				guards.emplace_back(exp);
				json_array_append_new(nodes,exp->toJson());
				params.add(*static_cast<StyledModule*>(exp));
				for(int p=0;p<int(exp->inputs.size());++p) {
					if(exp->inputs[p].isConnected()) {
						inputs.push_back(&exp->inputs[p]);
						json_array_append_new(lanes,json_pack("[ii]",expId,p));
					}
				}
				json_array_append_new(expanders,json_pack("[ii]",leftId,expId));
				leftMod=exp;
				leftId=expId;
			}
		}
		return id;
	}
	Snapshot(StyledModule* recorder,PortWidget* input,int rate,FrameRate fps) {
		json_object_set_new(root.get(),"nodes",nodes);
		json_object_set_new(root.get(),"wires",wires);
		json_object_set_new(root.get(),"lanes",lanes);
		json_object_set_new(root.get(),"expanders",expanders);
		guards.emplace_back(recorder);
		const auto& routes=LiveRoutes::current();
		const GraphInput key{recorder->id,input->portId};
		auto* source=routes.graph.source(key);
		auto* node=source?liveNode(source->module):nullptr;
		auto* output=node?dynamic_cast<VideoPort*>(node->getOutput(source->port)):nullptr;
		int outputPort=0;
		if (analogSource(routes,recorder,input)<0) {
			check(output && output->kind!=VideoKind::Vector,"Connect a video source");
			visit(routes,source->module);
			outputPort=source->port;
		}
		if (hasAnalog) {
			// One constant lane shared by all decoders, emitted once on sample zero.
			phase.channels=1;
			inputs.push_back(&phase);
			json_object_set_new(root.get(),"analogPhase",json_true());
		}
		if(!json_array_size(expanders)) json_object_del(root.get(),"expanders");
		json_object_set_new(root.get(),"output",json_integer(outputPort));
		check(rate>0 && fps.numerator>0 && fps.denominator>0,"Invalid clock");
		json_object_set_new(root.get(),"clock",json_pack("[iii]",rate,fps.numerator,fps.denominator));
		json_object_set_new(root.get(),"fit",json_integer(int(currentProjectFormat().fit)));
	}
};

struct Capture {
	enum class State { Idle, Armed, Recording, Saving, Saved, Error };
	std::atomic<State> state{State::Idle};
	std::atomic<bool> producing{false};
	std::atomic<uint64_t> count{0};
	std::atomic<const char*> error{nullptr};
	std::thread writer;
	std::unique_ptr<Snapshot> graph;
	std::vector<float> last;
	struct Lane { uint8_t channels=255; float v[16]; };
	std::vector<Lane> lanes;
	int rate=0;
	int64_t expected=0;
	uint64_t mediaFrame=0,nextMediaSample=0,scale=0,numerator=0;
	fs::path path;
	// Single engine producer, single disk consumer. All memory allocated before arming.
	static constexpr size_t capacity=16*1024*1024;
	std::vector<unsigned char> ring, scratch;
	std::atomic<uint64_t> head{0},tail{0};

	~Capture() { stop(); join(); }
	void join() { if(writer.joinable()) writer.join(); }
	bool busy() const { auto s=state.load(); return s==State::Armed || s==State::Recording || s==State::Saving; }
	void stop() {
		auto running=state.load();
		while((running==State::Armed || running==State::Recording) &&
			!state.compare_exchange_weak(running,State::Saving)) {}
	}
	void fail(const char* msg) { error.store(msg); stop(); }

	void start(StyledModule* rec,PortWidget* input,const fs::path& dest,FrameRate fps,const fs::path& workDir,bool armed=false) {
		check(!busy(),"Already capturing");
		join();
		rate=int(APP->engine->getSampleRate());
		graph=std::make_unique<Snapshot>(rec,input,rate,fps);
		path=dest;
		auto temp=workDir/path.filename(); temp+=".part";
		check(!fs::exists(path)&&!fs::exists(temp),"Take already exists");
		std::ofstream out(temp,std::ios::binary);
		check(bool(out),"Cannot create take");
		std::unique_ptr<char,decltype(&std::free)> json(json_dumps(graph->root.get(),JSON_COMPACT),std::free);
		check(bool(json),"Graph serialization failed");
		const uint64_t length=std::strlen(json.get());
		uint64_t hash=seed;
		digest(hash,json.get(),length);
		out.write(reinterpret_cast<const char*>(&magic),8);
		out.write(reinterpret_cast<const char*>(&length),8);
		out.write(json.get(),length);
		check(bool(out),"Cannot write graph");
		mediaFrame=nextMediaSample=0;
		scale=uint64_t(rate)*fps.denominator;
		numerator=fps.numerator;
		scratch.resize(16+graph->media.size()*sizeof(MediaSelection)+graph->inputs.size()*69+graph->params.count*8);
		check(scratch.size()<capacity,"Graph too large");
		ring.resize(capacity);
		last.resize(graph->params.count);
		lanes.assign(graph->inputs.size(),Lane{});
		head=0; tail=0; count=0; error=nullptr;
		state=armed?State::Armed:State::Recording;
		try {
			writer=std::thread([this,temp,hash,out=std::move(out)]() mutable {
				for(;;) {
					auto current=state.load();
					bool done=current!=State::Recording && current!=State::Armed && !producing.load();
					auto r=tail.load();
					size_t offset=r%capacity;
					size_t n=std::min<size_t>(head.load()-r,capacity-offset);
					if(!n) {
						if(done) break;
						std::this_thread::sleep_for(std::chrono::milliseconds(2));
						continue;
					}
					if(!out.write(reinterpret_cast<const char*>(ring.data()+offset),n)) {
						fail("Take disk write failed");
						while(producing.load()) std::this_thread::yield();
						break;
					}
					digest(hash,ring.data()+offset,n);
					tail.store(r+n);
				}
				uint64_t total=count.load();
				if(!total && !error.load()) {
					out.close();
					std::error_code ec;
					fs::remove(temp,ec);
					state=State::Idle;
					return;
				}
				digest(hash,&total,8);
				out.write(reinterpret_cast<const char*>(&total),8);
				out.write(reinterpret_cast<const char*>(&hash),8);
				out.close();
				std::error_code ec;
				if(!out) error="Cannot finish take";
				// A clock or routing change ends the take at the last complete
				// sample. Publish that prefix only if every disk write succeeded.
				if(total && out) {
					fs::rename(temp,path,ec);
					if(ec) error="Cannot save take";
				}
				state=total && out && !ec ? State::Saved : State::Error;
			});
		} catch(...) { state=State::Idle; throw; }
	}

	void push(const Module::ProcessArgs& args,float left,float right) {
		if(state.load()!=State::Recording) return;
		producing.store(true);
		struct Exit { std::atomic<bool>& flag; ~Exit(){flag.store(false);} } release{producing};
		if(state.load()!=State::Recording) return;
		auto i=count.load(std::memory_order_relaxed);
		if(args.sampleRate!=rate || (i && expected!=args.frame)) return fail("Audio clock changed");
		expected=args.frame+1;
		if(!i && graph->hasAnalog) graph->phase.voltages[0]=float(luma::phaseIndex(args.frame));
		for(const auto& guard:graph->guards) if(guard.changed()) return fail("Graph changed");
		auto* begin=scratch.data();
		auto* p=begin+16;
		uint32_t n=0,k=0;
		for(uint32_t j=0;j<lanes.size();++j) {
			auto& l=lanes[j];
			auto* port=graph->inputs[j];
			uint8_t channels=port->getChannels();
			const size_t size=channels*sizeof(float);
			if(channels==l.channels && !std::memcmp(port->voltages,l.v,size)) continue;
			l.channels=channels;
			std::memcpy(l.v,port->voltages,size);
			std::memcpy(p,&j,4); p+=4; *p++=channels;
			std::memcpy(p,l.v,size); p+=size; ++n;
		}
		graph->params.changes(last.data(),!i,[&](uint32_t j,float v){
			std::memcpy(p,&j,4); std::memcpy(p+4,&v,4); p+=8; ++k;
		});
		// Match Export::next's integer frame clock, including fractional rates.
		if(!graph->media.empty() && i==nextMediaSample) {
			for(auto& track:graph->media) {
				if(!track.timeline->valid.load()) return fail("Media changed");
				track.timeline->read(track.selected);
				std::memcpy(p,&track.selected,sizeof(track.selected));
				p+=sizeof(track.selected);
			}
			nextMediaSample=++mediaFrame*scale/numerator;
		}
		std::memcpy(begin,&left,4); std::memcpy(begin+4,&right,4);
		std::memcpy(begin+8,&n,4); std::memcpy(begin+12,&k,4);
		auto w=head.load(std::memory_order_relaxed);
		size_t bytes=p-begin, offset=w%capacity;
		if(w-tail.load()+bytes>capacity) return fail("Take buffer full");
		size_t first=std::min(bytes,capacity-offset);
		std::memcpy(ring.data()+offset,begin,first);
		std::memcpy(ring.data(),begin+first,bytes-first);
		count.store(i+1);
		head.store(w+bytes);
	}
};


} // namespace video::performance
#include "export_queue.hpp"
namespace video::performance {
// Playback owns private modules and evaluators outside the live Rack engine.
std::unique_ptr<VideoEvaluator> makeModuleEvaluator(StyledModule* module);

struct Export {
	engine::Input phase{};
#ifdef SC_PERF_TEST
	// Count only replay fallbacks, excluding live panels created by test fixtures.
	inline static thread_local size_t panelCreations = 0;
#endif
	std::ifstream stream;
	std::array<unsigned char,65536> buffer{};
	size_t pos=0,limit=0;
	uint64_t remaining=0,total=0,storedHash=0,hash=seed;
	uint64_t processed=0,frame=0,frames=0;
	// Rack normally removes the widget's module from the live engine when
	// destroying the widget. Our private clones were never registered there.
	struct Detached {
		void operator()(ModuleWidget* widget) const {
			std::unique_ptr<Module> owner(widget->module);
			widget->module=nullptr;
			delete widget;
		}
	};
	// Only the two legacy volume renderers still own detached Rack panels.
	struct ReplayNode {
		std::unique_ptr<Module> owner;
		std::unique_ptr<VideoEvaluator> evaluator;
		std::unique_ptr<VideoNode,Detached> panel;

		Module* module() const { return panel ? panel->module : owner.get(); }
		VideoEvaluator* renderer() const { return panel ? panel.get() : evaluator.get(); }
	};
	std::vector<ReplayNode> nodes;
	std::vector<engine::Param*> params;
	TakeControls modulation;
	std::vector<engine::Input*> inputs;
	std::vector<std::pair<Module*,Module*>> expanderLinks;
	ReplayRoutes links;
	std::vector<std::unique_ptr<MediaReplay>> media;
	ProjectFormat project;
	int rate=0, output=0;
	VideoProgram shader;
	Frame preview;
	RenderTarget packed, analogCanvas;
	RecordingFormat format;
	ExportQueue queue;
	std::shared_ptr<LinkedProgram> packer;
	std::vector<float> audio;
	fs::path destination;
	std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();

	void read(void* data,size_t n) {
		auto* dst=static_cast<unsigned char*>(data);
		while(n) {
			if(pos==limit) {
				limit=size_t(std::min<uint64_t>(remaining,buffer.size()));
				check(limit && stream.read(reinterpret_cast<char*>(buffer.data()),limit),"Truncated take");
				remaining-=limit; pos=0;
				digest(hash,buffer.data(),limit);
			}
			size_t chunk=std::min(n,limit-pos);
			std::memcpy(dst,buffer.data()+pos,chunk);
			pos+=chunk; dst+=chunk; n-=chunk;
		}
	}
	template<typename T> T get() { T v; read(&v,sizeof v); return v; }
	static int number(json_t* array,int index) {
		auto* j=json_array_get(array,index);
		check(json_is_integer(j)&&json_integer_value(j)>=0&&json_integer_value(j)<=INT_MAX,"Invalid graph index");
		return int(json_integer_value(j));
	}
	void loadGraph(json_t* root) {
		auto* clock=json_object_get(root,"clock");
		rate=number(clock,0);
		project.rate={number(clock,1),number(clock,2)};
		check(rate>0 && rate<=1000000 && project.rate.denominator>0 && project.rate.denominator<=1001
			&& project.rate.fps()>=1 && project.rate.fps()<=60,"Invalid take clock");
		auto* models=json_object_get(root,"nodes");
		project.fit=MediaFit(json_integer_value(json_object_get(root,"fit")));
		project.master=0;
		project.size=format.size;
		check(json_is_array(models)&&json_array_size(models)>0,"Empty take graph");
		size_t i;
		json_t* j;
		std::vector<int64_t> ids;
		json_array_foreach(models,i,j) {
			const char* name=json_string_value(json_object_get(j,"model"));
			auto* model=name?pluginInstance->getModel(name):nullptr;
			check(model && model->slug!="TakeLab" && model->slug!="Recorder","Unknown take module");
			std::unique_ptr<Module> m(model->createModule());
			// Keep the path out of Media::dataFromJson to suppress asynchronous playback.
			auto* data=json_object_get(j,"data");
			Json source(nullptr,json_decref);
			if(model->slug=="Media") {
				source.reset(json_copy(data));
				json_object_del(data,"path");
			}
			m->fromJson(j);
			m->id=-1;
			auto* savedId=json_object_get(j,"id");
			check(json_is_integer(savedId) && json_integer_value(savedId)>=0,"Invalid take module ID");
			ids.push_back(json_integer_value(savedId));
			auto* decoder=dynamic_cast<LumaDrive*>(m.get());
			if (decoder && json_is_true(json_object_get(root,"analogPhase")))
				decoder->takePhase=&phase;
			if(auto* marker=json_object_get(j,"takeAnalog")) {
				check(decoder && decoder->takePhase && json_is_boolean(marker)
					&& decoder->mode()>=luma::Mono,"Invalid analog take decoder");
				decoder->takeAuto=json_is_true(marker);
				if (auto* type=json_object_get(j,"takeGeometry")) {
					const auto mode=json_integer_value(type);
					check(!decoder->takeAuto && mode>=geometryInput::Closed && mode<=geometryInput::DistributedDistance,
						"Invalid geometry decoder");
					decoder->takeGeometry=int(mode);
				}
			} else {
				for(auto& p:m->params) params.push_back(&p);
			}
			auto* module=dynamic_cast<StyledModule*>(m.get());
			check(module,"Expected a video module");
			modulation.collect(*module);
			module->replayId=ids.back();
			auto& node=nodes.emplace_back();
			if(auto* color=dynamic_cast<ColorSource*>(module))
				node.evaluator=std::make_unique<ColorSourceEvaluator>(*color);
			else if(auto* mesh=dynamic_cast<Mesh*>(module))
				node.evaluator=std::make_unique<MeshEvaluator>(*mesh);
			else if(dynamic_cast<ShaderRiteAudio*>(module) || dynamic_cast<MeshCV*>(module) || dynamic_cast<ShaderRiteCV*>(module) ||
				(module->model && module->model->plugin==pluginInstance && module->model->slug=="TextCue")) {
				struct ExpanderEvaluator final : VideoEvaluator {
					Frame render(const RenderContext&,int) override { return {}; }
				};
				node.evaluator=std::make_unique<ExpanderEvaluator>();
			}
			else if(auto* pattern=dynamic_cast<Pattern*>(module))
				node.evaluator=std::make_unique<PatternEvaluator>(*pattern);
			else if(auto* blend=dynamic_cast<ImageEffect<Pass::Blend>*>(module))
				node.evaluator=std::make_unique<ImageEffectEvaluator<Pass::Blend>>(*blend);
			else if(auto* key=dynamic_cast<ImageEffect<Pass::Key>*>(module))
				node.evaluator=std::make_unique<ImageEffectEvaluator<Pass::Key>>(*key);
			else if(auto* grade=dynamic_cast<ImageEffect<Pass::Grade>*>(module))
				node.evaluator=std::make_unique<ImageEffectEvaluator<Pass::Grade>>(*grade);
			else if(auto* transform=dynamic_cast<ImageEffect<Pass::Transform>*>(module))
				node.evaluator=std::make_unique<ImageEffectEvaluator<Pass::Transform>>(*transform);
			else if(auto* blur=dynamic_cast<FastBlur*>(module))
				node.evaluator=std::make_unique<FastBlurEvaluator>(*blur);
			else if(auto* feedback=dynamic_cast<Feedback*>(module))
				node.evaluator=std::make_unique<FeedbackEvaluator>(*feedback);
			else if(auto* mixer=dynamic_cast<BlendPlus*>(module))
				node.evaluator=std::make_unique<BlendPlusEvaluator>(*mixer);
			else if(auto* split=dynamic_cast<ChannelSplit*>(module))
				node.evaluator=std::make_unique<ChannelSplitEvaluator>(*split);
			else if(auto* join=dynamic_cast<ChannelJoin*>(module))
				node.evaluator=std::make_unique<ChannelJoinEvaluator>(*join);
			else if(auto* curves=dynamic_cast<Curves*>(module))
				node.evaluator=std::make_unique<CurvesEvaluator>(*curves);
			else if(auto* ramp=dynamic_cast<ColorRamp*>(module))
				node.evaluator=std::make_unique<ColorRampEvaluator>(*ramp);
			else node.evaluator=makeModuleEvaluator(module);
			if(node.evaluator) {
				node.owner=std::move(m);
			} else {
				check(model->slug=="Fractal" || model->slug=="DistanceField3D","Unsupported take renderer");
#ifdef SC_PERF_TEST
				++panelCreations;
#endif
				std::unique_ptr<ModuleWidget,Detached> widget(model->createModuleWidget(m.release()));
				auto* panel=dynamic_cast<VideoNode*>(widget.get());
				check(panel,"Expected a video node");
				node.panel.reset(panel);
				widget.release();
			}
			check(links.nodes.emplace(ids.back(),node.renderer()).second,"Duplicate take module ID");
			if(auto* mediaNode=dynamic_cast<ModuleEvaluator<MediaState>*>(node.evaluator.get()))
				media.emplace_back(std::make_unique<MediaReplay>(mediaNode->state,source.get()));
		}
		output=int(json_integer_value(json_object_get(root,"output")));
		check(output>=0 && output<int(nodes[0].module()->outputs.size()),"Invalid take output");
		auto* wires=json_object_get(root,"wires");
		check(json_is_array(wires),"Missing take wires");
		json_array_foreach(wires,i,j) {
			check(json_array_size(j)==4,"Invalid take wire");
			const TakeWire wire{number(j,0),number(j,1),number(j,2),number(j,3)};
			check(links.graph.connectWire(wire,ids),"Invalid or duplicate take wire");
			auto& dest=nodes.at(wire.destination);
			auto& src=nodes.at(wire.source);
			check(size_t(wire.input)<dest.module()->inputs.size() && size_t(wire.output)<src.module()->outputs.size()
				&& (dest.panel ? dest.panel->getInput(wire.input)!=nullptr : dest.evaluator->acceptsVideoInput(wire.input))
				&& (src.panel ? dynamic_cast<VideoPort*>(src.panel->getOutput(wire.output))!=nullptr : src.evaluator->providesVideoOutput(wire.output)),"Invalid video link");
			dest.module()->inputs[wire.input].channels=1;
		}
		auto* lanes=json_object_get(root,"lanes");
		json_array_foreach(lanes,i,j) inputs.push_back(&nodes.at(number(j,0)).module()->inputs.at(number(j,1)));
		if(json_is_true(json_object_get(root,"analogPhase"))) inputs.push_back(&phase);
		if(auto* exps=json_object_get(root,"expanders")) {
			std::set<int> seenLeft, seenRight;
			json_array_foreach(exps,i,j) {
				check(json_array_size(j)==2,"Invalid take expander");
				const int li=number(j,0), ri=number(j,1);
				check(li!=ri && seenLeft.insert(li).second && seenRight.insert(ri).second,"Duplicate or cyclic expander link");
				auto* leftMod=nodes.at(li).module();
				auto* rightMod=nodes.at(ri).module();
				const bool meshPair=dynamic_cast<Mesh*>(leftMod) && dynamic_cast<MeshCV*>(rightMod);
				const bool textPair=leftMod->model && leftMod->model->plugin==pluginInstance && leftMod->model->slug=="TextCue" &&
					rightMod->model && rightMod->model->plugin==pluginInstance && rightMod->model->slug=="VectorText";
				const bool shaderPair=(dynamic_cast<ShaderRite*>(leftMod) || dynamic_cast<ShaderRiteCV*>(leftMod))
					&& dynamic_cast<ShaderRiteCV*>(rightMod);
				const bool audioPair=dynamic_cast<ShaderRiteAudio*>(leftMod) && dynamic_cast<ShaderRite*>(rightMod);
				check(meshPair || textPair || shaderPair || audioPair,"Invalid expander link");
				leftMod->rightExpander.module=rightMod;
				rightMod->leftExpander.module=leftMod;
				expanderLinks.emplace_back(leftMod,rightMod);
			}
			// Reject cycles and oversized chains (optional audio link followed by up to four CV banks).
			for(const auto& [leftMod,rightMod]:expanderLinks) {
				Module* cur=rightMod;
				const int limit=kShaderRiteMaxBanks + (dynamic_cast<ShaderRiteAudio*>(leftMod) ? 1 : 0);
				for(int hops=0;cur && hops<limit;++hops) {
					check(cur!=leftMod,"Cyclic expander link");
					cur=cur->rightExpander.module;
				}
				check(!cur,"Cyclic or oversized expander chain");
			}
			// Prime expander chains (up to 4 hops) so Frame 0 sees initial values on sample 0.
			for(int pass=0;pass<kShaderRiteMaxBanks;++pass) {
				for(auto it=expanderLinks.rbegin();it!=expanderLinks.rend();++it) {
					if(dynamic_cast<ShaderRiteAudio*>(it->first)) continue;
					it->second->process({float(rate),1.f/rate,0});
					if(it->first->rightExpander.messageFlipRequested) {
						std::swap(it->first->rightExpander.producerMessage,it->first->rightExpander.consumerMessage);
						it->first->rightExpander.messageFlipRequested=false;
					}
					if(it->second->leftExpander.messageFlipRequested) {
						std::swap(it->second->leftExpander.producerMessage,it->second->leftExpander.consumerMessage);
						it->second->leftExpander.messageFlipRequested=false;
					}
				}
			}
		}
	}
	Export(const fs::path& file,const fs::path& dest,RecordingFormat fmt):format(fmt),destination(dest) {
		stream.open(file,std::ios::binary);
		check(bool(stream),"Cannot open take");
		uint64_t tag=0,length=0;
		stream.read(reinterpret_cast<char*>(&tag),8);
		stream.read(reinterpret_cast<char*>(&length),8);
		check(tag==magic && length>0 && length<=64*1024*1024,"Unsupported take file");
		std::string json(size_t(length),' ');
		check(bool(stream.read(json.data(),length)),"Missing graph");
		digest(hash,json.data(),length);
		stream.seekg(-16,std::ios::end);
		auto end=stream.tellg();
		stream.read(reinterpret_cast<char*>(&total),8);
		stream.read(reinterpret_cast<char*>(&storedHash),8);
		check(stream && end>std::streamoff(length+16),"Missing take data");
		remaining=uint64_t(end)-length-16;
		check(total && total<=remaining/16,"Invalid sample count");
		stream.seekg(length+16);
		Json root(json_loadb(json.data(),length,0,nullptr),json_decref);
		loadGraph(root.get());
		format.rate=project.rate;
		format.sampleRate=rate;
		format.gpuPlanes=format.codec==RecordingCodec::HevcNvenc;
		const uint64_t scale=uint64_t(rate)*format.rate.denominator;
		frames=1+(total*format.rate.numerator-1)/scale;
		const int channels=recordsAlpha(format.codec)?4:3;
		const Size planeSize{format.size.width/4,format.size.height*channels};
		if(format.gpuPlanes)
			check(packed.resize(planeSize,GL_RGBA16),"Cannot allocate planes");
		else if(GLEW_VERSION_3_0 && format.size.width%4==0 && packed.resize(planeSize,GL_RGBA16)){
			packer=LinkedProgram::acquire("GBRA",linkPacker);
			if(!packer->id)packer.reset();
		}
		check(shader.initialize(),"Shader failed");
		bool planar=format.gpuPlanes || packer;
		queue.open(dest.u8string(),format,size_t(format.size.width)*format.size.height*(planar?channels:4),planar);
	}
	void sample() {
		audio.push_back(get<float>());
		audio.push_back(get<float>());
		auto lanes=get<uint32_t>(), changes=get<uint32_t>();
		if(lanes>inputs.size() || changes>params.size()+modulation.size()) throw std::runtime_error("Invalid take row");
		for(uint32_t j=0;j<lanes;++j) {
			auto* port=inputs.at(get<uint32_t>());
			auto count=get<uint8_t>();
			check(count<=16,"Invalid channel count");
			port->channels=count;
			std::fill_n(port->voltages,16,0.f);
			read(port->voltages,count*sizeof(float));
		}
		for(uint32_t j=0;j<changes;++j) {
			const auto index = get<uint32_t>();
			const float value = get<float>();
			if (index < params.size())
				params[index]->setValue(value);
			else
				modulation.apply(index - params.size(), value);
		}
		Module::ProcessArgs args{float(rate),1.f/rate,int64_t(processed)};
		// On sample 0, propagate initial recorded expander CV lanes right-to-left before host process().
		if(processed==0 && !expanderLinks.empty()) {
			for(int pass=0;pass<kShaderRiteMaxBanks;++pass) {
				for(auto it=expanderLinks.rbegin();it!=expanderLinks.rend();++it) {
					if(dynamic_cast<ShaderRiteAudio*>(it->first)) continue;
					it->second->process(args);
					if(it->first->rightExpander.messageFlipRequested) {
						std::swap(it->first->rightExpander.producerMessage,it->first->rightExpander.consumerMessage);
						it->first->rightExpander.messageFlipRequested=false;
					}
					if(it->second->leftExpander.messageFlipRequested) {
						std::swap(it->second->leftExpander.producerMessage,it->second->leftExpander.consumerMessage);
						it->second->leftExpander.messageFlipRequested=false;
					}
				}
			}
		}
		for(auto& node:nodes) node.module()->process(args);
		for(auto& [leftMod,rightMod]:expanderLinks) {
			if(leftMod->rightExpander.messageFlipRequested) {
				std::swap(leftMod->rightExpander.producerMessage,leftMod->rightExpander.consumerMessage);
				leftMod->rightExpander.messageFlipRequested=false;
			}
			if(rightMod->leftExpander.messageFlipRequested) {
				std::swap(rightMod->leftExpander.producerMessage,rightMod->leftExpander.consumerMessage);
				rightMod->leftExpander.messageFlipRequested=false;
			}
		}
		++processed;
	}
	bool next() {
		if(queue.poll(frame==frames))return true;
		if(queue.blocked)return false;
		const uint64_t index=frame*uint64_t(rate)*format.rate.denominator/format.rate.numerator;
		audio.clear();
		while(processed<=index) sample();
		for(auto& track:media) track->select(get<MediaSelection>());
		double now=double(frame)/format.rate.fps();
		RenderContext ctx{shader,now};
		ctx.offline=&links; ctx.format=project; ctx.time=now;
#ifdef SC_CHAIN_PROFILE
		auto image = profileRender(nodes.front().renderer(), ctx,
			{static_cast<StyledModule*>(nodes.front().module())->graphId(), output}, {-1, -1});
#else
		auto image=nodes.front().renderer()->render(ctx,output);
#endif
		if(image.error) throw std::runtime_error(image.error);
		// Raster decoders and effects that preserve input resolution may
		// return a small grid. Fit it once, after all downstream processing.
		if (phase.channels && image.texture.id && image.texture.size!=format.size) {
			check(analogCanvas.resize(format.size,GL_RGBA16),"Analog output unavailable");
			const auto placement=placeMedia(image.texture.size,format.size,project.fit);
			glBindFramebuffer(GL_FRAMEBUFFER,analogCanvas.fbo);
			glViewport(0,0,format.size.width,format.size.height);
			shader.draw(Pass::MediaResize,format.size,image.texture,{},0,
				placement.scaleX,placement.scaleY,placement.offsetX,placement.offsetY);
			image.texture=analogCanvas.texture;
		}
		check(image.texture.id && image.texture.size==format.size,"Invalid rendered frame");
		preview=image;
		++frame;
		if(frame==frames){
			while(processed<total) sample();
			digest(hash,&total,8);
			check(!remaining && pos==limit && hash==storedHash,"Take checksum failed");
		}
		if(format.gpuPlanes || packer) {
			auto size=packed.texture.size;
			glBindFramebuffer(GL_FRAMEBUFFER,packed.fbo);
			glViewport(0,0,size.width,size.height);
			if(packer){
				auto id=packer->id;
				glUseProgram(id);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D,image.texture.id);
				glUniform1i(glGetUniformLocation(id,"height"),format.size.height);
				glUniform1i(glGetUniformLocation(id,"maximum"),(1<<format.bits)-1);
				glUniform1i(glGetUniformLocation(id,"alpha"),recordsAlpha(format.codec));
				glRectf(-1,-1,1,1);
			}else shader.draw(Pass::NvencPlanes,format.size,image.texture);
			queue.push(audio,[&](void* ptr){glReadPixels(0,0,size.width,size.height,GL_RGBA,GL_UNSIGNED_SHORT,ptr);});
		} else {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D,image.texture.id);
			queue.push(audio,[&](void* ptr){glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_SHORT,ptr);});
		}
		return false;
	}
};
} // namespace video::performance
