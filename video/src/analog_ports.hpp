#pragma once

namespace video {

// Per-jack settings: mode, voltage range and extra cable delay. Zero mode
// preserves native GPU routes and selects the receiver by channel count.
struct AnalogReceiver : AnalogWire, AnalogCapture {
	std::atomic<int> selected{0};
	std::atomic<bool> enabled{false};
	void connectionChanged() override {
		enabled=false;
		selected=0;
		invalidateAnalog();
	}
	void tick(Module& module,const Module::ProcessArgs& args) override {
		if (!enabled.load(std::memory_order_relaxed)) {
			if (captureKey!=-1) invalidateAnalog();
			return;
		}
		auto& in=module.inputs[port];
		int options=settings.load(std::memory_order_relaxed);
		int mode=options&15;
		if (!mode) mode=in.getChannels()==16 ? luma::Distributed : luma::Adaptive;
		accept(in,args,mode,(options>>4)&3,options>>6);
		selected.store(mode,std::memory_order_relaxed);
	}
};

struct AnalogSender : AnalogWire {
	LatestFrame<luma::Picture> pictures;
	const luma::Picture* current=nullptr;
	std::atomic<unsigned> generation{0};
	// Serialized settings alone cannot turn an ordinary audio jack into a sender.
	std::atomic<bool> attached{false};
	bool valid=false;
	std::atomic<unsigned> connection{0};
	void connectionChanged() override {
		attached=false;
		current=nullptr;
		++generation;
		++connection;
	}
	void tick(Module& module,const Module::ProcessArgs& args) override {
		if(!attached.load(std::memory_order_relaxed)) return;
		auto& out=module.outputs[port];
		if (!out.isConnected()) return;
		int i=luma::phaseIndex(args.frame);
		if (!i) {
			if (auto* p=pictures.consume()) current=p;
		}
		int mode=settings.load(std::memory_order_relaxed);
		if (!mode) mode=luma::Distributed;
		// Keep the reader slot across a transient disconnect or mode switch.
		const bool visible=current && current->mode==mode &&
			current->generation==generation.load(std::memory_order_acquire);
		int channels=mode==luma::Mono ? 1 : 16;
		out.setChannels(channels);
		for(int c=0;c<channels;++c)
			out.setVoltage(visible ? current->blocks[i][c] : 0.f,c);
	}
	void silence() {
		if (valid) ++generation;
		valid=false;
	}
};

AnalogWire* VideoPorts::makeLane(bool output) {
	if (output) return new AnalogSender;
	return new AnalogReceiver;
}
void VideoPorts::savePortSettings(json_t* root) {
	auto* list=json_array();
	for(auto* p=wires.load();p;p=p->next) {
		int options=p->settings.load();
		if(options) json_array_append_new(list,json_pack("{s:i,s:b,s:i,s:i,s:i}",
			"port",p->port,"output",int(p->output),"mode",options&15,
			"range",(options>>4)&3,"delay",options>>6));
	}
	if(json_array_size(list)) json_object_set_new(root,"analogVideo",list);
	else json_decref(list);
}
void VideoPorts::loadPortSettings(json_t* root) {
	portSettingsChanged();
	for(auto* p=wires.load();p;p=p->next) p->settings=0;
	size_t i;
	json_t* item;
	json_array_foreach(json_object_get(root,"analogVideo"),i,item) {
		int id,output,mode,range,delay;
		if(json_unpack(item,"{s:i,s:b,s:i,s:i,s:i}","port",&id,"output",&output,
			"mode",&mode,"range",&range,"delay",&delay)) continue;
		if(mode<0 || mode==1 || mode>(output?4:7) || range<0 || range>2 || delay<0 || delay>64) continue;
		if(auto* p=wire(id,output,true)) p->settings=output ? (mode==luma::Distributed ? 0 : mode) : mode+(range<<4)+(delay<<6);
	}
}

// Four RGBA pixels per block, in cable order. Read the same UNORM16
// luminance as the CPU path, reversing GL rows exactly once.
struct CableEncoder {
	VideoProgram program;
	RenderTarget target;
	bool disabled=false;
	bool draw(Texture raster,int mode) {
		static constexpr char code[]=R"GLSL(
#version 120
uniform sampler2D image;
uniform int shape;
uniform vec4 weights[64];
uniform float gain;
uniform vec2 size;
float voltage(vec2 xy) {
	return texture2D(image, (xy + vec2(.5)) / (size * vec2(1.,4.))).r * 10. - 5.;
}
void main() {
	float x=floor(gl_FragCoord.x);
	int group=int(mod(x,4.));
	vec2 base=vec2(x-float(group),4.*(size.y-floor(gl_FragCoord.y))-1.);
	if(shape==1) {
		base.y-=float(group);
		gl_FragColor=vec4(voltage(base),voltage(base+vec2(1.,0.)),
			voltage(base+vec2(2.,0.)),voltage(base+vec2(3.,0.)));
		return;
	}
	if(shape==2 && group!=0) {gl_FragColor=vec4(0.);return;}
	vec4 v=vec4(0.);
	for(int j=0;j<16;++j) {
		vec2 cell=vec2(mod(float(j),4.),-floor(float(j)*.25));
		v+=weights[16*group+j]*voltage(base+cell);
	}
	gl_FragColor=v*(group==0 ? vec4(1.,gain,gain,gain) : vec4(gain));
}
)GLSL";
		const Size dims{4*luma::width,luma::height};
		if(disabled) return false;
		if(!program.id) {
			if(!program.initialize(code)) return disable();
			float weights[256];
			for(int c=0;c<16;++c)
				for(int j=0;j<16;++j)
					weights[64*(c/4)+4*j+c%4]=c ? luma::codec.matrix[c-1][j] : 1.f/16;
			glUseProgram(program.id);
			glUniform4fv(glGetUniformLocation(program.id,"weights[0]"),64,weights);
			glUniform1f(glGetUniformLocation(program.id,"gain"),1.f/luma::codec.scale);
		}
		if(!target.resize(dims,GL_RGBA32F)) return disable();
		glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		glViewport(0,0,dims.width,dims.height);
		program.draw(Pass::ReadRaster,dims,raster,{},mode==luma::Raw ? 1 : mode==luma::Mono ? 2 : 0);
		return true;
	}
	bool disable() {
		disabled=true;
		WARN("GPU cable encoder unavailable, using CPU encoding");
		return false;
	}
};

struct AnalogPortState {
	VideoProgram shader;
	RenderTarget raster;
	CableEncoder encoder;
	PixelRead reader;
	std::vector<float> pixels, previous;
	std::unique_ptr<LumaDriveState> decoder;
	unsigned connection=0;
	int64_t sampled=-1, published=-1;
	uint64_t pendingVersion=0, cachedVersion=0;
	int cachedMode=0, pendingMode=0;
	bool encoded=false;

	void* destination(AnalogSender& tx) {
		return encoded ? static_cast<void*>(tx.pictures.writing().blocks.data()) : pixels.data();
	}
	void publish(AnalogSender& tx,int mode,int64_t scan) {
		if(mode!=pendingMode) return;
		cachedVersion=pendingVersion;
		auto& p=tx.pictures.writing();
		if(!encoded) {
			if(tx.valid && cachedMode==mode && previous==pixels) return;
			luma::encodePixels(p,pixels.data(),mode);
			previous.swap(pixels);
		}
		p.generation=tx.generation.load();
		p.mode=mode;
		tx.pictures.publishWritten();
		tx.valid=true;
		cachedMode=mode;
		published=scan;
	}

	void send(AnalogSender& tx,VideoNode& node) {
		const int64_t scan=APP->engine->getFrame()/luma::count;
		int mode=tx.settings.load();
		if(!mode) mode=luma::Distributed;
		constexpr size_t bytes=luma::count*16*sizeof(float);
		// Drain a completed transfer even on a skipped UI tick. In particular,
		// a still image must reach the cable without a second GPU submission.
		if(reader.fence) {
			if(published==scan) return;
			const auto result=reader.collect(destination(tx),bytes);
			if(result==PixelRead::Pending) return;
			if(result==PixelRead::Ready) publish(tx,mode,scan);
			else reader.release();
		}
		if(sampled==scan) return;
		sampled=scan;
		ScopedGlState gl;
		if(!shader.initialize()){tx.silence();return;}
		RenderContext context(shader,APP->window->getFrameTime());
		const Frame source=node.render(context,tx.port);
		const Size size{luma::width*4,luma::height*4};
		if(!source.texture.id){tx.silence();return;}
		if(tx.valid && cachedVersion && cachedVersion==source.version && cachedMode==mode) return;
		pendingVersion=source.version;
		pendingMode=mode;
		if(!raster.resize(size,GL_RGBA16)){tx.silence();return;}
		glBindFramebuffer(GL_FRAMEBUFFER,raster.fbo);
		glViewport(0,0,size.width,size.height);
		shader.draw(Pass::ReadRaster,size,source.texture);
		encoded=encoder.draw(raster.texture,mode);
		if(!encoded) {
			glBindFramebuffer(GL_FRAMEBUFFER,raster.fbo);
			pixels.resize(luma::count*16);
		}
		static_assert(sizeof(luma::Picture::blocks)==bytes);
		TightPack pack;
		auto read=[&](void* dst){
			glReadPixels(0,0,size.width,encoded ? luma::height : size.height,
				encoded ? GL_RGBA : GL_RED,GL_FLOAT,dst);
		};
		if(reader.submit(bytes,[&]{read(nullptr);})) return;
		// Fallback for GL implementations without asynchronous transfers.
		if(published!=scan) {
			read(destination(tx));
			publish(tx,mode,scan);
		}
	}
};

static Frame readAnalogPort(VideoPort* port,const RenderContext& context) {
	auto* m=dynamic_cast<VideoPorts*>(port->module);
	if (!m) return {};
	auto* rx=static_cast<AnalogReceiver*>(m->wire(port->portId,false,true));
	if (!rx) return {};
	rx->enabled=true;
	int mode=rx->selected.load();
	if(!mode) return {{}, "Waiting for analog video"};
	if(!port->analog) port->analog=std::make_shared<AnalogPortState>();
	auto& d=port->analog->decoder;
	if(!d) d=std::make_unique<LumaDriveState>();
	struct Uncharged {
		uint64_t* previous = TargetAccounting::current;
		Uncharged() { TargetAccounting::current = nullptr; }
		~Uncharged() { TargetAccounting::current = previous; }
	} uncharged;
	return d->renderAnalog(context,*rx,mode,{1280,720});
}

void VideoPort::step() {
	SignalPort::step();
	auto* m=dynamic_cast<VideoPorts*>(module);
	if(!m || !acceptsAnalog()) return;
	bool output=type==engine::Port::OUTPUT;
	bool connected=getPort()->isConnected() && !module->isBypassed();
	if(!output) {
		// Arm every analog stage on the same UI pass, before a downstream
		// consumer requests its first frame. Native-only ports stay cheap.
		auto* rx=static_cast<AnalogReceiver*>(m->wire(portId,false));
		bool receive=false;
		if(connected) {
			const auto& routes=LiveRoutes::current();
			const GraphInput key{module->id,portId};
			receive=routes.lanes.count(key) || (rx && (rx->settings.load()&15) && routes.graph.source(key));
			if(receive && !rx) rx=static_cast<AnalogReceiver*>(m->wire(portId,false,true));
		}
		if(rx) rx->enabled.store(receive,std::memory_order_relaxed);
		return;
	}
	auto* tx=static_cast<AnalogSender*>(m->wire(portId,true,connected));
	if(!tx) return;
	auto* node=getAncestorOfType<VideoNode>();
	if(!connected || !node) {
		tx->attached=false;
		tx->silence();
		analog.reset();
		return;
	}
	if(!glfwGetCurrentContext()) return;
	// Drop transfers submitted for the previous cable, even if the UI
	// never observed the gap between disconnect and reconnect.
	const auto connection=tx->connection.load();
	if(!analog || analog->connection!=connection) {
		analog=std::make_shared<AnalogPortState>();
		analog->connection=connection;
		tx->valid=false;
	}
	tx->attached=true;
	analog->send(*tx,*node);
}

void VideoPort::onContextDestroy(const ContextDestroyEvent& event) {
	analog.reset();
	SignalPort::onContextDestroy(event);
}

void VideoPort::appendContextMenu(ui::Menu* menu) {
	SignalPort::appendContextMenu(menu);
	auto* m=dynamic_cast<VideoPorts*>(module);
	if(!m || !acceptsAnalog()) return;
	bool out=type==engine::Port::OUTPUT;
	auto lane=[id=module->id,port=portId,out](bool create=false)->AnalogWire* {
		auto* target=sc::findModule<VideoPorts>(id);
		return target ? target->wire(port,out,create) : nullptr;
	};
	auto item=[lane,id=module->id](ui::Menu* list,std::string label,int mask,int value) {
		list->addChild(createCheckMenuItem(label,"",[=] {
			auto* p=lane(); return ((p?p->settings.load():0)&mask)==value;
		},[=] {
			if(auto* p=lane(true)) {
				const int before=p->settings.load();
				const int after=(before&~mask)|value;
				auto apply=[port=p->port,output=p->output](Module* target,int options) {
					if(auto* ports=dynamic_cast<VideoPorts*>(target)) {
						if(auto* w=ports->wire(port,output,true))
							if(w->settings.exchange(options)!=options) ports->portSettingsChanged();
					}
				};
				auto* target=sc::findModule<Module>(id);
				apply(target,after);
				sc::pushPropertyAction<Module,int>(target,"Change analog video port",before,after,apply);
			}
		}));
	};
	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuLabel(out?"Analog video output":"Analog video input"));
	if(!out) item(menu,"Auto (native / poly / oscillator)",15,0);
	for(int i=2;i<=(out?4:7);++i) {
		if(out && i==4) item(menu,"Distributed",15,0);
		else item(menu,LumaDrive::modes()[i],15,i);
	}
	if(out) return;
	menu->addChild(createSubmenuItem("Voltage range","",[item](ui::Menu* list){
		for(int i=0;i<3;++i) item(list,LumaDrive::ranges()[i],48,i<<4);
	}));
	menu->addChild(createSubmenuItem("Extra delay","",[item](ui::Menu* list){
		for(int n:{0,1,2,3,4,5,6,7,8,12,16,24,32,48,64})
			item(list,std::to_string(n)+" samples",64*127,n<<6);
	}));
}

// Keep each original module's DSP and add the shared jack processing only
// to live Rack models. Detached video evaluators retain their own timeline.
template<class M,class W>
plugin::Model* createPortModel(const std::string& slug) {
	if constexpr(std::is_base_of_v<VideoPorts,M>) return createModel<sc::LivePortModule<M>,W>(slug);
	else return createModel<M,W>(slug);
}
} // namespace video
